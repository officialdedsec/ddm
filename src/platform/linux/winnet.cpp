// The machine's network adapters, its power state, and base64. See src/platform/winapi.hpp.
//
// DDM lists the adapters so a download can be bound to a chosen one (its "use all adapters" setting), and
// reads the power state so it can hold off on a laptop running on battery.
#include "../winapi.hpp"

#include <algorithm>
#include <arpa/inet.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <vector>

namespace ddm { namespace plat {
std::wstring widenUtf8(const std::string& s);
} }

// ----------------------------------------------------------------- adapters
//
// GetAdaptersAddresses hands back one block the caller owns, with the entries chained inside it. getifaddrs
// gives the same facts in a different shape, so the block is laid out here to match: the structs first, then
// the sockaddrs and names they point at, all inside the caller's buffer.
ULONG GetAdaptersAddresses(ULONG family, ULONG, LPVOID, IP_ADAPTER_ADDRESSES* buf, ULONG* size) {
    if (!size) return ERROR_INVALID_PARAMETER;

    ifaddrs* list = nullptr;
    if (::getifaddrs(&list) != 0) return ERROR_NO_DATA;

    struct Addr { std::string iface; sockaddr_storage sa{}; socklen_t len = 0; unsigned flags = 0; };
    std::vector<Addr> addrs;
    for (ifaddrs* a = list; a; a = a->ifa_next) {
        if (!a->ifa_addr) continue;
        int af = a->ifa_addr->sa_family;
        if (af != AF_INET && af != AF_INET6) continue;
        if (family == AF_INET && af != AF_INET) continue;
        if (family == AF_INET6 && af != AF_INET6) continue;
        Addr e;
        e.iface = a->ifa_name ? a->ifa_name : "";
        e.len = af == AF_INET ? sizeof(sockaddr_in) : sizeof(sockaddr_in6);
        ::memcpy(&e.sa, a->ifa_addr, e.len);
        e.flags = a->ifa_flags;
        addrs.push_back(e);
    }
    ::freeifaddrs(list);

    // One adapter per interface name, keeping the order they came in.
    std::vector<std::string> names;
    for (const Addr& a : addrs)
        if (std::find(names.begin(), names.end(), a.iface) == names.end()) names.push_back(a.iface);

    size_t need = 0;
    for (const std::string& n : names) {
        need += sizeof(IP_ADAPTER_ADDRESSES);
        need += n.size() + 1;                                  // AdapterName, as bytes
        need += (n.size() + 1) * sizeof(wchar_t) * 2;          // FriendlyName and Description
        for (const Addr& a : addrs)
            if (a.iface == n) need += sizeof(IP_ADAPTER_UNICAST_ADDRESS) + sizeof(sockaddr_storage);
    }
    if (need == 0) { *size = 0; return ERROR_NO_DATA; }
    if (!buf || *size < need) { *size = (ULONG)need; return ERROR_BUFFER_OVERFLOW; }

    ::memset(buf, 0, need);
    auto* bytes = (char*)buf;
    size_t at = sizeof(IP_ADAPTER_ADDRESSES) * names.size();   // the structs sit first, then their contents
    IP_ADAPTER_ADDRESSES* prev = nullptr;

    for (size_t i = 0; i < names.size(); i++) {
        const std::string& n = names[i];
        IP_ADAPTER_ADDRESSES* ad = &buf[i];
        ad->Length = sizeof(IP_ADAPTER_ADDRESSES);
        ad->IfIndex = ::if_nametoindex(n.c_str());
        ad->Next = nullptr;
        if (prev) prev->Next = ad;
        prev = ad;

        ad->AdapterName = bytes + at;
        ::memcpy(bytes + at, n.c_str(), n.size() + 1);
        at += n.size() + 1;

        std::wstring w = ddm::plat::widenUtf8(n);
        for (wchar_t** field : {&ad->FriendlyName, &ad->Description}) {
            *field = (wchar_t*)(bytes + at);
            ::memcpy(bytes + at, w.c_str(), (w.size() + 1) * sizeof(wchar_t));
            at += (w.size() + 1) * sizeof(wchar_t);
        }

        unsigned flags = 0;
        for (const Addr& a : addrs)
            if (a.iface == n) { flags = a.flags; break; }
        ad->OperStatus = (flags & IFF_UP) ? IfOperStatusUp : 2;
        ad->IfType = (flags & IFF_LOOPBACK) ? MIB_IF_TYPE_LOOPBACK : 6;   // 6 is Ethernet, close enough
        ad->Mtu = 1500;

        IP_ADAPTER_UNICAST_ADDRESS* lastAddr = nullptr;
        for (const Addr& a : addrs) {
            if (a.iface != n) continue;
            auto* ua = (IP_ADAPTER_UNICAST_ADDRESS*)(bytes + at);
            at += sizeof(IP_ADAPTER_UNICAST_ADDRESS);
            ::memset(ua, 0, sizeof *ua);
            ua->Length = sizeof(IP_ADAPTER_UNICAST_ADDRESS);
            auto* sa = (sockaddr*)(bytes + at);
            ::memcpy(sa, &a.sa, a.len);
            at += sizeof(sockaddr_storage);
            ua->Address.lpSockaddr = sa;
            ua->Address.iSockaddrLength = (int)a.len;
            ua->DadState = 4;                                   // preferred
            if (lastAddr) lastAddr->Next = ua;
            else ad->FirstUnicastAddress = ua;
            lastAddr = ua;
        }
    }
    *size = (ULONG)need;
    return ERROR_SUCCESS;
}

