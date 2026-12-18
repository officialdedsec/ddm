// The handful of Windows APIs the engine calls, provided for Linux and the other Unixes.
//
// Why this exists rather than a platform interface the engine calls: src/core is 19,000 lines of download
// engine that works, is tested, and must keep working on Windows exactly as it does today. Rewriting its 250
// file and time calls into platform::openFile() style wrappers would touch every one of those files and put
// the Windows build at risk for no gain. Supplying the same function names on Linux instead means src/core
// compiles on both platforms from the same source, and the Windows build does not change by a single byte.
//
// This is not a Windows emulator and does not try to be. It covers exactly what src/core and src/common use:
// file handles, directory walking, time, UTF-8 <-> UTF-16, environment and module paths. The things that have
// no Unix counterpart at all - DPAPI, Authenticode, the registry, named pipes, job objects, GDI+ - are NOT
// here. Those sit behind #ifdef _WIN32 at their own call sites with a Linux implementation beside them,
// because pretending to provide them would hide real behaviour differences.
//
// Handles: a HANDLE carries a file descriptor as fd + 1, so that a zeroed handle is invalid the way a null
// HANDLE is on Windows, and INVALID_HANDLE_VALUE stays (HANDLE)-1.
#pragma once
#ifdef _WIN32
#error "winapi.hpp is the Unix stand-in for the Windows API; on Windows include <windows.h> instead"
#endif

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

// ----------------------------------------------------------------- types
using BOOL = int;
using BOOLEAN = unsigned char;
using BYTE = unsigned char;
using WORD = unsigned short;
using DWORD = unsigned int;
using DWORD64 = unsigned long long;
using UINT = unsigned int;
using ULONG = unsigned int;
using LONG = int;
using LONGLONG = long long;
using ULONGLONG = unsigned long long;
using INT64 = long long;
using UINT64 = unsigned long long;
using HANDLE = void*;
struct HINSTANCE__ { int unused; };     // util.hpp forward-declares this, so HINSTANCE must be a pointer to it
using HINSTANCE = HINSTANCE__*;
using HMODULE = HINSTANCE__*;
using HRSRC = void*;
using HGLOBAL = void*;
using LONG_PTR = intptr_t;
using PVOID = void*;
using PDWORD = DWORD*;
using PULONG = ULONG*;
using PBYTE = BYTE*;
using PHANDLE = HANDLE*;
using PSECURITY_DESCRIPTOR = void*;
using SECURITY_DESCRIPTOR = void;
using NET_IFINDEX = ULONG;
using NET_LUID = ULONGLONG;
using DWORD_PTR = uintptr_t;
using ULONG_PTR = uintptr_t;
using UINT_PTR = uintptr_t;
using HLOCAL = void*;
using LPVOID = void*;
using LPCVOID = const void*;
using WCHAR = wchar_t;
using LPWSTR = wchar_t*;
using LPCWSTR = const wchar_t*;
using PWSTR = wchar_t*;
using PCWSTR = const wchar_t*;
using LPSTR = char*;
using LPCSTR = const char*;
using HRESULT = long;
using FILEOP_FLAGS = unsigned short;
using SECURITY_ATTRIBUTES = struct _SECURITY_ATTRIBUTES;

// Both spellings, as on Windows: li.QuadPart, li.LowPart and li.u.LowPart all compile.
union LARGE_INTEGER {
    struct { DWORD LowPart; LONG HighPart; };
    struct { DWORD LowPart; LONG HighPart; } u;
    LONGLONG QuadPart;
};
union ULARGE_INTEGER {
    struct { DWORD LowPart; DWORD HighPart; };
    struct { DWORD LowPart; DWORD HighPart; } u;
    ULONGLONG QuadPart;
};

struct FILETIME {
    DWORD dwLowDateTime;
    DWORD dwHighDateTime;
};

struct SYSTEMTIME {
    WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds;
};

struct _SECURITY_ATTRIBUTES {
    DWORD nLength;
    void* lpSecurityDescriptor;
    BOOL bInheritHandle;
};

// ov.Offset must spell the same as on Windows: the engine writes each part of a download at its own offset
// through this, and on Linux that becomes a pread/pwrite so parallel connections never disturb each other.
struct OVERLAPPED {
    uintptr_t Internal, InternalHigh;
    union {
        struct { DWORD Offset, OffsetHigh; };
        struct { DWORD Offset, OffsetHigh; } u;
        void* Pointer;
    };
    HANDLE hEvent;
};

#define MAX_PATH 260

struct WIN32_FIND_DATAW {
    DWORD dwFileAttributes;
    FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime;
    DWORD nFileSizeHigh, nFileSizeLow;
    DWORD dwReserved0, dwReserved1;
    WCHAR cFileName[MAX_PATH];
    WCHAR cAlternateFileName[14];
};

struct WIN32_FILE_ATTRIBUTE_DATA {
    DWORD dwFileAttributes;
    FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime;
    DWORD nFileSizeHigh, nFileSizeLow;
};

enum GET_FILEEX_INFO_LEVELS { GetFileExInfoStandard = 0 };

struct SHFILEOPSTRUCTW {
    void* hwnd;
    UINT wFunc;
    LPCWSTR pFrom, pTo;
    FILEOP_FLAGS fFlags;
    BOOL fAnyOperationsAborted;
    void* hNameMappings;
    LPCWSTR lpszProgressTitle;
};

