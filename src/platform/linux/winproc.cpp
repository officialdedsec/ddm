// Running another program, and pipes to talk to it. See src/platform/winapi.hpp.
//
// DDM starts ffmpeg to join a video's picture and sound and to make MP3s, and starts the browser helper. On
// Windows a job object guarantees the child dies when DDM does. Here the child is put in its own process
// group and the group is signalled, which has the same effect and is how Unix expresses it.
#include "../winapi.hpp"

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <map>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace ddm { namespace plat {
std::string unixPath(LPCWSTR path);
std::string narrowUtf8(const wchar_t* w, size_t len);
std::wstring widenUtf8(const std::string& s);
int fdOf(HANDLE h);
HANDLE handleOf(int fd);
} }

using ddm::plat::fdOf;
using ddm::plat::handleOf;
using ddm::plat::narrowUtf8;
using ddm::plat::unixPath;
using ddm::plat::widenUtf8;

namespace {

// A started program. The handle is a pointer to one of these, tagged so CloseHandle can tell it from an fd.
struct Child {
    static constexpr uint32_t kTag = 0x43484C44u;   // 'CHLD'
    uint32_t tag = kTag;
    pid_t pid = -1;
    pid_t group = -1;
    bool reaped = false;
    int status = 0;
};

// A job object: the process group its members were put into.
struct Job {
    static constexpr uint32_t kTag = 0x4A4F4221u;   // 'JOB!'
    uint32_t tag = kTag;
    std::mutex mu;
    std::vector<pid_t> groups;
    bool killOnClose = true;
};

std::string narrow(LPCWSTR w) { return w ? narrowUtf8(w, ::wcslen(w)) : std::string(); }

// Split a Windows command line into argv the way CommandLineToArgvW does: double quotes group, a backslash
// only escapes when it runs into a quote. DDM builds these itself, but it builds them Windows-style.
std::vector<std::string> splitCommandLine(const std::string& line) {
    std::vector<std::string> out;
    std::string cur;
    bool inQuotes = false, any = false;
    size_t i = 0;
    while (i < line.size()) {
        char c = line[i];
        if (c == '\\') {
            size_t slashes = 0;
            while (i < line.size() && line[i] == '\\') { slashes++; i++; }
            if (i < line.size() && line[i] == '"') {
                cur.append(slashes / 2, '\\');
                if (slashes % 2) { cur.push_back('"'); i++; }
                else { inQuotes = !inQuotes; i++; }
            } else cur.append(slashes, '\\');
            any = true;
            continue;
        }
        if (c == '"') { inQuotes = !inQuotes; any = true; i++; continue; }
        if (!inQuotes && (c == ' ' || c == '\t')) {
            if (any || !cur.empty()) { out.push_back(cur); cur.clear(); any = false; }
            while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) i++;
            continue;
        }
        cur.push_back(c);
        any = true;
        i++;
    }
    if (any || !cur.empty()) out.push_back(cur);
    return out;
}

// Wait for a child without blocking, so GetExitCodeProcess can answer STILL_ACTIVE.
bool collect(Child* c, bool block) {
    if (c->reaped) return true;
    int st = 0;
    pid_t r = ::waitpid(c->pid, &st, block ? 0 : WNOHANG);
    if (r == c->pid) { c->status = st; c->reaped = true; return true; }
    if (r < 0 && errno == ECHILD) { c->status = 0; c->reaped = true; return true; }
    return false;
}

} // namespace

// ----------------------------------------------------------------- pipes
BOOL CreatePipe(HANDLE* readEnd, HANDLE* writeEnd, SECURITY_ATTRIBUTES* sa, DWORD) {
    int fds[2];
    if (::pipe(fds) != 0) { SetLastError((DWORD)errno); return FALSE; }
    // A pipe DDM hands to a child must survive exec; one it keeps to itself must not. bInheritHandle says
    // which, and SetHandleInformation later adjusts the end that should not be passed on.
    bool inherit = sa && sa->bInheritHandle;
    if (!inherit) {
        ::fcntl(fds[0], F_SETFD, FD_CLOEXEC);
        ::fcntl(fds[1], F_SETFD, FD_CLOEXEC);
    }
    if (readEnd) *readEnd = handleOf(fds[0]);
    if (writeEnd) *writeEnd = handleOf(fds[1]);
    return TRUE;
}

BOOL SetHandleInformation(HANDLE h, DWORD mask, DWORD flags) {
    int fd = fdOf(h);
    if (fd < 0) return TRUE;                       // not a descriptor: nothing to say about inheritance
    if (mask & HANDLE_FLAG_INHERIT) {
        int cur = ::fcntl(fd, F_GETFD);
        if (cur < 0) { SetLastError((DWORD)errno); return FALSE; }
        int want = (flags & HANDLE_FLAG_INHERIT) ? (cur & ~FD_CLOEXEC) : (cur | FD_CLOEXEC);
        if (::fcntl(fd, F_SETFD, want) < 0) { SetLastError((DWORD)errno); return FALSE; }
    }
    return TRUE;
}

