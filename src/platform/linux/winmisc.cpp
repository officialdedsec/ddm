// Time, text conversion, the environment, and where the well-known folders are. See winapi.hpp.
#include "../winapi.hpp"

namespace ddm { namespace plat {
std::wstring widenUtf8(const std::string& s);
std::string narrowUtf8(const wchar_t* w, size_t len);
} }

#include <atomic>
#include <cerrno>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <pwd.h>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

namespace {

std::string envOr(const char* name, const std::string& fallback) {
    const char* v = ::getenv(name);
    return v && *v ? std::string(v) : fallback;
}

std::string homeDir() {
    const char* h = ::getenv("HOME");
    if (h && *h) return h;
    if (passwd* pw = ::getpwuid(::geteuid())) return pw->pw_dir;
    return "/tmp";
}

// $XDG_DOWNLOAD_DIR out of user-dirs.dirs, which is how the desktop records where Downloads actually is -
// it is not ~/Downloads for everyone, and it is translated on a non-English desktop.
std::string xdgUserDir(const char* key, const std::string& fallback) {
    const char* direct = ::getenv(key);
    if (direct && *direct) return direct;
    std::string cfg = envOr("XDG_CONFIG_HOME", homeDir() + "/.config") + "/user-dirs.dirs";
    FILE* f = ::fopen(cfg.c_str(), "r");
    if (!f) return fallback;
    std::string want = std::string(key) + "=";
    char line[1024];
    std::string found;
    while (::fgets(line, sizeof line, f)) {
        std::string s = line;
        size_t at = s.find(want);
        if (at == std::string::npos || (at > 0 && s[at - 1] != ' ' && s[at - 1] != '\t')) {
            if (s.rfind(want, 0) != 0) continue;
            at = 0;
        }
        std::string v = s.substr(at + want.size());
        while (!v.empty() && (v.back() == '\n' || v.back() == '\r' || v.back() == '"')) v.pop_back();
        if (!v.empty() && v.front() == '"') v.erase(0, 1);
        if (v.rfind("$HOME", 0) == 0) v = homeDir() + v.substr(5);
        found = v;
        break;
    }
    ::fclose(f);
    return found.empty() ? fallback : found;
}

void widenInto(const std::string& s, LPWSTR out, size_t cap) {
    std::wstring w = ddm::plat::widenUtf8(s);
    if (!cap) return;
    size_t n = w.size() < cap - 1 ? w.size() : cap - 1;
    ::memcpy(out, w.data(), n * sizeof(wchar_t));
    out[n] = 0;
}

std::string narrow(LPCWSTR w) { return w ? ddm::plat::narrowUtf8(w, ::wcslen(w)) : std::string(); }

// An event: a flag plus something to wait on, which is all CreateEventW is used for in src/core.
struct Event {
    static constexpr uint32_t kTag = 0x45564E54u;   // 'EVNT'
    uint32_t tag = kTag;
    std::mutex mu;
    std::condition_variable cv;
    bool set = false, manual = true;
};

} // namespace

