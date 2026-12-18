// The files DDM carries inside itself: help text, icons, flags, translations, the country table.
//
// On Windows these are RCDATA resources in DDM.exe, named in res/helpres.rc, which build.sh generates. On
// Linux the same files are packed into one blob by tools/make_linux_resources.py and linked into the binary
// with objcopy, and this file answers FindResourceW / LoadResource / LockResource / SizeofResource out of it.
// src/core and src/ui therefore ask for resources by exactly the same names on both platforms.
//
// The pack's layout (little-endian, written by tools/make_linux_resources.py):
//     "DDMRES1"  7 bytes
//     u32 count
//     count entries: u16 name length, the name in UTF-8, u32 offset, u32 length
//     the bytes themselves, at those offsets from the start of the pack
#include "../winapi.hpp"

#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

// Defined by the object objcopy makes from the pack. The weak symbols let a build without a pack still link,
// which is what the unit tests do - they ask for no resources.
extern "C" {
extern const unsigned char _binary_ddm_resources_pack_start[] __attribute__((weak));
extern const unsigned char _binary_ddm_resources_pack_end[] __attribute__((weak));
}

namespace {

struct Entry {
    const unsigned char* data = nullptr;
    uint32_t size = 0;
};

std::once_flag g_once;
std::map<std::string, Entry>* g_byName = nullptr;
std::vector<std::string>* g_order = nullptr;

uint32_t readU32(const unsigned char* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
uint16_t readU16(const unsigned char* p) { return (uint16_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8)); }

void load() {
    g_byName = new std::map<std::string, Entry>();
    g_order = new std::vector<std::string>();
    const unsigned char* base = _binary_ddm_resources_pack_start;
    const unsigned char* end = _binary_ddm_resources_pack_end;
    if (!base || !end || end <= base) return;                 // built without a pack
    size_t total = (size_t)(end - base);
    if (total < 11 || ::memcmp(base, "DDMRES1", 7) != 0) return;
    uint32_t count = readU32(base + 7);
    size_t at = 11;
    for (uint32_t i = 0; i < count; i++) {
        if (at + 2 > total) return;
        uint16_t nameLen = readU16(base + at);
        at += 2;
        if (at + nameLen + 8 > total) return;
        std::string name((const char*)base + at, nameLen);
        at += nameLen;
        uint32_t off = readU32(base + at), len = readU32(base + at + 4);
        at += 8;
        if ((size_t)off + len > total) return;                // a truncated pack names nothing further
        (*g_byName)[name] = Entry{base + off, len};
        g_order->push_back(name);
    }
}

std::string narrowName(LPCWSTR name) {
    if (!name) return {};
    if ((uintptr_t)name < 0x10000) return {};                 // MAKEINTRESOURCE: DDM never uses numeric ids
    std::string out;
    for (const wchar_t* p = name; *p; p++) out.push_back((char)(*p < 0x80 ? *p : '?'));
    return out;
}

} // namespace

HRSRC FindResourceW(HMODULE, LPCWSTR name, LPCWSTR) {
    std::call_once(g_once, load);
    std::string n = narrowName(name);
    if (n.empty()) return nullptr;
    auto it = g_byName->find(n);
    if (it == g_byName->end()) return nullptr;
    return (HRSRC)&it->second;        // the map owns its values for the life of the process
}

HGLOBAL LoadResource(HMODULE, HRSRC res) { return (HGLOBAL)res; }

LPVOID LockResource(HGLOBAL res) {
    auto* e = (Entry*)res;
    return e ? (LPVOID)e->data : nullptr;
}

DWORD SizeofResource(HMODULE, HRSRC res) {
    auto* e = (Entry*)res;
    return e ? e->size : 0;
}

BOOL EnumResourceNamesW(HMODULE module, LPCWSTR, ENUMRESNAMEPROCW fn, LONG_PTR param) {
    std::call_once(g_once, load);
    if (!fn) return FALSE;
    for (const std::string& name : *g_order) {
        std::wstring w(name.begin(), name.end());
        if (!fn(module, RT_RCDATA, (LPWSTR)w.c_str(), param)) break;   // the callback stops the walk
    }
    return TRUE;
}

// ----------------------------------------------------------------- the desktop's language
namespace {
std::string localeEnv() {
    for (const char* v : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
        const char* s = ::getenv(v);
        if (s && *s && ::strcmp(s, "C") != 0 && ::strcmp(s, "POSIX") != 0) return s;
    }
    return "en_US";
}
} // namespace

int GetUserDefaultLocaleName(LPWSTR out, int size) {
    std::string l = localeEnv();
    size_t cut = l.find_first_of(".@");                       // en_GB.UTF-8 -> en_GB
    if (cut != std::string::npos) l.erase(cut);
    for (char& c : l)
        if (c == '_') c = '-';                                // the BCP 47 spelling Windows uses
    if (!out || size <= 0) return (int)l.size() + 1;
    int n = (int)l.size() < size - 1 ? (int)l.size() : size - 1;
    for (int i = 0; i < n; i++) out[i] = (wchar_t)l[i];
    out[n] = 0;
    return n + 1;
}

WORD GetUserDefaultUILanguage() {
    // The LANGID values for the languages DDM ships, so i18n.cpp's existing mapping keeps working unchanged.
    static const struct { const char* code; WORD id; } kMap[] = {
        {"ar", 0x0401}, {"bn", 0x0445}, {"de", 0x0407}, {"en", 0x0409}, {"es", 0x0C0A}, {"fa", 0x0429},
        {"fr", 0x040C}, {"hi", 0x0439}, {"id", 0x0421}, {"it", 0x0410}, {"ja", 0x0411}, {"ko", 0x0412},
        {"nl", 0x0413}, {"pl", 0x0415}, {"pt", 0x0416}, {"ru", 0x0419}, {"th", 0x041E}, {"tr", 0x041F},
        {"ur", 0x0420}, {"vi", 0x042A}, {"zh", 0x0804},
    };
    std::string l = localeEnv();
    std::string two = l.substr(0, 2);
    for (auto& m : kMap)
        if (two == m.code) {
            if (two == "zh" && l.find("TW") != std::string::npos) return 0x0404;   // Traditional
            if (two == "pt" && l.find("BR") != std::string::npos) return 0x0416;
            return m.id;
        }
    return 0x0409;
}