BOOL DuplicateHandle(HANDLE, HANDLE src, HANDLE, HANDLE* dst, DWORD, BOOL inherit, DWORD) {
    int fd = fdOf(src);
    if (fd < 0 || !dst) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    int copy = inherit ? ::dup(fd) : ::fcntl(fd, F_DUPFD_CLOEXEC, 0);
    if (copy < 0) { SetLastError((DWORD)errno); return FALSE; }
    *dst = handleOf(copy);
    return TRUE;
}

// ----------------------------------------------------------------- starting a program
BOOL CreateProcessW(LPCWSTR app, LPWSTR cmdLine, SECURITY_ATTRIBUTES*, SECURITY_ATTRIBUTES*, BOOL inherit,
                    DWORD flags, LPVOID, LPCWSTR cwd, STARTUPINFOW* si, PROCESS_INFORMATION* pi) {
    std::vector<std::string> argv;
    if (cmdLine && *cmdLine) argv = splitCommandLine(narrow(cmdLine));
    if (app && *app) {
        std::string exe = unixPath(app);
        if (argv.empty()) argv.push_back(exe);
        else argv[0] = exe;                         // lpApplicationName wins over argv[0], as on Windows
    }
    if (argv.empty()) { SetLastError(ERROR_INVALID_PARAMETER); return FALSE; }

    std::vector<char*> cargv;
    cargv.reserve(argv.size() + 1);
    for (std::string& a : argv) cargv.push_back(const_cast<char*>(a.c_str()));
    cargv.push_back(nullptr);

    std::string dir = cwd ? unixPath(cwd) : std::string();
    int inFd = -1, outFd = -1, errFd = -1;
    if (si && (si->dwFlags & STARTF_USESTDHANDLES)) {
        inFd = fdOf(si->hStdInput);
        outFd = fdOf(si->hStdOutput);
        errFd = fdOf(si->hStdError);
    }

    // A pipe to hear why exec failed: without it the child would just vanish and DDM would see a process
    // that started and died, instead of "that program is not installed".
    int tell[2];
    if (::pipe(tell) != 0) { SetLastError((DWORD)errno); return FALSE; }
    ::fcntl(tell[1], F_SETFD, FD_CLOEXEC);

    pid_t pid = ::fork();
    if (pid < 0) { ::close(tell[0]); ::close(tell[1]); SetLastError((DWORD)errno); return FALSE; }

    if (pid == 0) {
        ::close(tell[0]);
        ::setpgid(0, 0);                            // its own group, so it can be ended as one
        if (inFd >= 0) ::dup2(inFd, 0);
        if (outFd >= 0) ::dup2(outFd, 1);
        if (errFd >= 0) ::dup2(errFd, 2);
        if (inFd < 0 || outFd < 0 || errFd < 0) {   // anything not redirected goes to /dev/null, not to DDM's
            int dn = ::open("/dev/null", O_RDWR);
            if (dn >= 0) {
                if (inFd < 0) ::dup2(dn, 0);
                if (outFd < 0) ::dup2(dn, 1);
                if (errFd < 0) ::dup2(dn, 2);
                if (dn > 2) ::close(dn);
            }
        }
        if (!inherit)
            for (int fd = 3; fd < 256; fd++)
                if (fd != tell[1]) ::close(fd);
        if (!dir.empty() && ::chdir(dir.c_str()) != 0) { /* carry on in the current directory */ }
        ::signal(SIGPIPE, SIG_DFL);
        ::execvp(cargv[0], cargv.data());
        int e = errno;                              // exec failed: say so down the pipe, then leave
        ssize_t ignored = ::write(tell[1], &e, sizeof e);
        (void)ignored;
        ::_exit(127);
    }

    ::close(tell[1]);
    ::setpgid(pid, pid);                            // race-free: both sides set it
    int childErr = 0;
    ssize_t n = ::read(tell[0], &childErr, sizeof childErr);
    ::close(tell[0]);
    if (n == (ssize_t)sizeof childErr) {            // it never got off the ground
        int st = 0;
        ::waitpid(pid, &st, 0);
        SetLastError(childErr == ENOENT ? ERROR_FILE_NOT_FOUND : (DWORD)childErr);
        return FALSE;
    }

    auto* c = new Child();
    c->pid = pid;
    c->group = pid;
    if (pi) {
        *pi = PROCESS_INFORMATION{};
        pi->hProcess = (HANDLE)c;
        pi->hThread = nullptr;                      // there are no thread handles here
        pi->dwProcessId = (DWORD)pid;
        pi->dwThreadId = 0;
    } else delete c;
    (void)flags;
    return TRUE;
}

BOOL GetExitCodeProcess(HANDLE proc, DWORD* code) {
    auto* c = (Child*)proc;
    if (!proc || (uintptr_t)proc <= 0x10000 || c->tag != Child::kTag) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    if (!collect(c, false)) { if (code) *code = STILL_ACTIVE; return TRUE; }
    if (code) {
        if (WIFEXITED(c->status)) *code = (DWORD)WEXITSTATUS(c->status);
        else if (WIFSIGNALED(c->status)) *code = (DWORD)(128 + WTERMSIG(c->status));
        else *code = 0;
    }
    return TRUE;
}

