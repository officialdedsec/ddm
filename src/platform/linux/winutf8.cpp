// UTF-8 <-> UTF-32 for DDM's W() and U(), done explicitly rather than through the C library.
//
// mbrtowc and wcrtomb go through the process locale, and the locale is whatever the user's shell set - on a
// bare service or a container it is "C", which cannot represent anything above U+007F. Depending on it would
// mean every non-ASCII filename, every translated string and every URL with an accent silently turning into
// question marks, and only on some machines. So the conversion is written out here: on Linux wchar_t is
// 32 bits and holds a code point, which makes this a plain UTF-8 encoder and decoder.
#include "../winapi.hpp"

#include <cstring>
#include <string>

namespace {

// One code point out of UTF-8, with anything malformed becoming U+FFFD rather than being dropped, so a
// conversion never loses position and never runs past the end.
char32_t decode(const char*& p, const char* end) {
    auto cont = [&](int i) { return p + i < end && (p[i] & 0xC0) == 0x80; };
    unsigned char c = (unsigned char)*p;
    if (c < 0x80) { p += 1; return c; }
    if ((c & 0xE0) == 0xC0 && cont(1)) {
        char32_t v = ((char32_t)(c & 0x1F) << 6) | (p[1] & 0x3F);
        p += 2;
        return v < 0x80 ? 0xFFFD : v;                     // overlong
    }
    if ((c & 0xF0) == 0xE0 && cont(1) && cont(2)) {
        char32_t v = ((char32_t)(c & 0x0F) << 12) | ((char32_t)(p[1] & 0x3F) << 6) | (p[2] & 0x3F);
        p += 3;
        return (v < 0x800 || (v >= 0xD800 && v <= 0xDFFF)) ? 0xFFFD : v;
    }
    if ((c & 0xF8) == 0xF0 && cont(1) && cont(2) && cont(3)) {
        char32_t v = ((char32_t)(c & 0x07) << 18) | ((char32_t)(p[1] & 0x3F) << 12) |
                     ((char32_t)(p[2] & 0x3F) << 6) | (p[3] & 0x3F);
        p += 4;
        return (v < 0x10000 || v > 0x10FFFF) ? 0xFFFD : v;
    }
    p += 1;
    return 0xFFFD;
}

void encode(char32_t v, std::string& out) {
    if (v > 0x10FFFF || (v >= 0xD800 && v <= 0xDFFF)) v = 0xFFFD;
    if (v < 0x80) out.push_back((char)v);
    else if (v < 0x800) {
        out.push_back((char)(0xC0 | (v >> 6)));
        out.push_back((char)(0x80 | (v & 0x3F)));
    } else if (v < 0x10000) {
        out.push_back((char)(0xE0 | (v >> 12)));
        out.push_back((char)(0x80 | ((v >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (v & 0x3F)));
    } else {
        out.push_back((char)(0xF0 | (v >> 18)));
        out.push_back((char)(0x80 | ((v >> 12) & 0x3F)));
        out.push_back((char)(0x80 | ((v >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (v & 0x3F)));
    }
}

} // namespace

namespace ddm {
namespace plat {

std::wstring widenUtf8(const std::string& s) {
    std::wstring w;
    w.reserve(s.size());
    const char* p = s.c_str();
    const char* end = p + s.size();
    while (p < end) w.push_back((wchar_t)decode(p, end));
    return w;
}

std::string narrowUtf8(const wchar_t* w, size_t len) {
    std::string s;
    s.reserve(len);
    for (size_t i = 0; i < len; i++) encode((char32_t)w[i], s);
    return s;
}

std::string narrowUtf8(const std::wstring& w) { return narrowUtf8(w.c_str(), w.size()); }

} // namespace plat
} // namespace ddm

int MultiByteToWideChar(UINT, DWORD, LPCSTR in, int inLen, LPWSTR out, int outLen) {
    std::string s = inLen < 0 ? std::string(in ? in : "") : std::string(in ? in : "", (size_t)inLen);
    std::wstring w = ddm::plat::widenUtf8(s);
    if (inLen < 0) w.push_back(0);                       // the terminator counts, as on Windows
    if (outLen == 0) return (int)w.size();
    int n = (int)w.size() < outLen ? (int)w.size() : outLen;
    ::memcpy(out, w.data(), (size_t)n * sizeof(wchar_t));
    return n;
}

int WideCharToMultiByte(UINT, DWORD, LPCWSTR in, int inLen, LPSTR out, int outLen, LPCSTR, BOOL*) {
    size_t len = inLen < 0 ? (in ? ::wcslen(in) : 0) : (size_t)inLen;
    std::string s = ddm::plat::narrowUtf8(in ? in : L"", len);
    if (inLen < 0) s.push_back('\0');
    if (outLen == 0) return (int)s.size();
    int n = (int)s.size() < outLen ? (int)s.size() : outLen;
    ::memcpy(out, s.data(), (size_t)n);
    return n;
}