// ----------------------------------------------------------------- constants
#define TRUE 1
#define FALSE 0
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)
#define INVALID_FILE_SIZE ((DWORD)-1)
#define INVALID_SET_FILE_POINTER ((DWORD)-1)

#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define FILE_SHARE_READ 0x1
#define FILE_SHARE_WRITE 0x2
#define FILE_SHARE_DELETE 0x4
#define CREATE_NEW 1
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define OPEN_ALWAYS 4
#define TRUNCATE_EXISTING 5

#define FILE_ATTRIBUTE_READONLY 0x1
#define FILE_ATTRIBUTE_HIDDEN 0x2
#define FILE_ATTRIBUTE_SYSTEM 0x4
#define FILE_ATTRIBUTE_DIRECTORY 0x10
#define FILE_ATTRIBUTE_ARCHIVE 0x20
#define FILE_ATTRIBUTE_NORMAL 0x80
#define FILE_ATTRIBUTE_TEMPORARY 0x100
#define FILE_FLAG_SEQUENTIAL_SCAN 0x08000000
#define FILE_FLAG_RANDOM_ACCESS 0x10000000
#define FILE_FLAG_WRITE_THROUGH 0x80000000
#define FILE_FLAG_BACKUP_SEMANTICS 0x02000000
#define FILE_APPEND_DATA 0x0004
#define FILE_ATTRIBUTE_REPARSE_POINT 0x400
#define FILE_ATTRIBUTE_NOT_CONTENT_INDEXED 0x2000
#define FILE_ATTRIBUTE_OFFLINE 0x1000

#define FILE_BEGIN 0
#define FILE_CURRENT 1
#define FILE_END 2

#define MOVEFILE_REPLACE_EXISTING 0x1
#define MOVEFILE_COPY_ALLOWED 0x2
#define MOVEFILE_WRITE_THROUGH 0x8

#define ERROR_SUCCESS 0
#define ERROR_FILE_NOT_FOUND 2
#define ERROR_PATH_NOT_FOUND 3
#define ERROR_ACCESS_DENIED 5
#define ERROR_INVALID_HANDLE 6
#define ERROR_NOT_ENOUGH_MEMORY 8
#define ERROR_NO_MORE_FILES 18
#define ERROR_SHARING_VIOLATION 32
#define ERROR_HANDLE_EOF 38
#define ERROR_FILE_EXISTS 80
#define ERROR_ALREADY_EXISTS 183
#define ERROR_MORE_DATA 234
#define ERROR_INSUFFICIENT_BUFFER 122
#define ERROR_OPERATION_ABORTED 995
#define ERROR_IO_PENDING 997
#define ERROR_DISK_FULL 112
#define ERROR_HANDLE_DISK_FULL 39
#define ERROR_BUFFER_OVERFLOW 111
#define ERROR_BROKEN_PIPE 109
#define ERROR_PIPE_CONNECTED 535
#define ERROR_PIPE_BUSY 231
#define ERROR_NO_DATA 232
#define ERROR_INVALID_PARAMETER 87
#define ERROR_NOT_SUPPORTED 50
#define ERROR_CANCELLED 1223
#define NO_ERROR 0
#define S_FALSE_OK 1

#define WAIT_OBJECT_0 0
#define WAIT_TIMEOUT 258
#define WAIT_FAILED ((DWORD)0xFFFFFFFF)
#define INFINITE 0xFFFFFFFFu

#define CP_UTF8 65001
#define CP_ACP 0

#define S_OK ((HRESULT)0)
#define S_FALSE ((HRESULT)1)
#define E_FAIL ((HRESULT)0x80004005L)
#define SUCCEEDED(hr) (((HRESULT)(hr)) >= 0)
#define FAILED(hr) (((HRESULT)(hr)) < 0)

// SHFileOperation, enough of it for "delete this, to the trash or for good"
#define FO_DELETE 3
#define FOF_SILENT 0x0004
#define FOF_NOCONFIRMATION 0x0010
#define FOF_ALLOWUNDO 0x0040
#define FOF_NOERRORUI 0x0400

#define COINIT_APARTMENTTHREADED 0x2
#define COINIT_MULTITHREADED 0x0
#define COINIT_DISABLE_OLE1DDE 0x4

#define DRIVE_UNKNOWN 0
#define DRIVE_FIXED 3
#define DRIVE_REMOTE 4
#define DRIVE_CDROM 5
#define DRIVE_REMOVABLE 2

// ----------------------------------------------------------------- files
HANDLE CreateFileW(LPCWSTR path, DWORD access, DWORD share, SECURITY_ATTRIBUTES* sa, DWORD disposition,
                   DWORD flags, HANDLE templateFile);
BOOL CloseHandle(HANDLE h);
BOOL ReadFile(HANDLE h, LPVOID buf, DWORD toRead, DWORD* read, OVERLAPPED* ov);
BOOL WriteFile(HANDLE h, LPCVOID buf, DWORD toWrite, DWORD* written, OVERLAPPED* ov);
BOOL SetFilePointerEx(HANDLE h, LARGE_INTEGER move, LARGE_INTEGER* newPos, DWORD from);
DWORD SetFilePointer(HANDLE h, LONG low, LONG* high, DWORD from);
BOOL SetEndOfFile(HANDLE h);
BOOL GetFileSizeEx(HANDLE h, LARGE_INTEGER* size);
BOOL FlushFileBuffers(HANDLE h);
BOOL GetFileTime(HANDLE h, FILETIME* created, FILETIME* accessed, FILETIME* written);
BOOL SetFileTime(HANDLE h, const FILETIME* created, const FILETIME* accessed, const FILETIME* written);
BOOL SetHandleInformation(HANDLE h, DWORD mask, DWORD flags);
#define HANDLE_FLAG_INHERIT 0x1
BOOL DuplicateHandle(HANDLE srcProc, HANDLE src, HANDLE dstProc, HANDLE* dst, DWORD access, BOOL inherit, DWORD options);
#define DUPLICATE_SAME_ACCESS 0x2