// ----------------------------------------------------------------- time
void Sleep(DWORD ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

ULONGLONG GetTickCount64() {
    timespec ts{};
    ::clock_gettime(CLOCK_MONOTONIC, &ts);
    return (ULONGLONG)ts.tv_sec * 1000ULL + (ULONGLONG)(ts.tv_nsec / 1000000);
}

DWORD GetTickCount() { return (DWORD)GetTickCount64(); }

static void fillTime(SYSTEMTIME* st, const struct tm& tm, long ms) {
    if (!st) return;
    st->wYear = (WORD)(tm.tm_year + 1900);
    st->wMonth = (WORD)(tm.tm_mon + 1);
    st->wDayOfWeek = (WORD)tm.tm_wday;
    st->wDay = (WORD)tm.tm_mday;
    st->wHour = (WORD)tm.tm_hour;
    st->wMinute = (WORD)tm.tm_min;
    st->wSecond = (WORD)tm.tm_sec;
    st->wMilliseconds = (WORD)ms;
}

void GetLocalTime(SYSTEMTIME* st) {
    timespec ts{};
    ::clock_gettime(CLOCK_REALTIME, &ts);
    struct tm tm{};
    ::localtime_r(&ts.tv_sec, &tm);
    fillTime(st, tm, ts.tv_nsec / 1000000);
}

void GetSystemTime(SYSTEMTIME* st) {
    timespec ts{};
    ::clock_gettime(CLOCK_REALTIME, &ts);
    struct tm tm{};
    ::gmtime_r(&ts.tv_sec, &tm);
    fillTime(st, tm, ts.tv_nsec / 1000000);
}

void GetSystemTimeAsFileTime(FILETIME* ft) {
    if (!ft) return;
    timespec ts{};
    ::clock_gettime(CLOCK_REALTIME, &ts);
    unsigned long long ticks = (unsigned long long)(ts.tv_sec + 11644473600LL) * 10000000ULL +
                               (unsigned long long)(ts.tv_nsec / 100);
    ft->dwLowDateTime = (DWORD)(ticks & 0xFFFFFFFFULL);
    ft->dwHighDateTime = (DWORD)(ticks >> 32);
}

BOOL QueryPerformanceCounter(LARGE_INTEGER* count) {
    if (!count) return FALSE;
    timespec ts{};
    ::clock_gettime(CLOCK_MONOTONIC, &ts);
    count->QuadPart = (LONGLONG)ts.tv_sec * 1000000000LL + ts.tv_nsec;
    return TRUE;
}

BOOL QueryPerformanceFrequency(LARGE_INTEGER* freq) {
    if (!freq) return FALSE;
    freq->QuadPart = 1000000000LL;
    return TRUE;
}

static unsigned long long ticksOf(const FILETIME* ft) {
    return ft ? (((unsigned long long)ft->dwHighDateTime << 32) | ft->dwLowDateTime) : 0ULL;
}

BOOL FileTimeToSystemTime(const FILETIME* ft, SYSTEMTIME* st) {
    if (!ft || !st) return FALSE;
    time_t t = (time_t)(ticksOf(ft) / 10000000ULL) - 11644473600LL;
    struct tm tm{};
    ::gmtime_r(&t, &tm);
    fillTime(st, tm, (long)((ticksOf(ft) / 10000ULL) % 1000ULL));
    return TRUE;
}

BOOL SystemTimeToFileTime(const SYSTEMTIME* st, FILETIME* ft) {
    if (!st || !ft) return FALSE;
    struct tm tm{};
    tm.tm_year = st->wYear - 1900;
    tm.tm_mon = st->wMonth - 1;
    tm.tm_mday = st->wDay;
    tm.tm_hour = st->wHour;
    tm.tm_min = st->wMinute;
    tm.tm_sec = st->wSecond;
    time_t t = ::timegm(&tm);
    unsigned long long ticks = (unsigned long long)(t + 11644473600LL) * 10000000ULL +
                               (unsigned long long)st->wMilliseconds * 10000ULL;
    ft->dwLowDateTime = (DWORD)(ticks & 0xFFFFFFFFULL);
    ft->dwHighDateTime = (DWORD)(ticks >> 32);
    return TRUE;
}

BOOL FileTimeToLocalFileTime(const FILETIME* ft, FILETIME* local) {
    if (!ft || !local) return FALSE;
    time_t t = (time_t)(ticksOf(ft) / 10000000ULL) - 11644473600LL;
    struct tm tm{};
    ::localtime_r(&t, &tm);
    unsigned long long ticks = ticksOf(ft) + (unsigned long long)tm.tm_gmtoff * 10000000ULL;
    local->dwLowDateTime = (DWORD)(ticks & 0xFFFFFFFFULL);
    local->dwHighDateTime = (DWORD)(ticks >> 32);
    return TRUE;
}

BOOL LocalFileTimeToFileTime(const FILETIME* local, FILETIME* ft) {
    if (!local || !ft) return FALSE;
    time_t t = (time_t)(ticksOf(local) / 10000000ULL) - 11644473600LL;
    struct tm tm{};
    ::localtime_r(&t, &tm);
    unsigned long long ticks = ticksOf(local) - (unsigned long long)tm.tm_gmtoff * 10000000ULL;
    ft->dwLowDateTime = (DWORD)(ticks & 0xFFFFFFFFULL);
    ft->dwHighDateTime = (DWORD)(ticks >> 32);
    return TRUE;
}

// ----------------------------------------------------------------- process and environment
DWORD GetCurrentProcessId() { return (DWORD)::getpid(); }
DWORD GetCurrentThreadId() { return (DWORD)(uintptr_t)::pthread_self(); }
HANDLE GetCurrentProcess() { return (HANDLE)(intptr_t)-1; }
HMODULE GetModuleHandleW(LPCWSTR) { return nullptr; }

DWORD GetModuleFileNameW(HMODULE, LPWSTR out, DWORD size) {
    char buf[4096];
    ssize_t n = ::readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n <= 0) return 0;
    buf[n] = 0;
    std::string p(buf);
    widenInto(p, out, size);
    return (DWORD)(p.size() < size ? p.size() : size);
}

