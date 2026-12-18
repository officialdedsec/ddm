// Files, directories and the shell's delete, on POSIX. See src/platform/winapi.hpp for why this exists.
#include "../winapi.hpp"

#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <unistd.h>
#include <vector>

namespace {

thread_local DWORD g_lastError = ERROR_SUCCESS;

DWORD fromErrno(int e) {
    switch (e) {
        case 0: return ERROR_SUCCESS;
        case ENOENT: return ERROR_FILE_NOT_FOUND;
        case ENOTDIR: return ERROR_PATH_NOT_FOUND;
        case EACCES: case EPERM: case EROFS: return ERROR_ACCESS_DENIED;
        case EBADF: return ERROR_INVALID_HANDLE;
        case ENOMEM: return ERROR_NOT_ENOUGH_MEMORY;
        case EEXIST: return ERROR_FILE_EXISTS;
        case EAGAIN: return ERROR_SHARING_VIOLATION;
        case ECANCELED: return ERROR_OPERATION_ABORTED;
        default: return (DWORD)e;
    }
}

void fail() { g_lastError = fromErrno(errno); }
void ok() { g_lastError = ERROR_SUCCESS; }

// Directory walks keep state between FindFirstFileW and FindNextFileW; FindClose frees it. The handle is a
// pointer to one of these rather than a file descriptor, so it is tagged to tell the two apart.
struct Walk {
    static constexpr uint32_t kTag = 0x57414C4Bu;   // 'WALK'
    uint32_t tag = kTag;
    DIR* dir = nullptr;
    std::string base, pattern;
};

constexpr uintptr_t kFdBias = 1;

} // namespace

namespace ddm {
namespace plat {

std::string narrowUtf8(const wchar_t* w, size_t len);   // winutf8.cpp

// Handles that are not file descriptors belong to whichever part of the platform layer made them, and
// CloseHandle asks each in turn.
bool closeProcessHandle(HANDLE h);   // winproc.cpp: a started program, or a job
bool closeEventHandle(HANDLE h);     // winmisc.cpp
bool closePipeHandle(HANDLE h);      // winpipe.cpp

std::string unixPath(const std::wstring& path) {
    std::string out = narrowUtf8(path.c_str(), path.size());
    // \\?\C:\x and C:\x both become /x: a path that came from a settings file written on Windows still opens
    if (out.rfind("\\\\?\\", 0) == 0) out.erase(0, 4);
    if (out.size() >= 2 && out[1] == ':' && ((out[0] >= 'A' && out[0] <= 'Z') || (out[0] >= 'a' && out[0] <= 'z')))
        out.erase(0, 2);
    for (char& c : out)
        if (c == '\\') c = '/';
    return out;
}

std::string unixPath(LPCWSTR path) { return path ? unixPath(std::wstring(path)) : std::string(); }

int fdOf(HANDLE h) {
    if (!h || h == INVALID_HANDLE_VALUE) return -1;
    uintptr_t v = (uintptr_t)h;
    if (v > 0x10000) return -1;            // a pointer, not a descriptor: a Walk or an event
    return (int)(v - kFdBias);
}

HANDLE handleOf(int fd) { return fd < 0 ? INVALID_HANDLE_VALUE : (HANDLE)(uintptr_t)(fd + kFdBias); }

} // namespace plat
} // namespace ddm

using ddm::plat::fdOf;
using ddm::plat::handleOf;
using ddm::plat::unixPath;

