// ddm-linux-check: does DDM's Linux foundation work on this machine?
//
// This is not DDM. The download engine and the window are not ported yet. What this program does is run the
// parts that ARE ported, on your own computer, so you can see for yourself what works rather than take my
// word for it: the file layer, the freedesktop Trash, the XDG folders, the resources DDM carries inside
// itself, and the server-country lookup that 4.5.3 added.
//
//     ./ddm-linux-check                 everything
//     ./ddm-linux-check 8.8.8.8 1.1.1.1 look those addresses up as well
#include "../../winapi.hpp"

#include "../../../common/util.hpp"
#include "../../../core/crypto.hpp"
#include "../../../core/geoip.hpp"

#include <cstdio>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>
#include <vector>

namespace {

int g_pass = 0, g_fail = 0;

void say(bool ok, const std::string& what, const std::string& detail = "") {
    std::printf("  %s  %-46s %s\n", ok ? "\033[32mok\033[0m  " : "\033[31mFAIL\033[0m", what.c_str(), detail.c_str());
    ok ? g_pass++ : g_fail++;
}

void head(const char* title) { std::printf("\n\033[1m%s\033[0m\n", title); }

bool there(const std::string& p) { struct stat st{}; return ::stat(p.c_str(), &st) == 0; }

std::string slurp(const std::string& p) {
    std::string s;
    if (FILE* f = ::fopen(p.c_str(), "rb")) {
        char b[4096];
        size_t n;
        while ((n = ::fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
        ::fclose(f);
    }
    return s;
}

std::string env(const char* k) {
    const char* v = ::getenv(k);
    return v ? v : "";
}

std::string homeDir() { return env("HOME").empty() ? "/tmp" : env("HOME"); }

std::string trashDir() {
    std::string d = env("XDG_DATA_HOME");
    return (d.empty() ? homeDir() + "/.local/share" : d) + "/Trash";
}

} // namespace

int main(int argc, char** argv) {
    std::printf("\033[1mDDM for Linux - foundation check\033[0m\n");
    utsname u{};
    if (::uname(&u) == 0) std::printf("%s %s on %s\n", u.sysname, u.release, u.machine);
    std::string desktop = env("XDG_CURRENT_DESKTOP"), session = env("XDG_SESSION_TYPE");
    std::printf("desktop: %s   session: %s\n", desktop.empty() ? "(unknown)" : desktop.c_str(),
                session.empty() ? "(unknown)" : session.c_str());

    // ---------------------------------------------------------------- files
    head("Files, through the Windows calls the engine makes");
    std::string dir = "/tmp/ddm-linux-check";
    ddm::removeTree(dir);
    ::mkdir(dir.c_str(), 0755);
    std::wstring wp = ddm::W(dir + "/sample.bin");
    HANDLE h = CreateFileW(wp.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    say(h != INVALID_HANDLE_VALUE, "open a file for reading and writing");
    const char* text = "DDM writes this the same way it does on Windows";
    DWORD n = 0;
    say(WriteFile(h, text, (DWORD)::strlen(text), &n, nullptr) && n == ::strlen(text), "write to it");
    LARGE_INTEGER at{};
    at.QuadPart = 11;
    char buf[8] = {};
    DWORD got = 0;
    // The read happens first and on its own: the order in which a call's arguments are evaluated is up to the
    // compiler, so building the message in the same call could describe a buffer nothing had filled in yet.
    bool seekRead = SetFilePointerEx(h, at, nullptr, FILE_BEGIN) && ReadFile(h, buf, 4, &got, nullptr) && got == 4;
    say(seekRead, "seek to a byte offset and read", std::string("got \"") + buf + "\" from offset 11");
    LARGE_INTEGER sz{};
    say(GetFileSizeEx(h, &sz) && sz.QuadPart == (LONGLONG)::strlen(text), "ask its size");
    CloseHandle(h);

    // ---------------------------------------------------------------- non-ASCII names
    head("Names that aren't English");
    bool allNames = true;
    for (const char* name : {"日本語のファイル.mp4", "Česká píseň.mp3", "فيديو عربي.mkv", "Ελληνικά.zip"}) {
        std::string p = dir + "/" + name;
        HANDLE f = CreateFileW(ddm::W(p).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        bool ok = f != INVALID_HANDLE_VALUE;
        if (ok) CloseHandle(f);
        ok = ok && there(p);
        if (!ok) allNames = false;
    }
    say(allNames, "create files with Japanese, Czech, Arabic and Greek names");
    std::vector<std::string> listed = ddm::listDir(dir);
    say(listed.size() >= 5, "list them back", std::to_string(listed.size()) + " entries");

    // ---------------------------------------------------------------- the trash
    head("Deleting, the way 4.5.3 asks about");
    std::string victim = dir + "/to-be-trashed.bin";
    { HANDLE f = CreateFileW(ddm::W(victim).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
      DWORD w = 0; WriteFile(f, "bytes", 5, &w, nullptr); CloseHandle(f); }
    bool trashed = ddm::trashOrDelete(victim, false);
    say(trashed && !there(victim), "\"Move it to the Recycle Bin\" takes the file away");
    std::string inTrash = trashDir() + "/files/to-be-trashed.bin";
    say(there(inTrash), "it is in your Trash", trashDir() + "/files");
    std::string info = slurp(trashDir() + "/info/to-be-trashed.bin.trashinfo");
    say(info.rfind("[Trash Info]", 0) == 0 && info.find("Path=" + victim) != std::string::npos,
        "your desktop's Restore will put it back where it was");

    std::string gone = dir + "/for-good.bin";
    { HANDLE f = CreateFileW(ddm::W(gone).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
      CloseHandle(f); }
    say(ddm::trashOrDelete(gone, true) && !there(gone) && !there(trashDir() + "/files/for-good.bin"),
        "\"Delete it permanently\" leaves nothing behind");

    // ---------------------------------------------------------------- folders
    head("Where DDM will put things on this machine");
    PWSTR dl = nullptr;
    bool okDl = SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, 0, nullptr, &dl)) && dl && *dl;
    say(okDl, "your Downloads folder", okDl ? ddm::U(dl) : "");
    if (dl) CoTaskMemFree(dl);
    wchar_t cfg[MAX_PATH] = {};
    bool okCfg = SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, cfg)) && cfg[0];
    say(okCfg, "where its settings will live", okCfg ? ddm::U(cfg) + "/ddm" : "");

    // ---------------------------------------------------------------- resources
    head("The files DDM carries inside itself");
    HRSRC help = FindResourceW(nullptr, L"HELPTEXT", RT_RCDATA);
    DWORD helpSize = help ? SizeofResource(nullptr, help) : 0;
    say(help && helpSize > 1000, "the help text", std::to_string(helpSize) + " bytes");
    HRSRC flag = FindResourceW(nullptr, L"CFLAG_JP", RT_RCDATA);
    say(flag != nullptr, "the country flags drawn for the Server row");
    HRSRC lang = FindResourceW(nullptr, L"LANG_TR", RT_RCDATA);
    say(lang != nullptr, "the translations");
    std::printf("        this desktop's language id: 0x%04X\n", (unsigned)GetUserDefaultUILanguage());

    // ---------------------------------------------------------------- geoip
    head("The server country, as 4.5.3 shows it in the download window");
    HRSRC geo = FindResourceW(nullptr, L"GEOIPDB", RT_RCDATA);
    say(geo && SizeofResource(nullptr, geo) > 100000, "the offline address table",
        geo ? std::to_string(SizeofResource(nullptr, geo) / 1024) + " KB, nothing looked up online" : "");
    struct { const char* ip; const char* who; } known[] = {
        {"8.8.8.8", "Google DNS"}, {"1.1.1.1", "Cloudflare DNS"},
        {"2400:cb00::1", "Cloudflare, over IPv6"}, {"13.107.42.14", "Microsoft"},
    };
    for (auto& k : known) {
        ddm::geoip::Place p = ddm::geoip::of(k.ip);
        say(p.known(), std::string(k.ip) + "  (" + k.who + ")", p.known() ? p.name + " [" + p.code + "]" : "not in the table");
    }
    for (int i = 1; i < argc; i++) {
        ddm::geoip::Place p = ddm::geoip::of(argv[i]);
        std::printf("  \033[36m->\033[0m    %-46s %s\n", argv[i],
                    p.known() ? (p.name + " [" + p.code + "]").c_str() : "not in the table");
    }

    // ---------------------------------------------------------------- crypto
    head("Signatures and hashing, on Mbed TLS instead of Windows CNG");
    using namespace ddm::crypto;
    // Held as std::string, not as .c_str() of a temporary: those pointers would dangle the moment the
    // array finished being built, and the test would report a digest mismatch that isn't there.
    const struct { std::string got, want, what; } vectors[] = {
        {hex(sha256("")), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "SHA-256 of nothing"},
        {hex(sha256("abc")), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA-256 of \"abc\""},
        {hex(sha1("abc")), "a9993e364706816aba3e25717850c26c9cd0d89d", "SHA-1 of \"abc\""},
        {hex(md5("abc")), "900150983cd24fb0d6963f7d28e17f72", "MD5 of \"abc\""},
    };
    for (const auto& v : vectors) say(v.got == v.want, v.what, v.got);
    say(hex(sha256(std::string(1000000, 'a'))) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0",
        "SHA-256 of a million a's");
    say(b64(sha256("abc")) == "ungWv48Bz+pBQUDeXa4iI7ADYaOWF3qctBD/YfIAFa0=", "base64 of a digest");
    {
        Bytes key(32), iv(16), enc, dec;
        for (int i = 0; i < 32; i++) key[i] = (unsigned char)i;
        for (int i = 0; i < 16; i++) iv[i] = (unsigned char)(i * 7);
        Bytes plain;
        for (const char* p = "MEGA's files are decrypted with this"; *p; p++) plain.push_back((unsigned char)*p);
        Bytes iv2 = iv;
        bool e = aesCbc(true, key, iv, plain, enc);
        bool d = aesCbc(false, key, iv2, enc, dec);
        say(e && d && dec == plain, "AES-256-CBC gives back exactly what went in");
        Bytes bad = enc, nope, iv3 = iv;
        bad[3] ^= 0xFF;
        aesCbc(false, key, iv3, bad, nope);
        say(nope != plain, "a tampered block does not decrypt to the original");
    }
    {
        Bytes junk(256, 0x41), none;
        const char* msg = "pretend this is update.json";
        say(!verifyConfig(msg, 27, none) && !verifyConfig(msg, 27, junk),
            "a forged signature on update.json is refused");
        say(!verifyDdm(msg, 27, junk), "a forged DDM.exe.sig is refused");
    }

    // ---------------------------------------------------------------- running a program
    head("Starting another program, the way ffmpeg is started");
    {
        HANDLE rd = nullptr, wr = nullptr;
        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof sa;
        sa.bInheritHandle = TRUE;
        say(CreatePipe(&rd, &wr, &sa, 0) && rd && wr, "make a pipe to read its output");
        STARTUPINFOW si{};
        si.cb = sizeof si;
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = wr;
        si.hStdError = wr;
        PROCESS_INFORMATION pi{};
        std::wstring cmd = ddm::W("/bin/echo ddm-can-start-programs");
        bool started = CreateProcessW(nullptr, (LPWSTR)cmd.c_str(), nullptr, nullptr, TRUE, 0, nullptr,
                                      nullptr, &si, &pi) != 0;
        say(started, "start it");
        CloseHandle(wr);
        std::string out;
        if (started) {
            char b[256];
            DWORD r = 0;
            while (ReadFile(rd, b, sizeof b - 1, &r, nullptr) && r > 0) { b[r] = 0; out += b; }
            DWORD code = STILL_ACTIVE;
            for (int i = 0; i < 100 && code == STILL_ACTIVE; i++) { GetExitCodeProcess(pi.hProcess, &code); if (code == STILL_ACTIVE) Sleep(10); }
            say(code == 0, "it finished and reported success", "exit code " + std::to_string((long)code));
            while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
            say(out == "ddm-can-start-programs", "DDM read back what it printed", "\"" + out + "\"");
            CloseHandle(pi.hProcess);
        }
        CloseHandle(rd);
        bool haveFfmpeg = ::system("command -v ffmpeg >/dev/null 2>&1") == 0;
        std::printf("        ffmpeg on this machine: %s\n",
                    haveFfmpeg ? "yes (DDM will use it to join video and sound)"
                               : "not installed - 'sudo apt install ffmpeg' when DDM needs it");
    }

    // ---------------------------------------------------------------- the browser helper's socket
    head("The channel the browser add-on talks over");
    {
        HANDLE server = CreateNamedPipeW(L"\\\\.\\pipe\\ddm-check", PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE, 4,
                                         4096, 4096, 0, nullptr);
        say(server != INVALID_HANDLE_VALUE, "DDM can listen for the helper");
        const char* rt = ::getenv("XDG_RUNTIME_DIR");
        std::printf("        socket lives in: %s\n", rt && *rt ? rt : "/tmp (no XDG_RUNTIME_DIR here)");
        if (server != INVALID_HANDLE_VALUE) CloseHandle(server);
    }

    // ---------------------------------------------------------------- adapters and power
    head("This machine's networks");
    {
        ULONG size = 0;
        GetAdaptersAddresses(0, 0, nullptr, nullptr, &size);
        std::vector<char> buf(size ? size : 1);
        ULONG rc = size ? GetAdaptersAddresses(0, 0, nullptr, (IP_ADAPTER_ADDRESSES*)buf.data(), &size) : 1;
        int count = 0;
        std::string names;
        if (rc == ERROR_SUCCESS)
            for (auto* a = (IP_ADAPTER_ADDRESSES*)buf.data(); a; a = a->Next) {
                count++;
                if (!names.empty()) names += ", ";
                names += a->AdapterName ? a->AdapterName : "?";
            }
        say(count > 0, "list the network adapters DDM can bind to", names);
        SYSTEM_POWER_STATUS ps{};
        GetSystemPowerStatus(&ps);
        std::printf("        mains power: %s   battery: %s\n",
                    ps.ACLineStatus == 1 ? "plugged in" : ps.ACLineStatus == 0 ? "on battery" : "unknown",
                    ps.BatteryLifePercent == 255 ? "none" : (std::to_string((int)ps.BatteryLifePercent) + "%").c_str());
    }

    // ---------------------------------------------------------------- what is not here yet
    head("Not ported yet - so you know what you are not seeing");
    std::printf("  The window and all of its dialogs (15,345 lines - none of it started), the\n"
                "  download engine's own wiring, the tray icon, the vault, and the installer.\n"
                "  There is no .deb yet and nothing here downloads a file. This program checks\n"
                "  the ground the rest will stand on, and nothing more.\n");

    ddm::removeTree(dir);
    ddm::trashOrDelete(inTrash, true);
    ::unlink((trashDir() + "/info/to-be-trashed.bin.trashinfo").c_str());

    std::printf("\n%s%d checks passed, %d failed\033[0m\n", g_fail ? "\033[31m" : "\033[32m", g_pass, g_fail);
    if (!g_fail) std::printf("DDM's Linux foundation works on this machine.\n");
    return g_fail ? 1 : 0;
}