DWORD GetEnvironmentVariableA(LPCSTR name, LPSTR out, DWORD size) {
    const char* v = name ? ::getenv(name) : nullptr;
    if (!v) { SetLastError(ERROR_FILE_NOT_FOUND); return 0; }
    size_t n = ::strlen(v);
    if (size == 0 || n + 1 > size) return (DWORD)(n + 1);
    ::memcpy(out, v, n + 1);
    return (DWORD)n;
}

DWORD GetEnvironmentVariableW(LPCWSTR name, LPWSTR out, DWORD size) {
    std::string n = narrow(name);
    const char* v = ::getenv(n.c_str());
    if (!v) { SetLastError(ERROR_FILE_NOT_FOUND); return 0; }
    std::string s(v);
    if (size == 0 || s.size() + 1 > size) return (DWORD)(s.size() + 1);
    widenInto(s, out, size);
    return (DWORD)s.size();
}

BOOL SetEnvironmentVariableW(LPCWSTR name, LPCWSTR value) {
    std::string n = narrow(name);
    if (!value) return ::unsetenv(n.c_str()) == 0 ? TRUE : FALSE;
    return ::setenv(n.c_str(), narrow(value).c_str(), 1) == 0 ? TRUE : FALSE;
}

DWORD ExpandEnvironmentStringsW(LPCWSTR in, LPWSTR out, DWORD size) {
    std::string s = narrow(in), r;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%') {                                 // %NAME%, the way settings written on Windows read
            size_t end = s.find('%', i + 1);
            if (end != std::string::npos) {
                const char* v = ::getenv(s.substr(i + 1, end - i - 1).c_str());
                if (v) r += v;
                i = end;
                continue;
            }
        }
        if (s[i] == '$' && i + 1 < s.size() && (isalpha((unsigned char)s[i + 1]) || s[i + 1] == '_')) {
            size_t j = i + 1;
            while (j < s.size() && (isalnum((unsigned char)s[j]) || s[j] == '_')) j++;
            const char* v = ::getenv(s.substr(i + 1, j - i - 1).c_str());
            if (v) r += v;
            i = j - 1;
            continue;
        }
        r.push_back(s[i]);
    }
    if (size == 0 || r.size() + 1 > size) return (DWORD)(r.size() + 1);
    widenInto(r, out, size);
    return (DWORD)(r.size() + 1);
}

DWORD GetTempPathW(DWORD size, LPWSTR out) {
    std::string p = envOr("TMPDIR", "/tmp");
    if (p.back() != '/') p.push_back('/');
    if (size == 0 || p.size() + 1 > size) return (DWORD)(p.size() + 1);
    widenInto(p, out, size);
    return (DWORD)p.size();
}

DWORD GetSystemDirectoryW(LPWSTR out, UINT size) {
    std::string p = "/usr/bin";
    if (size == 0 || p.size() + 1 > size) return (DWORD)(p.size() + 1);
    widenInto(p, out, size);
    return (DWORD)p.size();
}

DWORD GetWindowsDirectoryW(LPWSTR out, UINT size) {
    std::string p = "/usr";
    if (size == 0 || p.size() + 1 > size) return (DWORD)(p.size() + 1);
    widenInto(p, out, size);
    return (DWORD)p.size();
}