// ----------------------------------------------------------------- open, close, read, write
HANDLE CreateFileW(LPCWSTR path, DWORD access, DWORD, SECURITY_ATTRIBUTES*, DWORD disposition, DWORD flags,
                   HANDLE) {
    std::string p = unixPath(path);
    int mode = 0;
    bool r = (access & GENERIC_READ) != 0, w = (access & GENERIC_WRITE) != 0;
    mode = w && r ? O_RDWR : w ? O_WRONLY : O_RDONLY;
    switch (disposition) {
        case CREATE_NEW: mode |= O_CREAT | O_EXCL; break;
        case CREATE_ALWAYS: mode |= O_CREAT | O_TRUNC; break;
        case OPEN_ALWAYS: mode |= O_CREAT; break;
        case TRUNCATE_EXISTING: mode |= O_TRUNC; break;
        default: break;                                   // OPEN_EXISTING
    }
    if (flags & FILE_FLAG_WRITE_THROUGH) mode |= O_DSYNC;
    // FILE_FLAG_BACKUP_SEMANTICS is how Windows opens a directory; O_DIRECTORY is the same intent
    if ((flags & FILE_FLAG_BACKUP_SEMANTICS) && !w) mode |= O_DIRECTORY;
    int fd = ::open(p.c_str(), mode | O_CLOEXEC, 0644);
    if (fd < 0) { fail(); return INVALID_HANDLE_VALUE; }
    if (disposition == OPEN_ALWAYS || disposition == CREATE_NEW) {
        // Windows reports ERROR_ALREADY_EXISTS here while still returning the handle
        struct stat st{};
        if (::fstat(fd, &st) == 0 && st.st_size > 0) g_lastError = ERROR_ALREADY_EXISTS;
        else ok();
    } else ok();
#if defined(POSIX_FADV_SEQUENTIAL)
    if (flags & FILE_FLAG_SEQUENTIAL_SCAN) ::posix_fadvise(fd, 0, 0, POSIX_FADV_SEQUENTIAL);
    if (flags & FILE_FLAG_RANDOM_ACCESS) ::posix_fadvise(fd, 0, 0, POSIX_FADV_RANDOM);
#endif
    return handleOf(fd);
}

BOOL CloseHandle(HANDLE h) {
    if (h && h != INVALID_HANDLE_VALUE && (uintptr_t)h > 0x10000) {
        auto* w = (Walk*)h;                               // a directory walk, a child, a job or an event
        if (w->tag == Walk::kTag) { if (w->dir) ::closedir(w->dir); delete w; ok(); return TRUE; }
        if (ddm::plat::closeProcessHandle(h)) { ok(); return TRUE; }
        if (ddm::plat::closeEventHandle(h)) { ok(); return TRUE; }
        if (ddm::plat::closePipeHandle(h)) { ok(); return TRUE; }
    }
    int fd = fdOf(h);
    if (fd < 0) { g_lastError = ERROR_INVALID_HANDLE; return FALSE; }
    if (::close(fd) != 0) { fail(); return FALSE; }
    ok();
    return TRUE;
}

BOOL ReadFile(HANDLE h, LPVOID buf, DWORD toRead, DWORD* read, OVERLAPPED* ov) {
    int fd = fdOf(h);
    if (fd < 0) { g_lastError = ERROR_INVALID_HANDLE; return FALSE; }
    // An OVERLAPPED carries the offset to read at. Using pread rather than seek-then-read is what makes it
    // safe for several of a download's connections to work on one file at once.
    if (ov) {
        off_t at = (off_t)(((uint64_t)ov->OffsetHigh << 32) | ov->Offset);
        ssize_t n = ::pread(fd, buf, toRead, at);
        if (n < 0) { fail(); if (read) *read = 0; return FALSE; }
        if (read) *read = (DWORD)n;
        ok();
        return TRUE;
    }
    size_t got = 0;
    auto* p = (char*)buf;
    while (got < toRead) {                                // a short read is normal on a pipe; keep going
        ssize_t n = ::read(fd, p + got, toRead - got);
        if (n < 0) {
            if (errno == EINTR) continue;
            fail();
            if (read) *read = (DWORD)got;
            return FALSE;
        }
        if (n == 0) break;
        got += (size_t)n;
        break;                                            // one read, like Windows: the caller loops
    }
    if (read) *read = (DWORD)got;
    ok();
    return TRUE;
}