ULONG NotifyAddrChange(HANDLE* handle, OVERLAPPED*) {
    if (handle) *handle = nullptr;
    // Linux reports this over a netlink socket. Nothing in src/core depends on the notification arriving -
    // it re-checks the adapters when a download fails - so this reports "nothing pending" rather than
    // pretending to watch. A netlink watcher is a later refinement, not a correctness fix.
    return ERROR_NOT_SUPPORTED;
}

BOOL CancelIPChangeNotify(OVERLAPPED*) { return TRUE; }

// ----------------------------------------------------------------- power
BOOL GetSystemPowerStatus(SYSTEM_POWER_STATUS* st) {
    if (!st) return FALSE;
    *st = SYSTEM_POWER_STATUS{};
    st->ACLineStatus = 255;            // unknown until something under /sys says otherwise
    st->BatteryFlag = 128;             // no battery
    st->BatteryLifePercent = 255;
    st->BatteryLifeTime = (DWORD)-1;
    st->BatteryFullLifeTime = (DWORD)-1;

    auto readInt = [](const std::string& path, long& out) {
        FILE* f = ::fopen(path.c_str(), "r");
        if (!f) return false;
        char buf[64] = {};
        bool ok = ::fgets(buf, sizeof buf, f) != nullptr;
        ::fclose(f);
        if (!ok) return false;
        out = ::strtol(buf, nullptr, 10);
        return true;
    };
    auto readStr = [](const std::string& path, std::string& out) {
        FILE* f = ::fopen(path.c_str(), "r");
        if (!f) return false;
        char buf[128] = {};
        bool ok = ::fgets(buf, sizeof buf, f) != nullptr;
        ::fclose(f);
        if (!ok) return false;
        out = buf;
        while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
        return true;
    };

    DIR* d = ::opendir("/sys/class/power_supply");
    if (!d) return TRUE;               // a desktop or a container: "unknown" is the honest answer
    bool sawBattery = false;
    while (dirent* e = ::readdir(d)) {
        std::string name = e->d_name;
        if (name == "." || name == "..") continue;
        std::string base = "/sys/class/power_supply/" + name;
        std::string type;
        if (!readStr(base + "/type", type)) continue;
        if (type == "Mains") {
            long online = 0;
            if (readInt(base + "/online", online)) st->ACLineStatus = online ? 1 : 0;
        } else if (type == "Battery") {
            sawBattery = true;
            long cap = -1;
            if (readInt(base + "/capacity", cap) && cap >= 0 && cap <= 100)
                st->BatteryLifePercent = (BYTE)cap;
            std::string status;
            readStr(base + "/status", status);
            long secs = -1;
            // time_to_empty_now is in microseconds on some drivers, seconds on others; only use the sane one
            if (readInt(base + "/time_to_empty_now", secs) && secs > 0 && secs < 86400 * 7)
                st->BatteryLifeTime = (DWORD)secs;
            BYTE flag = 0;
            if (st->BatteryLifePercent != 255) {
                if (st->BatteryLifePercent > 66) flag = 1;          // high
                else if (st->BatteryLifePercent >= 33) flag = 0;    // low-ish, Windows calls this 0
                else flag = 2;                                      // low
                if (st->BatteryLifePercent < 6) flag = 4;           // critical
            }
            if (status == "Charging") flag |= 8;
            st->BatteryFlag = flag;
        }
    }
    ::closedir(d);
    if (!sawBattery) st->BatteryFlag = 128;
    return TRUE;
}

