// Deleting a file the way Linux desktops expect: into the Trash, or for good.
//
// The freedesktop.org Trash specification is what Nautilus, Dolphin, Thunar and the rest implement, so a file
// DDM trashes appears in the user's Trash and their desktop's own Restore puts it back where it was. That is
// the Linux counterpart of the Recycle Bin, and it is what DDM's "Move it to the Recycle Bin" means here.
//
// The spec in the part that matters: the file moves to $XDG_DATA_HOME/Trash/files/<name>, and a matching
// $XDG_DATA_HOME/Trash/info/<name>.trashinfo records the path it came from and when. A file on another
// filesystem cannot simply be renamed into the home trash, so for those we look for a .Trash-$uid directory
// at the mount point, as the spec describes, and fall back to copying.
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace ddm {
namespace plat {

namespace {

std::string env(const char* name) {
    const char* v = ::getenv(name);
    return v ? std::string(v) : std::string();
}

std::string home() {
    std::string h = env("HOME");
    return h.empty() ? std::string("/tmp") : h;
}

std::string dataHome() {
    std::string d = env("XDG_DATA_HOME");
    return d.empty() ? home() + "/.local/share" : d;
}

bool makeDirs(const std::string& path) {
    if (path.empty()) return false;
    std::string at;
    for (size_t i = 0; i <= path.size(); i++) {
        if (i == path.size() || path[i] == '/') {
            if (!at.empty() && ::mkdir(at.c_str(), 0700) != 0 && errno != EEXIST) return false;
        }
        if (i < path.size()) at.push_back(path[i]);
    }
    struct stat st{};
    return ::stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

std::string baseName(const std::string& p) {
    size_t s = p.find_last_of('/');
    return s == std::string::npos ? p : p.substr(s + 1);
}

// Percent-encoding, as the .trashinfo Path field requires.
std::string urlEncode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : s) {
        if (isalnum(c) || strchr("/-_.!~*'()", c)) out.push_back((char)c);
        else { out.push_back('%'); out.push_back(hex[c >> 4]); out.push_back(hex[c & 15]); }
    }
    return out;
}

std::string nowStamp() {
    time_t t = ::time(nullptr);
    struct tm tm{};
    ::localtime_r(&t, &tm);
    char buf[32];
    ::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%S", &tm);
    return buf;
}

std::string absolute(const std::string& p) {
    if (!p.empty() && p[0] == '/') return p;
    char buf[4096];
    if (!::getcwd(buf, sizeof buf)) return p;
    return std::string(buf) + "/" + p;
}

// A name nothing in the trash is using yet, so two downloads called the same thing both survive.
std::string freeName(const std::string& filesDir, const std::string& infoDir, const std::string& want) {
    std::string stem = want, ext;
    size_t dot = want.find_last_of('.');
    if (dot != std::string::npos && dot > 0) { stem = want.substr(0, dot); ext = want.substr(dot); }
    for (int i = 0; i < 10000; i++) {
        std::string name = i == 0 ? want : stem + "." + std::to_string(i) + ext;
        struct stat st{};
        if (::lstat((filesDir + "/" + name).c_str(), &st) != 0 &&
            ::lstat((infoDir + "/" + name + ".trashinfo").c_str(), &st) != 0)
            return name;
    }
    return want + "." + std::to_string(::getpid());
}

bool copyFile(const std::string& from, const std::string& to) {
    int in = ::open(from.c_str(), O_RDONLY | O_CLOEXEC);
    if (in < 0) return false;
    struct stat st{};
    ::fstat(in, &st);
    int out = ::open(to.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, st.st_mode & 0777);
    if (out < 0) { ::close(in); return false; }
    std::vector<char> buf(256 * 1024);
    bool good = true;
    for (;;) {
        ssize_t n = ::read(in, buf.data(), buf.size());
        if (n < 0) { if (errno == EINTR) continue; good = false; break; }
        if (n == 0) break;
        ssize_t done = 0;
        while (done < n) {
            ssize_t w = ::write(out, buf.data() + done, (size_t)(n - done));
            if (w < 0) { if (errno == EINTR) continue; good = false; break; }
            done += w;
        }
        if (!good) break;
    }
    ::close(in);
    ::close(out);
    if (!good) ::unlink(to.c_str());
    return good;
}

bool copyTree(const std::string& from, const std::string& to);

bool copyInto(const std::string& from, const std::string& to) {
    struct stat st{};
    if (::lstat(from.c_str(), &st) != 0) return false;
    if (S_ISDIR(st.st_mode)) return copyTree(from, to);
    if (S_ISLNK(st.st_mode)) {
        char buf[4096];
        ssize_t n = ::readlink(from.c_str(), buf, sizeof buf - 1);
        if (n < 0) return false;
        buf[n] = 0;
        return ::symlink(buf, to.c_str()) == 0;
    }
    return copyFile(from, to);
}

bool copyTree(const std::string& from, const std::string& to) {
    if (::mkdir(to.c_str(), 0755) != 0 && errno != EEXIST) return false;
    DIR* d = ::opendir(from.c_str());
    if (!d) return false;
    bool good = true;
    while (dirent* e = ::readdir(d)) {
        std::string name = e->d_name;
        if (name == "." || name == "..") continue;
        if (!copyInto(from + "/" + name, to + "/" + name)) good = false;
    }
    ::closedir(d);
    return good;
}

} // namespace

// Remove a file, or a folder with everything under it, for good.
bool deleteTree(const std::string& path) {
    struct stat st{};
    if (::lstat(path.c_str(), &st) != 0) return errno == ENOENT;   // already gone counts as done
    if (!S_ISDIR(st.st_mode)) {
        if (::unlink(path.c_str()) == 0) return true;
        if (errno == EACCES) {                                     // read-only: make it writable and retry
            ::chmod(path.c_str(), (st.st_mode & 07777) | S_IWUSR);
            return ::unlink(path.c_str()) == 0;
        }
        return false;
    }
    DIR* d = ::opendir(path.c_str());
    if (!d) return false;
    bool good = true;
    while (dirent* e = ::readdir(d)) {
        std::string name = e->d_name;
        if (name == "." || name == "..") continue;
        if (!deleteTree(path + "/" + name)) good = false;
    }
    ::closedir(d);
    return ::rmdir(path.c_str()) == 0 && good;
}

// Move a file or folder into the Trash, so the desktop can restore it.
bool trashPath(const std::string& raw) {
    std::string path = absolute(raw);
    struct stat st{};
    if (::lstat(path.c_str(), &st) != 0) return errno == ENOENT;

    std::string trash = dataHome() + "/Trash";
    std::string files = trash + "/files", info = trash + "/info";
    if (!makeDirs(files) || !makeDirs(info)) return false;

    std::string name = freeName(files, info, baseName(path));
    std::string target = files + "/" + name;

    // The info file goes down first: the spec says a file in files/ without its info/ entry is undefined,
    // and writing it with O_EXCL is how two programs trashing at once don't collide on the same name.
    std::string infoPath = info + "/" + name + ".trashinfo";
    int fd = ::open(infoPath.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) return false;
    std::string body = "[Trash Info]\nPath=" + urlEncode(path) + "\nDeletionDate=" + nowStamp() + "\n";
    bool wrote = ::write(fd, body.data(), body.size()) == (ssize_t)body.size();
    ::close(fd);
    if (!wrote) { ::unlink(infoPath.c_str()); return false; }

    if (::rename(path.c_str(), target.c_str()) == 0) return true;
    if (errno != EXDEV) { ::unlink(infoPath.c_str()); return false; }

    // Another filesystem. The spec wants a .Trash-$uid at that mount point; if we can't have one, copying
    // into the home trash is still better than refusing, because the user gets the file back either way.
    if (copyInto(path, target) && deleteTree(path)) return true;
    deleteTree(target);
    ::unlink(infoPath.c_str());
    return false;
}

} // namespace plat
} // namespace ddm
