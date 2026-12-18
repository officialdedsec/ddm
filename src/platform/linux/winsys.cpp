// The last few odds and ends: the environment block, "which Windows is this", the adapter table, sound, and
// the zone manager. See src/platform/winapi.hpp.
#include "../winapi.hpp"

#include <cstdlib>
#include <cstring>
#include <ifaddrs.h>
#include <net/if.h>
#include <fcntl.h>
#include <spawn.h>
#include <string>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

extern char** environ;

namespace ddm { namespace plat {
std::wstring widenUtf8(const std::string& s);
std::string narrowUtf8(const wchar_t* w, size_t len);
} }

using ddm::plat::narrowUtf8;
using ddm::plat::widenUtf8;

// ----------------------------------------------------------------- memory the API handed out
void* LocalFree(HLOCAL p) { ::free(p); return nullptr; }
void* GlobalFree(HGLOBAL p) { ::free(p); return nullptr; }

// ----------------------------------------------------------------- the environment, as one block
//
// name=value pairs one after another, each NUL-terminated, the lot ended by an extra NUL.
LPWSTR GetEnvironmentStringsW() {
    std::wstring block;
    for (char** e = environ; e && *e; e++) {
        block += widenUtf8(*e);
        block.push_back(L'\0');
    }
    block.push_back(L'\0');
    auto* out = (wchar_t*)::malloc(block.size() * sizeof(wchar_t));
    if (!out) return nullptr;
    ::memcpy(out, block.data(), block.size() * sizeof(wchar_t));
    return out;
}

BOOL FreeEnvironmentStringsW(LPWSTR block) { ::free(block); return TRUE; }

// ----------------------------------------------------------------- which Windows this is
BOOL GetVersionExW(OSVERSIONINFOW* info) {
    if (!info) return FALSE;
    // Zero, deliberately. Every "is this Windows 8 or newer" test in src/core then takes its older path,
    // which is the conservative one, instead of a made-up version sending it down a path that cannot work.
    DWORD keep = info->dwOSVersionInfoSize;
    ::memset(info, 0, keep ? keep : sizeof *info);
    info->dwOSVersionInfoSize = keep;
    return TRUE;
}

BOOL IsWow64Process(HANDLE, BOOL* wow64) {
    if (wow64) *wow64 = FALSE;   // nothing here is a 32-bit program on a 64-bit Windows
    return TRUE;
}

void GetNativeSystemInfo(void*) {}

// ----------------------------------------------------------------- pipe permissions
BOOL ConvertStringSecurityDescriptorToSecurityDescriptorW(LPCWSTR, DWORD, PSECURITY_DESCRIPTOR* out, PULONG size) {
    // Nothing to build: the socket is created 0600 inside a 0700 directory, which says the same thing an
    // SDDL string would. A non-null pointer is returned so the caller's cleanup path still works.
    if (out) *out = ::calloc(1, 1);
    if (size) *size = 1;
    return TRUE;
}

// ----------------------------------------------------------------- the adapter table
ULONG GetIfTable2(PMIB_IF_TABLE2* table) {
    if (!table) return ERROR_INVALID_PARAMETER;
    ifaddrs* list = nullptr;
    if (::getifaddrs(&list) != 0) return ERROR_NO_DATA;

    std::vector<std::pair<std::string, unsigned>> ifaces;   // name, flags
    for (ifaddrs* a = list; a; a = a->ifa_next) {
        if (!a->ifa_name) continue;
        std::string n = a->ifa_name;
        bool seen = false;
        for (auto& p : ifaces)
            if (p.first == n) { seen = true; break; }
        if (!seen) ifaces.emplace_back(n, a->ifa_flags);
    }
    ::freeifaddrs(list);
    if (ifaces.empty()) return ERROR_NO_DATA;

    size_t bytes = sizeof(MIB_IF_TABLE2) + (ifaces.size() > 0 ? (ifaces.size() - 1) * sizeof(MIB_IF_ROW2) : 0);
    auto* t = (MIB_IF_TABLE2*)::calloc(1, bytes);
    if (!t) return ERROR_NOT_ENOUGH_MEMORY;
    t->NumEntries = (ULONG)ifaces.size();
    for (size_t i = 0; i < ifaces.size(); i++) {
        MIB_IF_ROW2& r = t->Table[i];
        const std::string& n = ifaces[i].first;
        unsigned flags = ifaces[i].second;
        r.InterfaceIndex = ::if_nametoindex(n.c_str());
        r.InterfaceLuid = r.InterfaceIndex;
        std::wstring w = widenUtf8(n);
        size_t len = w.size() < 256 ? w.size() : 256;
        ::memcpy(r.Alias, w.c_str(), len * sizeof(wchar_t));
        ::memcpy(r.Description, w.c_str(), len * sizeof(wchar_t));
        r.Type = (flags & IFF_LOOPBACK) ? IF_TYPE_SOFTWARE_LOOPBACK : IF_TYPE_ETHERNET_CSMACD;
        r.OperStatus = (flags & IFF_UP) ? 1 : 2;
        r.AdminStatus = (flags & IFF_UP) ? 1 : 2;
        r.MediaConnectState = (flags & IFF_RUNNING) ? 1 : 2;
        r.Mtu = 1500;
        r.InterfaceAndOperStatusFlags.HardwareInterface = (flags & IFF_LOOPBACK) ? 0 : 1;
        r.InterfaceAndOperStatusFlags.FilterInterface = 0;
        r.InterfaceAndOperStatusFlags.ConnectorPresent = (flags & IFF_LOOPBACK) ? 0 : 1;
        r.InterfaceAndOperStatusFlags.NotMediaConnected = (flags & IFF_RUNNING) ? 0 : 1;
    }
    *table = t;
    return NO_ERROR;
}