// Sparse files: Windows has to be asked; on Linux a file with a hole in it is sparse already, so the call
// succeeds and does nothing. DDM uses it to avoid writing gigabytes of zeroes before a download starts.
#define FSCTL_SET_SPARSE 0x000900C4
#define FSCTL_SET_ZERO_DATA 0x000980C8
BOOL DeviceIoControl(HANDLE h, DWORD code, LPVOID in, DWORD inSize, LPVOID out, DWORD outSize,
                     DWORD* returned, OVERLAPPED* ov);

// MSVC's name for strtoll. It returns int64_t rather than long long on purpose: on 64-bit Linux int64_t is
// long, so a long long here would not deduce against an int64_t in std::min, while on Windows the two are
// the same type and nothing changes. That keeps the fix here instead of in src/core.
#include <cstdlib>
inline int64_t _atoi64(const char* s) { return s ? (int64_t)::strtoll(s, nullptr, 10) : 0; }
inline int _stricmp(const char* a, const char* b);


BOOL DeleteFileW(LPCWSTR path);
BOOL MoveFileExW(LPCWSTR from, LPCWSTR to, DWORD flags);
BOOL CopyFileW(LPCWSTR from, LPCWSTR to, BOOL failIfExists);
BOOL CreateDirectoryW(LPCWSTR path, SECURITY_ATTRIBUTES* sa);
BOOL RemoveDirectoryW(LPCWSTR path);
DWORD GetFileAttributesW(LPCWSTR path);
BOOL SetFileAttributesW(LPCWSTR path, DWORD attrs);
BOOL GetFileAttributesExW(LPCWSTR path, GET_FILEEX_INFO_LEVELS level, LPVOID out);
UINT GetDriveTypeW(LPCWSTR root);
BOOL GetDiskFreeSpaceExW(LPCWSTR dir, ULARGE_INTEGER* freeToCaller, ULARGE_INTEGER* total, ULARGE_INTEGER* free);

HANDLE FindFirstFileW(LPCWSTR pattern, WIN32_FIND_DATAW* data);
BOOL FindNextFileW(HANDLE h, WIN32_FIND_DATAW* data);
BOOL FindClose(HANDLE h);

int SHFileOperationW(SHFILEOPSTRUCTW* op);

// ----------------------------------------------------------------- time
void Sleep(DWORD ms);
DWORD GetTickCount();
ULONGLONG GetTickCount64();
void GetLocalTime(SYSTEMTIME* st);
void GetSystemTime(SYSTEMTIME* st);
void GetSystemTimeAsFileTime(FILETIME* ft);
BOOL QueryPerformanceCounter(LARGE_INTEGER* count);
BOOL QueryPerformanceFrequency(LARGE_INTEGER* freq);
BOOL FileTimeToSystemTime(const FILETIME* ft, SYSTEMTIME* st);
BOOL SystemTimeToFileTime(const SYSTEMTIME* st, FILETIME* ft);
BOOL FileTimeToLocalFileTime(const FILETIME* ft, FILETIME* local);
BOOL LocalFileTimeToFileTime(const FILETIME* local, FILETIME* ft);

// MSVC's localtime_s takes the output first and returns an error number; POSIX localtime_r is the other way.
#include <ctime>
inline int localtime_s(struct tm* out, const time_t* t) { return localtime_r(t, out) ? 0 : 1; }
inline int gmtime_s(struct tm* out, const time_t* t) { return gmtime_r(t, out) ? 0 : 1; }

// ----------------------------------------------------------------- strings
int MultiByteToWideChar(UINT page, DWORD flags, LPCSTR in, int inLen, LPWSTR out, int outLen);
int WideCharToMultiByte(UINT page, DWORD flags, LPCWSTR in, int inLen, LPSTR out, int outLen,
                        LPCSTR defaultChar, BOOL* usedDefault);

// ----------------------------------------------------------------- process, environment, modules
DWORD GetLastError();
void SetLastError(DWORD err);
DWORD GetCurrentProcessId();
// Windows uses the session id to keep one user's pipe apart from another's; on Linux the socket already
// lives in that user's own runtime directory, so there is one session and it is always the same.
BOOL ProcessIdToSessionId(DWORD pid, DWORD* session);
DWORD GetCurrentThreadId();
HANDLE GetCurrentProcess();
DWORD GetModuleFileNameW(HMODULE module, LPWSTR out, DWORD size);
HMODULE GetModuleHandleW(LPCWSTR name);
DWORD GetEnvironmentVariableW(LPCWSTR name, LPWSTR out, DWORD size);
DWORD GetEnvironmentVariableA(LPCSTR name, LPSTR out, DWORD size);
BOOL SetEnvironmentVariableW(LPCWSTR name, LPCWSTR value);
DWORD ExpandEnvironmentStringsW(LPCWSTR in, LPWSTR out, DWORD size);
DWORD GetTempPathW(DWORD size, LPWSTR out);
DWORD GetSystemDirectoryW(LPWSTR out, UINT size);
DWORD GetWindowsDirectoryW(LPWSTR out, UINT size);
BOOL GetUserNameW(LPWSTR out, DWORD* size);