// ----------------------------------------------------------------- base64
namespace {
const char* kB64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
int valueOf(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}
} // namespace

BOOL CryptBinaryToStringA(const BYTE* in, DWORD inLen, DWORD flags, LPSTR out, DWORD* outLen) {
    if (!outLen) return FALSE;
    std::string s;
    s.reserve(((size_t)inLen + 2) / 3 * 4);
    bool header = (flags & 0x7) == CRYPT_STRING_BASE64HEADER;
    bool wrap = !(flags & CRYPT_STRING_NOCRLF);
    if (header) s += "-----BEGIN CERTIFICATE-----\r\n";
    size_t col = 0;
    for (DWORD i = 0; i < inLen; i += 3) {
        unsigned v = (unsigned)in[i] << 16;
        if (i + 1 < inLen) v |= (unsigned)in[i + 1] << 8;
        if (i + 2 < inLen) v |= in[i + 2];
        s.push_back(kB64[(v >> 18) & 63]);
        s.push_back(kB64[(v >> 12) & 63]);
        s.push_back(i + 1 < inLen ? kB64[(v >> 6) & 63] : '=');
        s.push_back(i + 2 < inLen ? kB64[v & 63] : '=');
        col += 4;
        if (wrap && col >= 64) { s += "\r\n"; col = 0; }
    }
    if (wrap && col) s += "\r\n";
    if (header) s += "-----END CERTIFICATE-----\r\n";
    if (!out || *outLen < s.size() + 1) { *outLen = (DWORD)(s.size() + 1); if (!out) return TRUE; SetLastError(ERROR_INSUFFICIENT_BUFFER); return FALSE; }
    ::memcpy(out, s.c_str(), s.size() + 1);
    *outLen = (DWORD)s.size();
    return TRUE;
}

BOOL CryptStringToBinaryA(LPCSTR in, DWORD inLen, DWORD, BYTE* out, DWORD* outLen, DWORD* skip, DWORD* used) {
    if (!in || !outLen) return FALSE;
    size_t len = inLen ? inLen : ::strlen(in);
    std::string bytes;
    int acc = 0, bits = 0;
    for (size_t i = 0; i < len; i++) {
        char c = in[i];
        if (c == '-') {                                  // a PEM header or footer: skip the whole line
            while (i < len && in[i] != '\n') i++;
            continue;
        }
        if (c == '=') break;
        int v = valueOf(c);
        if (v < 0) continue;                             // whitespace and line breaks
        acc = (acc << 6) | v;
        bits += 6;
        if (bits >= 8) { bits -= 8; bytes.push_back((char)((acc >> bits) & 0xFF)); }
    }
    if (skip) *skip = 0;
    if (used) *used = (DWORD)len;
    if (!out || *outLen < bytes.size()) { *outLen = (DWORD)bytes.size(); if (!out) return TRUE; SetLastError(ERROR_INSUFFICIENT_BUFFER); return FALSE; }
    ::memcpy(out, bytes.data(), bytes.size());
    *outLen = (DWORD)bytes.size();
    return TRUE;
}