BOOL GetUserNameW(LPWSTR out, DWORD* size) {
    std::string n = envOr("USER", "");
    if (n.empty()) { if (passwd* pw = ::getpwuid(::geteuid())) n = pw->pw_name; }
    if (n.empty()) n = "user";
    if (!size || *size < n.size() + 1) { if (size) *size = (DWORD)(n.size() + 1); SetLastError(ERROR_INSUFFICIENT_BUFFER); return FALSE; }
    widenInto(n, out, *size);
    *size = (DWORD)(n.size() + 1);
    return TRUE;
}

HRESULT SHGetFolderPathW(void*, int csidl, HANDLE, DWORD, LPWSTR out) {
    std::string h = homeDir(), p;
    switch (csidl & 0xFF) {
        case CSIDL_APPDATA:                                 // settings: $XDG_CONFIG_HOME/ddm
        case (CSIDL_LOCAL_APPDATA & 0xFF): p = envOr("XDG_CONFIG_HOME", h + "/.config"); break;
        case CSIDL_PERSONAL: p = xdgUserDir("XDG_DOCUMENTS_DIR", h + "/Documents"); break;
        case CSIDL_DESKTOPDIRECTORY: p = xdgUserDir("XDG_DESKTOP_DIR", h + "/Desktop"); break;
        case CSIDL_PROFILE: p = h; break;
        case (CSIDL_PROGRAM_FILES & 0xFF): p = "/usr/lib"; break;
        case CSIDL_STARTUP: p = envOr("XDG_CONFIG_HOME", h + "/.config") + "/autostart"; break;
        default: p = h; break;
    }
    if (!out) return E_FAIL;
    widenInto(p, out, MAX_PATH);
    return S_OK;
}

HRESULT CoInitializeEx(LPVOID, DWORD) { return S_OK; }
void CoUninitialize() {}
void CoTaskMemFree(LPVOID p) { ::free(p); }

// ----------------------------------------------------------------- events
HANDLE CreateEventW(SECURITY_ATTRIBUTES*, BOOL manualReset, BOOL initial, LPCWSTR) {
    auto* e = new Event();
    e->manual = manualReset != 0;
    e->set = initial != 0;
    return (HANDLE)e;
}

BOOL SetEvent(HANDLE h) {
    if (!h || h == INVALID_HANDLE_VALUE) return FALSE;
    auto* e = (Event*)h;
    if (e->tag != Event::kTag) return FALSE;
    { std::lock_guard<std::mutex> g(e->mu); e->set = true; }
    e->cv.notify_all();
    return TRUE;
}

BOOL ResetEvent(HANDLE h) {
    if (!h || h == INVALID_HANDLE_VALUE) return FALSE;
    auto* e = (Event*)h;
    if (e->tag != Event::kTag) return FALSE;
    std::lock_guard<std::mutex> g(e->mu);
    e->set = false;
    return TRUE;
}

namespace ddm {
namespace plat {
bool closeEventHandle(HANDLE h) {   // CloseHandle in winfile.cpp asks each owner in turn
    if (!h || (uintptr_t)h <= 0x10000) return false;
    auto* e = (Event*)h;
    if (e->tag != Event::kTag) return false;
    delete e;
    return true;
}
} // namespace plat
} // namespace ddm

DWORD WaitForSingleObject(HANDLE h, DWORD ms) {
    if (!h || h == INVALID_HANDLE_VALUE) return WAIT_FAILED;
    auto* e = (Event*)h;
    if ((uintptr_t)h <= 0x10000 || e->tag != Event::kTag) return WAIT_FAILED;
    std::unique_lock<std::mutex> lk(e->mu);
    auto ready = [e] { return e->set; };
    if (ms == INFINITE) e->cv.wait(lk, ready);
    else if (!e->cv.wait_for(lk, std::chrono::milliseconds(ms), ready)) return WAIT_TIMEOUT;
    if (!e->manual) e->set = false;
    return WAIT_OBJECT_0;
}