// Loading a DLL to see whether an API exists is a Windows habit; here nothing is ever found, which is the
// honest answer and makes every "is this newer Windows feature available" check take its fallback path.
// Resources: on Windows DDM's help text, flags, translations and the country table live inside DDM.exe as
// RCDATA. On Linux the very same files are packed by tools/make_linux_resources.py and linked into the
// binary, and these calls read them out, so src/core looks resources up by the identical names.
#define IS_INTRESOURCE(x) (((ULONG_PTR)(x) >> 16) == 0)
#define MAKEINTRESOURCEW(i) ((LPCWSTR)(ULONG_PTR)(WORD)(i))
#define RT_RCDATA ((LPCWSTR)(ULONG_PTR)10)
#define RT_STRING ((LPCWSTR)(ULONG_PTR)6)
HRSRC FindResourceW(HMODULE module, LPCWSTR name, LPCWSTR type);
HGLOBAL LoadResource(HMODULE module, HRSRC res);
LPVOID LockResource(HGLOBAL res);
DWORD SizeofResource(HMODULE module, HRSRC res);
using ENUMRESNAMEPROCW = BOOL (*)(HMODULE, LPCWSTR, LPWSTR, LONG_PTR);
BOOL EnumResourceNamesW(HMODULE module, LPCWSTR type, ENUMRESNAMEPROCW fn, LONG_PTR param);