BOOL WriteFile(HANDLE h, LPCVOID buf, DWORD toWrite, DWORD* written, OVERLAPPED* ov) {
    int fd = fdOf(h);
    if (fd < 0) { g_lastError = ERROR_INVALID_HANDLE; return FALSE; }
    size_t done = 0;
    auto* p = (const char*)buf;
    if (ov) {                                             // write this part where it belongs, see ReadFile
        off_t at = (off_t)(((uint64_t)ov->OffsetHigh << 32) | ov->Offset);
        while (done < toWrite) {
            ssize_t n = ::pwrite(fd, p + done, toWrite - done, at + (off_t)done);
            if (n < 0) {
                if (errno == EINTR) continue;
                fail();
                if (written) *written = (DWORD)done;
                return FALSE;
            }
            done += (size_t)n;
        }
        if (written) *written = (DWORD)done;
        ok();
        return TRUE;
    }
    while (done < toWrite) {
        ssize_t n = ::write(fd, p + done, toWrite - done);
        if (n < 0) {
            if (errno == EINTR) continue;
            fail();
            if (written) *written = (DWORD)done;
            return FALSE;
        }
        done += (size_t)n;
    }
    if (written) *written = (DWORD)done;
    ok();
    return TRUE;
}

BOOL SetFilePointerEx(HANDLE h, LARGE_INTEGER move, LARGE_INTEGER* newPos, DWORD from) {
    int fd = fdOf(h);
    if (fd < 0) { g_lastError = ERROR_INVALID_HANDLE; return FALSE; }
    int whence = from == FILE_END ? SEEK_END : from == FILE_CURRENT ? SEEK_CUR : SEEK_SET;
    off_t r = ::lseek(fd, (off_t)move.QuadPart, whence);
    if (r == (off_t)-1) { fail(); return FALSE; }
    if (newPos) newPos->QuadPart = r;
    ok();
    return TRUE;
}

DWORD SetFilePointer(HANDLE h, LONG low, LONG* high, DWORD from) {
    LARGE_INTEGER move{};
    move.QuadPart = high ? ((LONGLONG)*high << 32) | (DWORD)low : low;
    LARGE_INTEGER out{};
    if (!SetFilePointerEx(h, move, &out, from)) return INVALID_SET_FILE_POINTER;
    if (high) *high = (LONG)(out.QuadPart >> 32);
    return (DWORD)(out.QuadPart & 0xFFFFFFFFu);
}

BOOL SetEndOfFile(HANDLE h) {
    int fd = fdOf(h);
    if (fd < 0) { g_lastError = ERROR_INVALID_HANDLE; return FALSE; }
    off_t at = ::lseek(fd, 0, SEEK_CUR);
    if (at == (off_t)-1 || ::ftruncate(fd, at) != 0) { fail(); return FALSE; }
    ok();
    return TRUE;
}

BOOL GetFileSizeEx(HANDLE h, LARGE_INTEGER* size) {
    int fd = fdOf(h);
    struct stat st{};
    if (fd < 0 || ::fstat(fd, &st) != 0) { fail(); return FALSE; }
    if (size) size->QuadPart = st.st_size;
    ok();
    return TRUE;
}

BOOL FlushFileBuffers(HANDLE h) {
    int fd = fdOf(h);
    if (fd < 0 || ::fsync(fd) != 0) { fail(); return FALSE; }
    ok();
    return TRUE;
}