BOOL TerminateProcess(HANDLE proc, UINT) {
    auto* c = (Child*)proc;
    if (!proc || (uintptr_t)proc <= 0x10000 || c->tag != Child::kTag) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    if (c->reaped) return TRUE;
    ::kill(c->pid, SIGKILL);
    collect(c, true);
    return TRUE;
}

HANDLE OpenProcess(DWORD, BOOL, DWORD pid) {
    if (::kill((pid_t)pid, 0) != 0 && errno == ESRCH) { SetLastError(ERROR_FILE_NOT_FOUND); return nullptr; }
    auto* c = new Child();                          // not our child: it can be asked about but not waited for
    c->pid = (pid_t)pid;
    c->group = (pid_t)pid;
    return (HANDLE)c;
}

BOOL QueryFullProcessImageNameW(HANDLE proc, DWORD, LPWSTR out, DWORD* size) {
    auto* c = (Child*)proc;
    if (!proc || (uintptr_t)proc <= 0x10000 || c->tag != Child::kTag || !out || !size) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    std::string link = "/proc/" + std::to_string((long)c->pid) + "/exe";
    char buf[4096];
    ssize_t n = ::readlink(link.c_str(), buf, sizeof buf - 1);
    if (n <= 0) { SetLastError(ERROR_FILE_NOT_FOUND); return FALSE; }
    buf[n] = 0;
    std::wstring w = widenUtf8(buf);
    if (w.size() + 1 > *size) { *size = (DWORD)(w.size() + 1); SetLastError(ERROR_INSUFFICIENT_BUFFER); return FALSE; }
    ::memcpy(out, w.c_str(), (w.size() + 1) * sizeof(wchar_t));
    *size = (DWORD)w.size();
    return TRUE;
}

DWORD ResumeThread(HANDLE) { return 1; }            // nothing is ever started suspended here

// ----------------------------------------------------------------- job objects as process groups
HANDLE CreateJobObjectW(SECURITY_ATTRIBUTES*, LPCWSTR) { return (HANDLE)new Job(); }

BOOL SetInformationJobObject(HANDLE job, int cls, LPVOID info, DWORD) {
    auto* j = (Job*)job;
    if (!job || (uintptr_t)job <= 0x10000 || j->tag != Job::kTag) return FALSE;
    if (cls == JobObjectExtendedLimitInformation && info) {
        auto* e = (JOBOBJECT_EXTENDED_LIMIT_INFORMATION*)info;
        j->killOnClose = (e->BasicLimitInformation.LimitFlags & JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE) != 0;
    }
    return TRUE;
}

BOOL AssignProcessToJobObject(HANDLE job, HANDLE proc) {
    auto* j = (Job*)job;
    auto* c = (Child*)proc;
    if (!job || (uintptr_t)job <= 0x10000 || j->tag != Job::kTag) return FALSE;
    if (!proc || (uintptr_t)proc <= 0x10000 || c->tag != Child::kTag) return FALSE;
    std::lock_guard<std::mutex> g(j->mu);
    j->groups.push_back(c->group);
    return TRUE;
}

BOOL TerminateJobObject(HANDLE job, UINT) {
    auto* j = (Job*)job;
    if (!job || (uintptr_t)job <= 0x10000 || j->tag != Job::kTag) return FALSE;
    std::lock_guard<std::mutex> g(j->mu);
    for (pid_t grp : j->groups)
        if (grp > 0) ::kill(-grp, SIGKILL);          // the whole group, children of children included
    j->groups.clear();
    return TRUE;
}

// CloseHandle in winfile.cpp forwards anything that isn't a descriptor here, so a child or a job is freed.
namespace ddm {
namespace plat {
bool closeProcessHandle(HANDLE h) {
    if (!h || (uintptr_t)h <= 0x10000) return false;
    auto* c = (Child*)h;
    if (c->tag == Child::kTag) {
        if (!c->reaped) { collect(c, false); }       // don't block, but don't leave a zombie if it has gone
        delete c;
        return true;
    }
    auto* j = (Job*)h;
    if (j->tag == Job::kTag) {
        if (j->killOnClose) TerminateJobObject(h, 0);
        delete j;
        return true;
    }
    return false;
}
} // namespace plat
} // namespace ddm

// ----------------------------------------------------------------- sparse files
BOOL DeviceIoControl(HANDLE h, DWORD code, LPVOID, DWORD, LPVOID, DWORD, DWORD* returned, OVERLAPPED*) {
    if (returned) *returned = 0;
    // A file with a hole in it is already sparse on every Linux filesystem DDM will meet, so asking for it
    // is a no-op rather than a failure: the engine skips writing gigabytes of zeroes either way.
    if (code == FSCTL_SET_SPARSE || code == FSCTL_SET_ZERO_DATA) return fdOf(h) >= 0 ? TRUE : FALSE;
    SetLastError(ERROR_NOT_SUPPORTED);
    return FALSE;
}