// The desktop's language, from the environment the way every Linux program reads it.
// Case-insensitive compares, by their MSVC names.
#include <cwchar>
#include <strings.h>
inline int _wcsicmp(const wchar_t* a, const wchar_t* b) {
    for (; *a && *b; a++, b++) {
        wchar_t x = (*a >= L'A' && *a <= L'Z') ? (wchar_t)(*a + 32) : *a;
        wchar_t y = (*b >= L'A' && *b <= L'Z') ? (wchar_t)(*b + 32) : *b;
        if (x != y) return x < y ? -1 : 1;
    }
    return *a ? 1 : (*b ? -1 : 0);
}
inline int _wcsnicmp(const wchar_t* a, const wchar_t* b, size_t n) {
    for (size_t i = 0; i < n && (*a || *b); i++, a++, b++) {
        wchar_t x = (*a >= L'A' && *a <= L'Z') ? (wchar_t)(*a + 32) : *a;
        wchar_t y = (*b >= L'A' && *b <= L'Z') ? (wchar_t)(*b + 32) : *b;
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

#define LOCALE_NAME_MAX_LENGTH 85
#define CALLBACK
#define WINAPI
#define APIENTRY
using LCID = DWORD;
#define SORT_DEFAULT 0x0
#define MAKELCID(lang, sort) ((LCID)((((DWORD)(WORD)(sort)) << 16) | ((DWORD)(WORD)(lang))))
WORD GetUserDefaultUILanguage();
int GetUserDefaultLocaleName(LPWSTR out, int size);

HMODULE LoadLibraryW(LPCWSTR name);
HMODULE LoadLibraryA(LPCSTR name);
BOOL FreeLibrary(HMODULE m);
void* GetProcAddress(HMODULE m, LPCSTR name);

// Where the well-known folders are. On Linux these answer with the XDG directories, so Downloads is
// $XDG_DOWNLOAD_DIR (or ~/Downloads), settings go under $XDG_CONFIG_HOME/ddm and caches under
// $XDG_CACHE_HOME/ddm - the places a Linux user expects, not an imitation of C:\Users\...\AppData.
#define CSIDL_PERSONAL 0x0005
#define CSIDL_APPDATA 0x001a
#define CSIDL_LOCAL_APPDATA 0x001c
#define CSIDL_PROFILE 0x0028
#define CSIDL_DESKTOPDIRECTORY 0x0010
#define CSIDL_PROGRAM_FILES 0x0026
#define CSIDL_STARTUP 0x0007
#define SHGFP_TYPE_CURRENT 0
#define CSIDL_FLAG_CREATE 0x8000

// The known-folder form of the same question. Only the ones src/core asks for are defined; each maps to the
// XDG directory a Linux user would expect to find that content in.
struct GUID { DWORD Data1; WORD Data2, Data3; BYTE Data4[8]; };
using KNOWNFOLDERID = GUID;
using REFKNOWNFOLDERID = const GUID&;
extern const GUID FOLDERID_Downloads;
extern const GUID FOLDERID_Documents;
extern const GUID FOLDERID_Desktop;
extern const GUID FOLDERID_Videos;
extern const GUID FOLDERID_Music;
extern const GUID FOLDERID_Pictures;
extern const GUID FOLDERID_RoamingAppData;
extern const GUID FOLDERID_LocalAppData;
extern const GUID FOLDERID_Profile;
HRESULT SHGetKnownFolderPath(REFKNOWNFOLDERID id, DWORD flags, HANDLE token, PWSTR* out);
HRESULT SHGetFolderPathW(void* hwnd, int csidl, HANDLE token, DWORD flags, LPWSTR out);

// COM init is a no-op here: nothing in src/core needs apartment threading once the shell calls are gone.
// Internet Explorer's zone manager, which is how Windows decides a download came from the internet. Linux
// has no such thing; src/core/motw.cpp marks files with the user.xdg.origin.url extended attribute instead,
// which is what Firefox and Chrome write. These declarations exist only so that code compiles, and they
// always report "no zone manager", which sends motw.cpp down its xattr path.
struct IInternetSecurityManager {
    virtual HRESULT QueryInterface(const GUID&, void**) = 0;
    virtual ULONG AddRef() = 0;
    virtual ULONG Release() = 0;
    virtual HRESULT SetSecuritySite(void*) = 0;
    virtual HRESULT GetSecuritySite(void**) = 0;
    virtual HRESULT MapUrlToZone(LPCWSTR url, DWORD* zone, DWORD flags) = 0;
    virtual HRESULT GetSecurityId(LPCWSTR, BYTE*, DWORD*, DWORD_PTR) = 0;
    virtual HRESULT ProcessUrlAction(LPCWSTR, DWORD, BYTE*, DWORD, BYTE*, DWORD, DWORD, DWORD) = 0;
    virtual HRESULT QueryCustomPolicy(LPCWSTR, const GUID&, BYTE**, DWORD*, BYTE*, DWORD, DWORD) = 0;
    virtual HRESULT SetZoneMapping(DWORD, LPCWSTR, DWORD) = 0;
    virtual HRESULT GetZoneMappings(DWORD, void**, DWORD) = 0;
};
HRESULT CoInternetCreateSecurityManager(void* callback, IInternetSecurityManager** out, DWORD reserved);
#define URLZONE_LOCAL_MACHINE 0
#define URLZONE_INTRANET 1
#define URLZONE_TRUSTED 2
#define URLZONE_INTERNET 3
#define URLZONE_UNTRUSTED 4

HRESULT CoInitializeEx(LPVOID reserved, DWORD model);
void CoUninitialize();
void CoTaskMemFree(LPVOID p);

// ----------------------------------------------------------------- running another program
//
// DDM starts ffmpeg to join a video's picture and sound, and the browser helper. On Windows a job object
// makes sure a child dies with its parent; on Linux the child gets its own process group, and killing the
// group does the same job.
#define CREATE_NO_WINDOW 0x08000000
#define CREATE_SUSPENDED 0x00000004
#define CREATE_UNICODE_ENVIRONMENT 0x00000400
#define CREATE_NEW_PROCESS_GROUP 0x00000200
#define DETACHED_PROCESS 0x00000008
#define STARTF_USESTDHANDLES 0x00000100
#define STARTF_USESHOWWINDOW 0x00000001
#define SW_HIDE 0
#define STILL_ACTIVE 259
#define PROCESS_QUERY_LIMITED_INFORMATION 0x1000
#define PROCESS_TERMINATE 0x0001
#define SYNCHRONIZE 0x00100000

struct STARTUPINFOW {
    DWORD cb;
    LPWSTR lpReserved, lpDesktop, lpTitle;
    DWORD dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
    WORD wShowWindow, cbReserved2;
    BYTE* lpReserved2;
    HANDLE hStdInput, hStdOutput, hStdError;
};

struct PROCESS_INFORMATION {
    HANDLE hProcess, hThread;
    DWORD dwProcessId, dwThreadId;
};

BOOL CreatePipe(HANDLE* readEnd, HANDLE* writeEnd, SECURITY_ATTRIBUTES* sa, DWORD size);
BOOL CreateProcessW(LPCWSTR app, LPWSTR cmdLine, SECURITY_ATTRIBUTES* procAttrs, SECURITY_ATTRIBUTES* threadAttrs,
                    BOOL inherit, DWORD flags, LPVOID env, LPCWSTR cwd, STARTUPINFOW* si, PROCESS_INFORMATION* pi);
BOOL GetExitCodeProcess(HANDLE proc, DWORD* code);
BOOL TerminateProcess(HANDLE proc, UINT code);
HANDLE OpenProcess(DWORD access, BOOL inherit, DWORD pid);
BOOL QueryFullProcessImageNameW(HANDLE proc, DWORD flags, LPWSTR out, DWORD* size);
DWORD ResumeThread(HANDLE thread);

// A job object becomes a process group here.
#define JobObjectExtendedLimitInformation 9
#define JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE 0x2000
struct JOBOBJECT_BASIC_LIMIT_INFORMATION { LARGE_INTEGER PerProcessUserTimeLimit, PerJobUserTimeLimit;
    DWORD LimitFlags; size_t MinimumWorkingSetSize, MaximumWorkingSetSize; DWORD ActiveProcessLimit;
    ULONG_PTR Affinity; DWORD PriorityClass, SchedulingClass; };
struct IO_COUNTERS { ULONGLONG ReadOperationCount, WriteOperationCount, OtherOperationCount,
    ReadTransferCount, WriteTransferCount, OtherTransferCount; };
struct JOBOBJECT_EXTENDED_LIMIT_INFORMATION { JOBOBJECT_BASIC_LIMIT_INFORMATION BasicLimitInformation;
    IO_COUNTERS IoInfo; size_t ProcessMemoryLimit, JobMemoryLimit, PeakProcessMemoryUsed, PeakJobMemoryUsed; };
HANDLE CreateJobObjectW(SECURITY_ATTRIBUTES* sa, LPCWSTR name);
BOOL SetInformationJobObject(HANDLE job, int cls, LPVOID info, DWORD size);
BOOL AssignProcessToJobObject(HANDLE job, HANDLE proc);
BOOL TerminateJobObject(HANDLE job, UINT code);

// ----------------------------------------------------------------- talking to the browser helper
//
// On Windows this is a named pipe. On Linux it is a Unix-domain socket under $XDG_RUNTIME_DIR, which is the
// right home for a per-user socket and is already mode 0700, so only the user who started DDM can reach it.
#define PIPE_ACCESS_DUPLEX 0x3
#define PIPE_ACCESS_INBOUND 0x1
#define PIPE_TYPE_MESSAGE 0x4
#define PIPE_TYPE_BYTE 0x0
#define PIPE_READMODE_MESSAGE 0x2
#define PIPE_READMODE_BYTE 0x0
#define PIPE_WAIT 0x0
#define PIPE_UNLIMITED_INSTANCES 255
#define NMPWAIT_USE_DEFAULT_WAIT 0
HANDLE CreateNamedPipeW(LPCWSTR name, DWORD openMode, DWORD pipeMode, DWORD instances, DWORD outBuf,
                        DWORD inBuf, DWORD timeout, SECURITY_ATTRIBUTES* sa);
BOOL ConnectNamedPipe(HANDLE pipe, OVERLAPPED* ov);
BOOL DisconnectNamedPipe(HANDLE pipe);
BOOL WaitNamedPipeW(LPCWSTR name, DWORD timeout);
BOOL SetNamedPipeHandleState(HANDLE pipe, DWORD* mode, DWORD* maxCollect, DWORD* timeout);
BOOL GetNamedPipeServerProcessId(HANDLE pipe, DWORD* pid);
BOOL GetNamedPipeClientProcessId(HANDLE pipe, DWORD* pid);

// Who is running this. On Linux the question "am I an administrator" is "am I root".
#define TokenUser 1
#define TokenElevation 20
#define TOKEN_QUERY 0x0008
struct SID_AND_ATTRIBUTES { void* Sid; DWORD Attributes; };
struct TOKEN_USER { SID_AND_ATTRIBUTES User; };
struct TOKEN_ELEVATION { DWORD TokenIsElevated; };
BOOL OpenProcessToken(HANDLE proc, DWORD access, HANDLE* token);
BOOL GetTokenInformation(HANDLE token, int cls, LPVOID info, DWORD size, DWORD* returned);
BOOL ConvertSidToStringSidW(void* sid, LPWSTR* out);
BOOL IsUserAnAdmin();
void* LocalFree(HLOCAL p);
void* GlobalFree(HGLOBAL p);

// Windows builds a pipe's permissions out of an SDDL string; on Linux the socket's own mode and the
// directory it sits in do that job, so this parses nothing and the call simply succeeds.
BOOL ConvertStringSecurityDescriptorToSecurityDescriptorW(LPCWSTR sddl, DWORD revision,
                                                          PSECURITY_DESCRIPTOR* out, PULONG size);
#define SDDL_REVISION_1 1
#define PIPE_REJECT_REMOTE_CLIENTS 0x8

// Which Windows this is. On Linux the answer is "not Windows", so every "is this new enough" test fails and
// its fallback path runs - which is the behaviour we want, not a pretend version number.
struct OSVERSIONINFOW { DWORD dwOSVersionInfoSize, dwMajorVersion, dwMinorVersion, dwBuildNumber,
    dwPlatformId; WCHAR szCSDVersion[128]; };
struct OSVERSIONINFOEXW { DWORD dwOSVersionInfoSize, dwMajorVersion, dwMinorVersion, dwBuildNumber,
    dwPlatformId; WCHAR szCSDVersion[128]; WORD wServicePackMajor, wServicePackMinor, wSuiteMask;
    BYTE wProductType, wReserved; };
BOOL GetVersionExW(OSVERSIONINFOW* info);
BOOL IsWow64Process(HANDLE proc, BOOL* wow64);
void GetNativeSystemInfo(void* info);

// The adapter table, the other way the engine asks about networks.
#define IF_TYPE_SOFTWARE_LOOPBACK 24
#define IF_TYPE_ETHERNET_CSMACD 6
struct MIB_IF_ROW2 {
    NET_LUID InterfaceLuid;
    NET_IFINDEX InterfaceIndex;
    GUID InterfaceGuid;
    WCHAR Alias[257], Description[257];
    ULONG PhysicalAddressLength;
    BYTE PhysicalAddress[32], PermanentPhysicalAddress[32];
    ULONG Mtu, Type;
    int TunnelType, MediaType, PhysicalMediumType, AccessType, DirectionType;
    struct {                        // a bitfield on Windows too, not a single BOOLEAN
        BOOLEAN HardwareInterface : 1;
        BOOLEAN FilterInterface : 1;
        BOOLEAN ConnectorPresent : 1;
        BOOLEAN NotAuthenticated : 1;
        BOOLEAN NotMediaConnected : 1;
        BOOLEAN Paused : 1;
        BOOLEAN LowPower : 1;
        BOOLEAN EndPointInterface : 1;
    } InterfaceAndOperStatusFlags;
    int OperStatus, AdminStatus, MediaConnectState;
    GUID NetworkGuid;
    int ConnectionType;
    ULONGLONG TransmitLinkSpeed, ReceiveLinkSpeed;
    ULONGLONG InOctets, InUcastPkts, InNUcastPkts, InDiscards, InErrors, InUnknownProtos,
        InUcastOctets, InMulticastOctets, InBroadcastOctets, OutOctets, OutUcastPkts, OutNUcastPkts,
        OutDiscards, OutErrors, OutUcastOctets, OutMulticastOctets, OutBroadcastOctets, OutQLen;
};
struct MIB_IF_TABLE2 { ULONG NumEntries; MIB_IF_ROW2 Table[1]; };
using PMIB_IF_TABLE2 = MIB_IF_TABLE2*;
ULONG GetIfTable2(PMIB_IF_TABLE2* table);
void FreeMibTable(PVOID table);

// A sound. On Linux this hands off to whatever the desktop already has - canberra, paplay or aplay.
#define SND_ASYNC 0x0001
#define SND_FILENAME 0x00020000
#define SND_ALIAS 0x00010000
#define SND_NODEFAULT 0x0002
#define SND_SYNC 0x0000
#define SND_LOOP 0x0008
#define SND_PURGE 0x0040
#define SND_MEMORY 0x0004
BOOL PlaySoundW(LPCWSTR sound, HMODULE module, DWORD flags);
#define DRIVE_RAMDISK 6

// Environment as one block, the way CreateProcess wants it.
LPWSTR GetEnvironmentStringsW();
BOOL FreeEnvironmentStringsW(LPWSTR block);

// ----------------------------------------------------------------- the machine's network and power
#define AF_UNSPEC_WIN 0
#define GAA_FLAG_INCLUDE_GATEWAYS 0x0080
#define GAA_FLAG_SKIP_ANYCAST 0x0002
#define GAA_FLAG_SKIP_MULTICAST 0x0004
#define GAA_FLAG_SKIP_DNS_SERVER 0x0008
#define IfOperStatusUp 1
#define MIB_IF_TYPE_LOOPBACK 24

struct SOCKET_ADDRESS { struct sockaddr* lpSockaddr; int iSockaddrLength; };
struct IP_ADAPTER_UNICAST_ADDRESS {
    union { ULONGLONG Alignment; struct { ULONG Length; DWORD Flags; }; };
    IP_ADAPTER_UNICAST_ADDRESS* Next;
    SOCKET_ADDRESS Address;
    int PrefixOrigin, SuffixOrigin, DadState;
    ULONG ValidLifetime, PreferredLifetime, LeaseLifetime;
    BYTE OnLinkPrefixLength;
};
struct IP_ADAPTER_ADDRESSES {
    union { ULONGLONG Alignment; struct { ULONG Length; DWORD IfIndex; }; };
    IP_ADAPTER_ADDRESSES* Next;
    char* AdapterName;
    IP_ADAPTER_UNICAST_ADDRESS* FirstUnicastAddress;
    void *FirstAnycastAddress, *FirstMulticastAddress, *FirstDnsServerAddress;
    wchar_t *DnsSuffix, *Description, *FriendlyName;
    BYTE PhysicalAddress[8];
    ULONG PhysicalAddressLength, Flags, Mtu, IfType;
    int OperStatus;
};
ULONG GetAdaptersAddresses(ULONG family, ULONG flags, LPVOID reserved, IP_ADAPTER_ADDRESSES* buf, ULONG* size);

struct SYSTEM_POWER_STATUS { BYTE ACLineStatus, BatteryFlag, BatteryLifePercent, SystemStatusFlag;
    DWORD BatteryLifeTime, BatteryFullLifeTime; };
BOOL GetSystemPowerStatus(SYSTEM_POWER_STATUS* st);

// Watching for the network coming and going. Nothing calls back here yet; DDM's retry logic covers it.
ULONG NotifyAddrChange(HANDLE* handle, OVERLAPPED* ov);
BOOL CancelIPChangeNotify(OVERLAPPED* ov);

// Base64, which src/core reaches for through the crypt API.
#define CRYPT_STRING_BASE64 0x1
#define CRYPT_STRING_BASE64HEADER 0x0
#define CRYPT_STRING_NOCRLF 0x40000000
BOOL CryptBinaryToStringA(const BYTE* in, DWORD inLen, DWORD flags, LPSTR out, DWORD* outLen);
BOOL CryptStringToBinaryA(LPCSTR in, DWORD inLen, DWORD flags, BYTE* out, DWORD* outLen, DWORD* skip, DWORD* used);

// ----------------------------------------------------------------- CNG (BCrypt), on Mbed TLS
//
// src/core/crypto.cpp verifies DDM's own signatures and decrypts MEGA's files through these. They are
// implemented in src/platform/linux/wincrypt.cpp rather than crypto.cpp being forked, so there is only ever
// one copy of the signature-checking logic.
using NTSTATUS = long;
using PUCHAR = unsigned char*;
using VOID = void;
#define STATUS_SUCCESS ((NTSTATUS)0x00000000L)
#define STATUS_NOT_SUPPORTED ((NTSTATUS)0xC00000BBL)
#define STATUS_INVALID_HANDLE ((NTSTATUS)0xC0000008L)
#define STATUS_INVALID_PARAMETER ((NTSTATUS)0xC000000DL)
#define STATUS_BUFFER_TOO_SMALL ((NTSTATUS)0xC0000023L)
#define STATUS_INVALID_SIGNATURE ((NTSTATUS)0xC000A000L)
#define STATUS_INTERNAL_ERROR ((NTSTATUS)0xC00000E5L)
#define BCRYPT_SUCCESS(s) (((NTSTATUS)(s)) >= 0)

using BCRYPT_HANDLE = void*;
using BCRYPT_ALG_HANDLE = void*;
using BCRYPT_HASH_HANDLE = void*;
using BCRYPT_KEY_HANDLE = void*;

#define BCRYPT_SHA256_ALGORITHM L"SHA256"
#define BCRYPT_SHA1_ALGORITHM L"SHA1"
#define BCRYPT_SHA384_ALGORITHM L"SHA384"
#define BCRYPT_SHA512_ALGORITHM L"SHA512"
#define BCRYPT_MD5_ALGORITHM L"MD5"
#define BCRYPT_RSA_ALGORITHM L"RSA"
#define BCRYPT_AES_ALGORITHM L"AES"
#define BCRYPT_HASH_LENGTH L"HashDigestLength"
#define BCRYPT_CHAINING_MODE L"ChainingMode"
#define BCRYPT_CHAIN_MODE_CBC L"ChainingModeCBC"
#define BCRYPT_RSAPUBLIC_BLOB L"RSAPUBLICBLOB"
#define BCRYPT_ALG_HANDLE_HMAC_FLAG 0x00000008
#define BCRYPT_BLOCK_PADDING 0x00000001
#define BCRYPT_PAD_PKCS1 0x00000002
#define BCRYPT_USE_SYSTEM_PREFERRED_RNG 0x00000002
#define BCRYPT_RSAPUBLIC_MAGIC 0x31415352   // 'RSA1'

struct BCRYPT_RSAKEY_BLOB { ULONG Magic, BitLength, cbPublicExp, cbModulus, cbPrime1, cbPrime2; };
struct BCRYPT_PKCS1_PADDING_INFO { LPCWSTR pszAlgId; };

NTSTATUS BCryptOpenAlgorithmProvider(BCRYPT_ALG_HANDLE* alg, LPCWSTR id, LPCWSTR impl, ULONG flags);
NTSTATUS BCryptCloseAlgorithmProvider(BCRYPT_ALG_HANDLE alg, ULONG flags);
NTSTATUS BCryptGetProperty(BCRYPT_HANDLE h, LPCWSTR prop, PUCHAR out, ULONG outSize, ULONG* written, ULONG flags);
NTSTATUS BCryptSetProperty(BCRYPT_HANDLE h, LPCWSTR prop, PUCHAR value, ULONG size, ULONG flags);
NTSTATUS BCryptCreateHash(BCRYPT_ALG_HANDLE alg, BCRYPT_HASH_HANDLE* out, PUCHAR table, ULONG tableSize,
                          PUCHAR secret, ULONG secretLen, ULONG flags);
NTSTATUS BCryptHashData(BCRYPT_HASH_HANDLE h, PUCHAR data, ULONG len, ULONG flags);
NTSTATUS BCryptFinishHash(BCRYPT_HASH_HANDLE h, PUCHAR out, ULONG outLen, ULONG flags);
NTSTATUS BCryptDestroyHash(BCRYPT_HASH_HANDLE h);
NTSTATUS BCryptGenerateSymmetricKey(BCRYPT_ALG_HANDLE alg, BCRYPT_KEY_HANDLE* out, PUCHAR obj, ULONG objSize,
                                    PUCHAR secret, ULONG secretLen, ULONG flags);
NTSTATUS BCryptEncrypt(BCRYPT_KEY_HANDLE key, PUCHAR in, ULONG inLen, VOID* padInfo, PUCHAR iv, ULONG ivLen,
                       PUCHAR out, ULONG outSize, ULONG* written, ULONG flags);
NTSTATUS BCryptDecrypt(BCRYPT_KEY_HANDLE key, PUCHAR in, ULONG inLen, VOID* padInfo, PUCHAR iv, ULONG ivLen,
                       PUCHAR out, ULONG outSize, ULONG* written, ULONG flags);
NTSTATUS BCryptDestroyKey(BCRYPT_KEY_HANDLE key);
NTSTATUS BCryptImportKeyPair(BCRYPT_ALG_HANDLE alg, BCRYPT_KEY_HANDLE import, LPCWSTR type,
                             BCRYPT_KEY_HANDLE* out, PUCHAR blob, ULONG blobLen, ULONG flags);
NTSTATUS BCryptVerifySignature(BCRYPT_KEY_HANDLE key, VOID* padInfo, PUCHAR hash, ULONG hashLen,
                               PUCHAR sig, ULONG sigLen, ULONG flags);
NTSTATUS BCryptGenRandom(BCRYPT_ALG_HANDLE alg, PUCHAR out, ULONG len, ULONG flags);

// ----------------------------------------------------------------- events and waiting
HANDLE CreateEventW(SECURITY_ATTRIBUTES* sa, BOOL manualReset, BOOL initial, LPCWSTR name);
BOOL SetEvent(HANDLE h);
BOOL ResetEvent(HANDLE h);
DWORD WaitForSingleObject(HANDLE h, DWORD ms);

// ----------------------------------------------------------------- helpers for our own code
namespace ddm {
namespace plat {

// The UTF-8 path behind a wide path, with Windows separators turned into Unix ones and a drive letter or
// \\?\ prefix (which some paths still carry from settings written on Windows) stripped.
std::string unixPath(LPCWSTR path);
std::string unixPath(const std::wstring& path);

int fdOf(HANDLE h);                    // -1 when the handle isn't a file descriptor
HANDLE handleOf(int fd);

} // namespace plat
} // namespace ddm