// ----------------------------------------------------------------- time stamps on files
namespace {
FILETIME toFileTime(time_t t, long nsec) {
    // Windows counts 100-nanosecond ticks from 1601-01-01; Unix counts seconds from 1970-01-01
    unsigned long long ticks = (unsigned long long)(t + 11644473600LL) * 10000000ULL + (unsigned long long)(nsec / 100);
    FILETIME ft{};
    ft.dwLowDateTime = (DWORD)(ticks & 0xFFFFFFFFULL);
    ft.dwHighDateTime = (DWORD)(ticks >> 32);
    return ft;
}
time_t fromFileTime(const FILETIME& ft) {
    unsigned long long ticks = ((unsigned long long)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
    return (time_t)(ticks / 10000000ULL) - 11644473600LL;
}
} // namespace

BOOL GetFileTime(HANDLE h, FILETIME* created, FILETIME* accessed, FILETIME* written) {
    int fd = fdOf(h);
    struct stat st{};
    if (fd < 0 || ::fstat(fd, &st) != 0) { fail(); return FALSE; }
    // Unix has no creation time on every filesystem; the change time is the closest honest answer
    if (created) *created = toFileTime(st.st_ctime, 0);
    if (accessed) *accessed = toFileTime(st.st_atime, 0);
    if (written) *written = toFileTime(st.st_mtime, 0);
    ok();
    return TRUE;
}

BOOL SetFileTime(HANDLE h, const FILETIME*, const FILETIME* accessed, const FILETIME* written) {
    int fd = fdOf(h);
    if (fd < 0) { g_lastError = ERROR_INVALID_HANDLE; return FALSE; }
    struct timespec ts[2];
    ts[0].tv_nsec = accessed ? 0 : UTIME_OMIT;
    ts[0].tv_sec = accessed ? fromFileTime(*accessed) : 0;
    ts[1].tv_nsec = written ? 0 : UTIME_OMIT;
    ts[1].tv_sec = written ? fromFileTime(*written) : 0;
    if (::futimens(fd, ts) != 0) { fail(); return FALSE; }
    ok();
    return TRUE;
}

// ----------------------------------------------------------------- paths
BOOL DeleteFileW(LPCWSTR path) {
    if (::unlink(unixPath(path).c_str()) != 0) { fail(); return FALSE; }
    ok();
    return TRUE;
}

BOOL MoveFileExW(LPCWSTR from, LPCWSTR to, DWORD flags) {
    std::string a = unixPath(from), b = unixPath(to);
    if (!(flags & MOVEFILE_REPLACE_EXISTING)) {
        struct stat st{};
        if (::stat(b.c_str(), &st) == 0) { g_lastError = ERROR_ALREADY_EXISTS; return FALSE; }
    }
    if (::rename(a.c_str(), b.c_str()) == 0) { ok(); return TRUE; }
    if (errno != EXDEV || !(flags & MOVEFILE_COPY_ALLOWED)) { fail(); return FALSE; }
    if (!CopyFileW(from, to, FALSE)) return FALSE;        // across filesystems: copy, then drop the original
    ::unlink(a.c_str());
    ok();
    return TRUE;
}

BOOL CopyFileW(LPCWSTR from, LPCWSTR to, BOOL failIfExists) {
    std::string a = unixPath(from), b = unixPath(to);
    int in = ::open(a.c_str(), O_RDONLY | O_CLOEXEC);
    if (in < 0) { fail(); return FALSE; }
    struct stat st{};
    ::fstat(in, &st);
    int out = ::open(b.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC | (failIfExists ? O_EXCL : O_TRUNC), st.st_mode & 0777);
    if (out < 0) { fail(); ::close(in); return FALSE; }
    std::vector<char> buf(256 * 1024);
    bool good = true;
    for (;;) {
        ssize_t n = ::read(in, buf.data(), buf.size());
        if (n < 0) { if (errno == EINTR) continue; fail(); good = false; break; }
        if (n == 0) break;
        ssize_t done = 0;
        while (done < n) {
            ssize_t w = ::write(out, buf.data() + done, (size_t)(n - done));
            if (w < 0) { if (errno == EINTR) continue; fail(); good = false; break; }
            done += w;
        }
        if (!good) break;
    }
    ::close(in);
    ::close(out);
    if (!good) ::unlink(b.c_str());
    else ok();
    return good ? TRUE : FALSE;
}

BOOL CreateDirectoryW(LPCWSTR path, SECURITY_ATTRIBUTES*) {
    if (::mkdir(unixPath(path).c_str(), 0755) != 0) { fail(); return FALSE; }
    ok();
    return TRUE;
}

BOOL RemoveDirectoryW(LPCWSTR path) {
    if (::rmdir(unixPath(path).c_str()) != 0) { fail(); return FALSE; }
    ok();
    return TRUE;
}

DWORD GetFileAttributesW(LPCWSTR path) {
    std::string p = unixPath(path);
    struct stat st{};
    if (::stat(p.c_str(), &st) != 0) { fail(); return INVALID_FILE_ATTRIBUTES; }
    DWORD a = 0;
    if (S_ISDIR(st.st_mode)) a |= FILE_ATTRIBUTE_DIRECTORY;
    if (!(st.st_mode & S_IWUSR)) a |= FILE_ATTRIBUTE_READONLY;
    size_t slash = p.find_last_of('/');
    std::string name = slash == std::string::npos ? p : p.substr(slash + 1);
    if (name.size() > 1 && name[0] == '.') a |= FILE_ATTRIBUTE_HIDDEN;   // a dotfile is Unix for hidden
    if (!a) a = FILE_ATTRIBUTE_NORMAL;
    ok();
    return a;
}

BOOL SetFileAttributesW(LPCWSTR path, DWORD attrs) {
    std::string p = unixPath(path);
    struct stat st{};
    if (::stat(p.c_str(), &st) != 0) { fail(); return FALSE; }
    mode_t m = st.st_mode & 07777;
    // Only the read-only bit maps onto anything here; hidden is the file's name, and the rest mean nothing
    if (attrs & FILE_ATTRIBUTE_READONLY) m &= ~(mode_t)(S_IWUSR | S_IWGRP | S_IWOTH);
    else m |= S_IWUSR;
    if (::chmod(p.c_str(), m) != 0) { fail(); return FALSE; }
    ok();
    return TRUE;
}

BOOL GetFileAttributesExW(LPCWSTR path, GET_FILEEX_INFO_LEVELS, LPVOID out) {
    std::string p = unixPath(path);
    struct stat st{};
    if (::stat(p.c_str(), &st) != 0) { fail(); return FALSE; }
    auto* d = (WIN32_FILE_ATTRIBUTE_DATA*)out;
    *d = WIN32_FILE_ATTRIBUTE_DATA{};
    d->dwFileAttributes = GetFileAttributesW(path);
    d->ftCreationTime = toFileTime(st.st_ctime, 0);
    d->ftLastAccessTime = toFileTime(st.st_atime, 0);
    d->ftLastWriteTime = toFileTime(st.st_mtime, 0);
    d->nFileSizeHigh = (DWORD)((unsigned long long)st.st_size >> 32);
    d->nFileSizeLow = (DWORD)((unsigned long long)st.st_size & 0xFFFFFFFFULL);
    ok();
    return TRUE;
}

UINT GetDriveTypeW(LPCWSTR) { return DRIVE_FIXED; }   // one filesystem tree: everything is "a disk"

BOOL GetDiskFreeSpaceExW(LPCWSTR dir, ULARGE_INTEGER* freeToCaller, ULARGE_INTEGER* total, ULARGE_INTEGER* freeTotal) {
    struct statvfs vfs{};
    std::string p = unixPath(dir);
    if (p.empty()) p = "/";
    if (::statvfs(p.c_str(), &vfs) != 0) { fail(); return FALSE; }
    unsigned long long unit = vfs.f_frsize ? vfs.f_frsize : vfs.f_bsize;
    if (freeToCaller) freeToCaller->QuadPart = unit * vfs.f_bavail;
    if (total) total->QuadPart = unit * vfs.f_blocks;
    if (freeTotal) freeTotal->QuadPart = unit * vfs.f_bfree;
    ok();
    return TRUE;
}

// ----------------------------------------------------------------- walking a directory
namespace {
std::wstring widen(const std::string& s) {
    std::wstring w;
    w.reserve(s.size());
    for (unsigned char c : s) w.push_back((wchar_t)c);   // names come back as bytes; good enough for matching
    return w;
}

bool fillFrom(Walk* w, WIN32_FIND_DATAW* data) {
    for (;;) {
        errno = 0;
        dirent* e = ::readdir(w->dir);
        if (!e) { g_lastError = ERROR_NO_MORE_FILES; return false; }
        std::string name = e->d_name;
        if (name == "." || name == "..") continue;
        if (!w->pattern.empty() && w->pattern != "*" && ::fnmatch(w->pattern.c_str(), name.c_str(), 0) != 0) continue;
        *data = WIN32_FIND_DATAW{};
        std::wstring wn = widen(name);
        size_t n = wn.size() < MAX_PATH - 1 ? wn.size() : MAX_PATH - 1;
        ::memcpy(data->cFileName, wn.c_str(), n * sizeof(wchar_t));
        data->cFileName[n] = 0;
        struct stat st{};
        if (::fstatat(::dirfd(w->dir), e->d_name, &st, 0) == 0) {
            data->dwFileAttributes = S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
            if (!(st.st_mode & S_IWUSR)) data->dwFileAttributes |= FILE_ATTRIBUTE_READONLY;
            if (name.size() > 1 && name[0] == '.') data->dwFileAttributes |= FILE_ATTRIBUTE_HIDDEN;
            data->nFileSizeHigh = (DWORD)((unsigned long long)st.st_size >> 32);
            data->nFileSizeLow = (DWORD)((unsigned long long)st.st_size & 0xFFFFFFFFULL);
            data->ftLastWriteTime = toFileTime(st.st_mtime, 0);
            data->ftCreationTime = toFileTime(st.st_ctime, 0);
            data->ftLastAccessTime = toFileTime(st.st_atime, 0);
        } else data->dwFileAttributes = FILE_ATTRIBUTE_NORMAL;
        ok();
        return true;
    }
}
} // namespace

HANDLE FindFirstFileW(LPCWSTR pattern, WIN32_FIND_DATAW* data) {
    std::string p = unixPath(pattern);
    std::string dir = p, pat = "*";
    size_t slash = p.find_last_of('/');
    if (slash != std::string::npos) {
        dir = p.substr(0, slash);
        pat = p.substr(slash + 1);
        if (dir.empty()) dir = "/";
    } else { dir = "."; pat = p; }
    if (pat.empty()) pat = "*";
    DIR* d = ::opendir(dir.c_str());
    if (!d) { fail(); return INVALID_HANDLE_VALUE; }
    auto* w = new Walk{};
    w->dir = d;
    w->base = dir;
    w->pattern = pat;
    if (!fillFrom(w, data)) { ::closedir(d); delete w; g_lastError = ERROR_FILE_NOT_FOUND; return INVALID_HANDLE_VALUE; }
    return (HANDLE)w;
}

BOOL FindNextFileW(HANDLE h, WIN32_FIND_DATAW* data) {
    if (!h || h == INVALID_HANDLE_VALUE) { g_lastError = ERROR_INVALID_HANDLE; return FALSE; }
    auto* w = (Walk*)h;
    if (w->tag != Walk::kTag) { g_lastError = ERROR_INVALID_HANDLE; return FALSE; }
    return fillFrom(w, data) ? TRUE : FALSE;
}

BOOL FindClose(HANDLE h) { return CloseHandle(h); }

// ----------------------------------------------------------------- the shell's delete
//
// On Windows this is "move to the Recycle Bin, or delete for good". Linux has the freedesktop Trash spec,
// which DDM implements in src/platform/linux/trash.cpp: a copy in ~/.local/share/Trash/files with a .trashinfo
// beside it recording where it came from, so the desktop's own Restore puts it back. That is what every Linux
// file manager does, so a file DDM trashes shows up in the user's Trash exactly as it should.
namespace ddm {
namespace plat {
bool trashPath(const std::string& path);          // trash.cpp
bool deleteTree(const std::string& path);         // trash.cpp
} // namespace plat
} // namespace ddm

int SHFileOperationW(SHFILEOPSTRUCTW* op) {
    if (!op || op->wFunc != FO_DELETE || !op->pFrom) return 1;
    op->fAnyOperationsAborted = FALSE;
    bool allOk = true;
    for (LPCWSTR p = op->pFrom; *p; p += ::wcslen(p) + 1) {   // a double-null terminated list, as on Windows
        std::string path = unixPath(p);
        bool one = (op->fFlags & FOF_ALLOWUNDO) ? ddm::plat::trashPath(path) : ddm::plat::deleteTree(path);
        if (!one) allOk = false;
    }
    return allOk ? 0 : 1;
}

// ----------------------------------------------------------------- the error code
DWORD GetLastError() { return g_lastError; }
void SetLastError(DWORD err) { g_lastError = err; }