void FreeMibTable(PVOID table) { ::free(table); }

// ----------------------------------------------------------------- sound
//
// DDM plays a short sound when a download finishes. Linux has no single way to do that from a program
// without pulling in a sound library, so this hands the file to whichever player the desktop already has.
// If none is there, nothing plays and nothing breaks - a missing chime is not worth a dependency.
namespace {

bool runDetached(const char* const argv[]) {
    pid_t pid = -1;
    posix_spawn_file_actions_t fa;
    ::posix_spawn_file_actions_init(&fa);
    ::posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    ::posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
    ::posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    int rc = ::posix_spawnp(&pid, argv[0], &fa, nullptr, (char* const*)argv, environ);
    ::posix_spawn_file_actions_destroy(&fa);
    if (rc != 0 || pid <= 0) return false;
    // Reaped on a thread of its own so a finished player never lingers as a zombie, and DDM never waits.
    std::thread([pid] { int st = 0; ::waitpid(pid, &st, 0); }).detach();
    return true;
}

bool haveProgram(const char* name) {
    const char* path = ::getenv("PATH");
    if (!path) path = "/usr/bin:/bin";
    std::string p(path), part;
    for (size_t i = 0; i <= p.size(); i++) {
        if (i == p.size() || p[i] == ':') {
            if (!part.empty()) {
                struct stat st{};
                if (::stat((part + "/" + name).c_str(), &st) == 0 && (st.st_mode & S_IXUSR)) return true;
            }
            part.clear();
        } else part.push_back(p[i]);
    }
    return false;
}

} // namespace

BOOL PlaySoundW(LPCWSTR sound, HMODULE, DWORD flags) {
    if (!sound || !*sound) return TRUE;                  // Windows uses this to stop playback; nothing to do
    if (flags & SND_MEMORY) return FALSE;                // playing from memory would need a sound library
    std::string path = narrowUtf8(sound, ::wcslen(sound));
    if (flags & SND_ALIAS) {                             // a system sound by name: the desktop's own event
        if (haveProgram("canberra-gtk-play")) {
            const char* argv[] = {"canberra-gtk-play", "-i", "complete", nullptr};
            return runDetached(argv) ? TRUE : FALSE;
        }
        return FALSE;
    }
    struct stat st{};
    if (::stat(path.c_str(), &st) != 0) return FALSE;
    if (haveProgram("canberra-gtk-play")) {
        const char* argv[] = {"canberra-gtk-play", "-f", path.c_str(), nullptr};
        if (runDetached(argv)) return TRUE;
    }
    if (haveProgram("paplay")) {
        const char* argv[] = {"paplay", path.c_str(), nullptr};
        if (runDetached(argv)) return TRUE;
    }
    if (haveProgram("aplay")) {
        const char* argv[] = {"aplay", "-q", path.c_str(), nullptr};
        if (runDetached(argv)) return TRUE;
    }
    if (haveProgram("ffplay")) {
        const char* argv[] = {"ffplay", "-nodisp", "-autoexit", "-loglevel", "quiet", path.c_str(), nullptr};
        if (runDetached(argv)) return TRUE;
    }
    return FALSE;
}

// ----------------------------------------------------------------- the zone manager
HRESULT CoInternetCreateSecurityManager(void*, IInternetSecurityManager** out, DWORD) {
    if (out) *out = nullptr;
    return E_FAIL;   // no zone manager here: motw.cpp falls back to the extended attribute
}

BOOL ProcessIdToSessionId(DWORD, DWORD* session) {
    if (session) *session = 1;   // see the note in winapi.hpp: one session per user, and it is this one
    return TRUE;
}
