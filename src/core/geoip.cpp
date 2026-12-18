#include "geoip.hpp"
#include "../common/util.hpp"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <miniz/miniz.h>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <thread>
#include <vector>

namespace ddm {
namespace geoip {
namespace {

struct Table {
    std::vector<std::string> codes, names;
    std::vector<uint32_t> v4start;      // sorted; an entry runs until the next one starts
    std::vector<uint8_t> v4cc;          // 255 = the data doesn't say
    std::vector<uint64_t> v6start;      // keyed on the address's top v6bits bits
    std::vector<uint8_t> v6cc;
    int v6bits = 48;
    bool good = false;
};

std::mutex g_mu;
Table* g_tab = nullptr;              // built once, then read without the lock (g_loaded says when)
std::atomic<bool> g_loaded{false};
std::atomic<bool> g_loading{false};

// --------------------------------------------------------------- the file in DDM.exe
std::string resourceBytes(const wchar_t* name) {
    HRSRC r = FindResourceW(nullptr, name, RT_RCDATA);
    if (!r) return "";
    HGLOBAL g = LoadResource(nullptr, r);
    auto p = static_cast<const char*>(LockResource(g));
    return p ? std::string(p, SizeofResource(nullptr, r)) : "";
}

// res/geoip.bin: u32 unpacked size, then raw deflate (see tools/make_geoip.py).
bool unpack(const std::string& file, std::string& out) {
    if (file.size() < 8) return false;
    uint32_t want = static_cast<uint8_t>(file[0]) | (static_cast<uint8_t>(file[1]) << 8) |
                    (static_cast<uint8_t>(file[2]) << 16) | (static_cast<uint32_t>(static_cast<uint8_t>(file[3])) << 24);
    if (want == 0 || want > 64u * 1024 * 1024) return false;
    out.resize(want);
    mz_stream z{};
    if (mz_inflateInit2(&z, -MZ_DEFAULT_WINDOW_BITS) != MZ_OK) return false;
    z.next_in = reinterpret_cast<unsigned char*>(const_cast<char*>(file.data())) + 4;
    z.avail_in = static_cast<unsigned>(file.size() - 4);
    z.next_out = reinterpret_cast<unsigned char*>(&out[0]);
    z.avail_out = want;
    int rc = mz_inflate(&z, MZ_FINISH);
    bool ok = (rc == MZ_STREAM_END || rc == MZ_OK) && z.avail_out == 0;
    mz_inflateEnd(&z);
    if (!ok) out.clear();
    return ok;
}

// A reader that never walks past the end: every get returns false instead.
struct Reader {
    const unsigned char* p;
    size_t left;
    bool bytes(void* to, size_t n) {
        if (left < n) return false;
        memcpy(to, p, n);
        p += n;
        left -= n;
        return true;
    }
    bool u8(uint8_t& v) { return bytes(&v, 1); }
    bool u16(uint16_t& v) { return bytes(&v, 2); }
    bool u32(uint32_t& v) { return bytes(&v, 4); }
};

bool varint(const unsigned char*& p, size_t& left, uint64_t& out) {
    out = 0;
    int shift = 0;
    while (left) {
        uint8_t b = *p++;
        left--;
        out |= static_cast<uint64_t>(b & 0x7F) << shift;
        if (!(b & 0x80)) return true;
        shift += 7;
        if (shift > 63) return false;
    }
    return false;
}

bool readStream(Reader& r, uint32_t count, uint32_t deltaBytes, uint32_t ccBytes, std::vector<uint64_t>& starts,
                std::vector<uint8_t>& ccs) {
    // Checked one at a time and against count: on a 32-bit build deltaBytes + ccBytes can wrap, and a bad
    // count would reserve gigabytes. Every entry needs at least one delta byte and exactly one country byte.
    if (count == 0 || deltaBytes == 0 || ccBytes != count || count > deltaBytes) return false;
    if (r.left < deltaBytes || r.left - deltaBytes < ccBytes) return false;
    const unsigned char* d = r.p;
    size_t dleft = deltaBytes;
    starts.clear();
    starts.reserve(count);
    uint64_t at = 0;
    for (uint32_t i = 0; i < count; i++) {
        uint64_t step = 0;
        if (!varint(d, dleft, step)) return false;
        at += step;
        starts.push_back(at);
    }
    r.p += deltaBytes;
    r.left -= deltaBytes;
    ccs.assign(r.p, r.p + ccBytes);
    r.p += ccBytes;
    r.left -= ccBytes;
    return ccs.size() == count && starts.size() == count;
}

Table* build() {
    auto* t = new Table();
    std::string raw;
    if (!unpack(resourceBytes(L"GEOIPDB"), raw) || raw.size() < 40) {
        logLine("geoip: the country table in DDM.exe couldn't be read");
        return t;
    }
    Reader r{reinterpret_cast<const unsigned char*>(raw.data()), raw.size()};
    char magic[7] = {};
    uint8_t bits = 0;
    uint16_t n = 0;
    if (!r.bytes(magic, 7) || memcmp(magic, "DDMGEO2", 7) != 0 || !r.u8(bits) || !r.u16(n) || bits == 0 || bits > 64) {
        logLine("geoip: the country table is not in the format this DDM knows");
        return t;
    }
    t->v6bits = bits;
    for (uint16_t i = 0; i < n; i++) {
        char cc[2] = {};
        uint8_t len = 0;
        if (!r.bytes(cc, 2) || !r.u8(len) || r.left < len) return t;
        std::string name(reinterpret_cast<const char*>(r.p), len);
        r.p += len;
        r.left -= len;
        t->codes.emplace_back(cc, 2);
        t->names.push_back(name);
    }
    uint32_t v4n = 0, v4d = 0, v4c = 0, v6n = 0, v6d = 0, v6c = 0;
    if (!r.u32(v4n) || !r.u32(v4d) || !r.u32(v4c) || !r.u32(v6n) || !r.u32(v6d) || !r.u32(v6c)) return t;
    std::vector<uint64_t> wide;
    if (!readStream(r, v4n, v4d, v4c, wide, t->v4cc)) { logLine("geoip: the IPv4 part of the table is damaged"); return t; }
    t->v4start.reserve(wide.size());
    for (uint64_t v : wide) t->v4start.push_back(static_cast<uint32_t>(v));
    wide.clear();
    wide.shrink_to_fit();
    if (!readStream(r, v6n, v6d, v6c, t->v6start, t->v6cc)) { logLine("geoip: the IPv6 part of the table is damaged"); return t; }
    t->good = !t->codes.empty() && !t->v4start.empty();
    return t;
}

const Table* table() {
    if (g_loaded.load(std::memory_order_acquire)) return g_tab;
    std::lock_guard<std::mutex> g(g_mu);
    if (!g_tab) g_tab = build();
    g_loaded.store(true, std::memory_order_release);
    return g_tab;
}

Place answer(const Table* t, const std::vector<uint8_t>& ccs, size_t at) {
    if (at >= ccs.size()) return {};
    uint8_t i = ccs[at];
    if (i == 255 || i >= t->codes.size()) return {};
    return {t->codes[i], t->names[i]};
}

} // namespace

bool ready() { return g_loaded.load(std::memory_order_acquire); }

void preload() {
    if (g_loaded.load(std::memory_order_acquire) || g_loading.exchange(true)) return;
    std::thread([] { table(); }).detach();
}

Place of(const std::string& ip) {
    if (ip.empty()) return {};
    in_addr a4{};
    in6_addr a6{};
    bool v4 = inet_pton(AF_INET, ip.c_str(), &a4) == 1;
    bool v6 = !v4 && inet_pton(AF_INET6, ip.c_str(), &a6) == 1;
    if (!v4 && !v6) return {};
    const Table* t = table();
    if (!t || !t->good) return {};
    if (v4) {
        uint32_t key = ntohl(a4.s_addr);
        auto it = std::upper_bound(t->v4start.begin(), t->v4start.end(), key);
        if (it == t->v4start.begin()) return {};
        return answer(t, t->v4cc, static_cast<size_t>(it - t->v4start.begin()) - 1);
    }
    // ::ffff:a.b.c.d - the same address, written the other way
    const unsigned char* b = a6.s6_addr;
    static const unsigned char v4mapped[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF};
    if (memcmp(b, v4mapped, 12) == 0) {
        uint32_t key = (static_cast<uint32_t>(b[12]) << 24) | (static_cast<uint32_t>(b[13]) << 16) |
                       (static_cast<uint32_t>(b[14]) << 8) | b[15];
        auto it = std::upper_bound(t->v4start.begin(), t->v4start.end(), key);
        if (it == t->v4start.begin()) return {};
        return answer(t, t->v4cc, static_cast<size_t>(it - t->v4start.begin()) - 1);
    }
    if (t->v6start.empty()) return {};
    uint64_t key = 0;   // the address's top v6bits bits, most significant first
    for (int i = 0; i < 8; i++) key = (key << 8) | b[i];
    key >>= (64 - t->v6bits);
    auto it = std::upper_bound(t->v6start.begin(), t->v6start.end(), key);
    if (it == t->v6start.begin()) return {};
    return answer(t, t->v6cc, static_cast<size_t>(it - t->v6start.begin()) - 1);
}

} // namespace geoip
} // namespace ddm
