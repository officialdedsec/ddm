// Talking to the browser helper: a named pipe on Windows, a Unix-domain socket here.
//
// The add-on speaks to DDM through ddmhost, and ddmhost speaks to DDM over this. On Windows that is
// \\.\pipe\ddm-<user>; on Linux it is a socket under $XDG_RUNTIME_DIR, which is the right home for a
// per-user socket: systemd creates it mode 0700 owned by the user, so no other account on the machine can
// reach it. Where there is no XDG_RUNTIME_DIR we fall back to a directory of our own under /tmp and set the
// mode ourselves, and the socket itself is created 0600 either way.
//
// Only what src/core/ipc.cpp uses is implemented: one listener, one client at a time, messages both ways.
#include "../winapi.hpp"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

namespace ddm { namespace plat {
std::string narrowUtf8(const wchar_t* w, size_t len);
std::wstring widenUtf8(const std::string& s);
int fdOf(HANDLE h);
HANDLE handleOf(int fd);
} }

using ddm::plat::fdOf;
using ddm::plat::handleOf;
using ddm::plat::narrowUtf8;

namespace {

struct Pipe {
    static constexpr uint32_t kTag = 0x50495045u;   // 'PIPE'
    uint32_t tag = kTag;
    int listener = -1;        // the server's listening socket
    int stream = -1;          // the connection in use, on either side
    std::string path;         // the socket file, removed when the server closes
    bool server = false;
};

std::string runtimeDir() {
    const char* r = ::getenv("XDG_RUNTIME_DIR");
    if (r && *r) {
        struct stat st{};
        if (::stat(r, &st) == 0 && S_ISDIR(st.st_mode)) return r;
    }
    // No runtime directory: make one of our own, owned by this user and reachable by nobody else.
    std::string fallback = "/tmp/ddm-" + std::to_string((long)::geteuid());
    ::mkdir(fallback.c_str(), 0700);
    ::chmod(fallback.c_str(), 0700);
    return fallback;
}

// \\.\pipe\ddm-something  ->  $XDG_RUNTIME_DIR/ddm-something.sock
std::string socketPath(const std::string& pipeName) {
    std::string name = pipeName;
    for (char& c : name)
        if (c == '\\' || c == '/') c = '\n';
    size_t last = name.find_last_of('\n');
    if (last != std::string::npos) name = name.substr(last + 1);
    if (name.empty()) name = "ddm";
    std::string p = runtimeDir() + "/" + name + ".sock";
    // sun_path is 108 bytes at most, and a long XDG_RUNTIME_DIR plus a long name can pass it
    if (p.size() >= sizeof(((sockaddr_un*)nullptr)->sun_path)) p = "/tmp/" + name + ".sock";
    return p;
}

bool fillAddr(sockaddr_un& a, const std::string& path) {
    if (path.size() >= sizeof a.sun_path) { SetLastError(ERROR_INVALID_PARAMETER); return false; }
    ::memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    ::memcpy(a.sun_path, path.c_str(), path.size());
    return true;
}

} // namespace

HANDLE CreateNamedPipeW(LPCWSTR name, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, SECURITY_ATTRIBUTES*) {
    std::string path = socketPath(name ? narrowUtf8(name, ::wcslen(name)) : std::string());
    int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) { SetLastError((DWORD)errno); return INVALID_HANDLE_VALUE; }
    sockaddr_un addr{};
    if (!fillAddr(addr, path)) { ::close(fd); return INVALID_HANDLE_VALUE; }

    // A socket left behind by a DDM that was killed would block binding; it is only removed once nothing is
    // listening on it, so a running DDM is never stepped on.
    if (::connect(fd, (sockaddr*)&addr, sizeof addr) == 0) {
        ::close(fd);
        SetLastError(ERROR_ALREADY_EXISTS);              // another DDM has this one
        return INVALID_HANDLE_VALUE;
    }
    ::unlink(path.c_str());
    ::close(fd);

    fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) { SetLastError((DWORD)errno); return INVALID_HANDLE_VALUE; }
    mode_t before = ::umask(0177);                       // the socket is created 0600, not 0666
    int rc = ::bind(fd, (sockaddr*)&addr, sizeof addr);
    ::umask(before);
    if (rc != 0 || ::listen(fd, 8) != 0) {
        SetLastError((DWORD)errno);
        ::close(fd);
        return INVALID_HANDLE_VALUE;
    }
    ::chmod(path.c_str(), 0600);
    auto* p = new Pipe();
    p->listener = fd;
    p->path = path;
    p->server = true;
    return (HANDLE)p;
}

BOOL ConnectNamedPipe(HANDLE pipe, OVERLAPPED*) {
    auto* p = (Pipe*)pipe;
    if (!pipe || (uintptr_t)pipe <= 0x10000 || p->tag != Pipe::kTag || p->listener < 0) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    if (p->stream >= 0) { SetLastError(ERROR_PIPE_CONNECTED); return TRUE; }
    int s = ::accept4(p->listener, nullptr, nullptr, SOCK_CLOEXEC);
    if (s < 0) { SetLastError(errno == EINTR ? ERROR_OPERATION_ABORTED : (DWORD)errno); return FALSE; }
    p->stream = s;
    return TRUE;
}

BOOL DisconnectNamedPipe(HANDLE pipe) {
    auto* p = (Pipe*)pipe;
    if (!pipe || (uintptr_t)pipe <= 0x10000 || p->tag != Pipe::kTag) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    if (p->stream >= 0) { ::close(p->stream); p->stream = -1; }
    return TRUE;
}