// ----------------------------------------------------------------- known folders
// The GUID values are the real Windows ones, so a comparison against them behaves; what each resolves to is
// the XDG directory a Linux user keeps that content in.
const GUID FOLDERID_Downloads = {0x374DE290, 0x123F, 0x4565, {0x91, 0x64, 0x39, 0xC4, 0x92, 0x5E, 0x46, 0x7B}};
const GUID FOLDERID_Documents = {0xFDD39AD0, 0x238F, 0x46AF, {0xAD, 0xB4, 0x6C, 0x85, 0x48, 0x03, 0x69, 0xC7}};
const GUID FOLDERID_Desktop = {0xB4BFCC3A, 0xDB2C, 0x424C, {0xB0, 0x29, 0x7F, 0xE9, 0x9A, 0x87, 0xC6, 0x41}};
const GUID FOLDERID_Videos = {0x18989B1D, 0x99B5, 0x455B, {0x84, 0x1C, 0xAB, 0x7C, 0x74, 0xE4, 0xDD, 0xFC}};
const GUID FOLDERID_Music = {0x4BD8D571, 0x6D19, 0x48D3, {0xBE, 0x97, 0x42, 0x22, 0x20, 0x08, 0x0E, 0x43}};
const GUID FOLDERID_Pictures = {0x33E28130, 0x4E1E, 0x4676, {0x83, 0x5A, 0x98, 0x39, 0x5C, 0x3B, 0xC3, 0xBB}};
const GUID FOLDERID_RoamingAppData = {0x3EB685DB, 0x65F9, 0x4CF6, {0xA0, 0x3A, 0xE3, 0xEF, 0x65, 0x72, 0x9F, 0x3D}};
const GUID FOLDERID_LocalAppData = {0xF1B32785, 0x6FBA, 0x4FCF, {0x9D, 0x55, 0x7B, 0x8E, 0x7F, 0x15, 0x70, 0x91}};
const GUID FOLDERID_Profile = {0x5E6C858F, 0x0E22, 0x4760, {0x9A, 0xFE, 0xEA, 0x33, 0x17, 0xB6, 0x71, 0x73}};

static bool sameGuid(const GUID& a, const GUID& b) { return ::memcmp(&a, &b, sizeof(GUID)) == 0; }

HRESULT SHGetKnownFolderPath(REFKNOWNFOLDERID id, DWORD, HANDLE, PWSTR* out) {
    if (!out) return E_FAIL;
    std::string h = homeDir(), p;
    if (sameGuid(id, FOLDERID_Downloads)) p = xdgUserDir("XDG_DOWNLOAD_DIR", h + "/Downloads");
    else if (sameGuid(id, FOLDERID_Documents)) p = xdgUserDir("XDG_DOCUMENTS_DIR", h + "/Documents");
    else if (sameGuid(id, FOLDERID_Desktop)) p = xdgUserDir("XDG_DESKTOP_DIR", h + "/Desktop");
    else if (sameGuid(id, FOLDERID_Videos)) p = xdgUserDir("XDG_VIDEOS_DIR", h + "/Videos");
    else if (sameGuid(id, FOLDERID_Music)) p = xdgUserDir("XDG_MUSIC_DIR", h + "/Music");
    else if (sameGuid(id, FOLDERID_Pictures)) p = xdgUserDir("XDG_PICTURES_DIR", h + "/Pictures");
    else if (sameGuid(id, FOLDERID_RoamingAppData) || sameGuid(id, FOLDERID_LocalAppData))
        p = envOr("XDG_CONFIG_HOME", h + "/.config");
    else p = h;
    // The caller frees this with CoTaskMemFree, which here is free()
    auto* buf = (wchar_t*)::malloc((p.size() + 1) * sizeof(wchar_t));
    if (!buf) return E_FAIL;
    widenInto(p, buf, p.size() + 1);
    *out = buf;
    return S_OK;
}

// ----------------------------------------------------------------- "is this API available"
HMODULE LoadLibraryW(LPCWSTR) { return nullptr; }
HMODULE LoadLibraryA(LPCSTR) { return nullptr; }
BOOL FreeLibrary(HMODULE) { return TRUE; }
void* GetProcAddress(HMODULE, LPCSTR) { return nullptr; }