BOOL WaitNamedPipeW(LPCWSTR name, DWORD timeout) {
    std::string path = socketPath(name ? narrowUtf8(name, ::wcslen(name)) : std::string());
    struct stat st{};
    if (::stat(path.c_str(), &st) == 0) return TRUE;
    if (timeout == 0 || timeout == NMPWAIT_USE_DEFAULT_WAIT) { SetLastError(ERROR_FILE_NOT_FOUND); return FALSE; }
    for (DWORD waited = 0; waited < timeout; waited += 50) {
        Sleep(50);
        if (::stat(path.c_str(), &st) == 0) return TRUE;
    }
    SetLastError(ERROR_FILE_NOT_FOUND);
    return FALSE;
}

BOOL SetNamedPipeHandleState(HANDLE, DWORD*, DWORD*, DWORD*) {
    return TRUE;   // message framing is ipc.cpp's business; a stream socket carries whatever it is given
}

BOOL GetNamedPipeServerProcessId(HANDLE pipe, DWORD* pid) {
    auto* p = (Pipe*)pipe;
    if (!pipe || (uintptr_t)pipe <= 0x10000 || p->tag != Pipe::kTag || !pid) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    int fd = p->stream >= 0 ? p->stream : p->listener;
    ucred cr{};
    socklen_t len = sizeof cr;
    if (fd < 0 || ::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cr, &len) != 0) { SetLastError((DWORD)errno); return FALSE; }
    *pid = (DWORD)cr.pid;   // SO_PEERCRED is the kernel's word for who is on the other end, not the peer's
    return TRUE;
}

BOOL GetNamedPipeClientProcessId(HANDLE pipe, DWORD* pid) { return GetNamedPipeServerProcessId(pipe, pid); }

namespace ddm {
namespace plat {

// Reading and writing a pipe handle: CreateFileW on a pipe name gives one of these, not a descriptor.
int pipeStreamFd(HANDLE h) {
    if (!h || (uintptr_t)h <= 0x10000) return -1;
    auto* p = (Pipe*)h;
    return p->tag == Pipe::kTag ? p->stream : -1;
}

HANDLE connectPipe(const std::string& name) {
    std::string path = socketPath(name);
    int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) { SetLastError((DWORD)errno); return INVALID_HANDLE_VALUE; }
    sockaddr_un addr{};
    if (!fillAddr(addr, path)) { ::close(fd); return INVALID_HANDLE_VALUE; }
    if (::connect(fd, (sockaddr*)&addr, sizeof addr) != 0) {
        SetLastError(errno == ENOENT ? ERROR_FILE_NOT_FOUND : (DWORD)errno);
        ::close(fd);
        return INVALID_HANDLE_VALUE;
    }
    auto* p = new Pipe();
    p->stream = fd;
    return (HANDLE)p;
}

bool closePipeHandle(HANDLE h) {
    if (!h || (uintptr_t)h <= 0x10000) return false;
    auto* p = (Pipe*)h;
    if (p->tag != Pipe::kTag) return false;
    if (p->stream >= 0) ::close(p->stream);
    if (p->listener >= 0) ::close(p->listener);
    if (p->server && !p->path.empty()) ::unlink(p->path.c_str());
    delete p;
    return true;
}

} // namespace plat
} // namespace ddm

// ----------------------------------------------------------------- who is running this
BOOL OpenProcessToken(HANDLE, DWORD, HANDLE* token) {
    if (!token) return FALSE;
    *token = (HANDLE)(intptr_t)-2;   // a token here carries nothing: the answers come from the real uid
    return TRUE;
}

BOOL GetTokenInformation(HANDLE, int cls, LPVOID info, DWORD size, DWORD* returned) {
    if (cls == TokenElevation) {
        if (size < sizeof(TOKEN_ELEVATION) || !info) { if (returned) *returned = sizeof(TOKEN_ELEVATION); SetLastError(ERROR_INSUFFICIENT_BUFFER); return FALSE; }
        ((TOKEN_ELEVATION*)info)->TokenIsElevated = ::geteuid() == 0 ? 1 : 0;
        if (returned) *returned = sizeof(TOKEN_ELEVATION);
        return TRUE;
    }
    if (cls == TokenUser) {
        if (size < sizeof(TOKEN_USER) || !info) { if (returned) *returned = sizeof(TOKEN_USER); SetLastError(ERROR_INSUFFICIENT_BUFFER); return FALSE; }
        auto* u = (TOKEN_USER*)info;
        u->User.Sid = (void*)(uintptr_t)(::geteuid() + 1);   // not a real SID; only ever turned into a string
        u->User.Attributes = 0;
        if (returned) *returned = sizeof(TOKEN_USER);
        return TRUE;
    }
    SetLastError(ERROR_NOT_SUPPORTED);
    return FALSE;
}

BOOL ConvertSidToStringSidW(void* sid, LPWSTR* out) {
    if (!out) return FALSE;
    // Used to name per-user things. A uid is the Linux answer to the same question.
    std::string s = "uid-" + std::to_string((long)((uintptr_t)sid) - 1);
    auto* buf = (wchar_t*)::malloc((s.size() + 1) * sizeof(wchar_t));
    if (!buf) return FALSE;
    for (size_t i = 0; i < s.size(); i++) buf[i] = (wchar_t)s[i];
    buf[s.size()] = 0;
    *out = buf;
    return TRUE;
}

BOOL IsUserAnAdmin() { return ::geteuid() == 0 ? TRUE : FALSE; }
