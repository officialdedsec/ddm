// Telling a file from a web page about a file.
//
// A server that will not hand over a download usually says so with a web page and the status 200 that goes with
// an ordinary page. Nothing in a download engine notices that by itself, so the page lands on the disk under
// the file's name and the person is left with a "finished" download that won't open. These two tests stop that:
// one recognises the beginning of a page, the other reads Google Drive's refusal and says why in plain words.
//
// Both are plain text work with no Windows in them, so tests/pagechecktest.cpp exercises them on any machine.
#pragma once
#include <cctype>
#include <cstddef>
#include <string>

namespace ddm {
namespace pagecheck {

inline std::string lowerAscii(const std::string& s) {
    std::string o;
    o.reserve(s.size());
    for (unsigned char c : s) o += static_cast<char>(tolower(c));
    return o;
}

// Does this look like the start of a web page? Used only on a reply the server itself calls text/html, so it
// only has to catch a page, not guess at one.
inline bool looksLikeHtml(const char* p, size_t len) {
    size_t n = len < 512 ? len : 512;
    std::string head;
    head.reserve(n);
    for (size_t i = 0; i < n; i++) head += static_cast<char>(tolower(static_cast<unsigned char>(p[i])));
    size_t at = head.find_first_not_of(" \t\r\n\xEF\xBB\xBF");
    if (at == std::string::npos) return false;
    head = head.substr(at);
    for (int i = 0; i < 4 && head.compare(0, 4, "<!--") == 0; i++) {   // a page may open with a comment
        size_t end = head.find("-->");
        if (end == std::string::npos) return true;
        head = head.substr(end + 3);
        size_t s2 = head.find_first_not_of(" \t\r\n");
        head = s2 == std::string::npos ? std::string() : head.substr(s2);
    }
    // Only what a page actually begins with. Nothing looser: a file that merely contains "<html" somewhere is
    // not a page, and calling it one would throw away a real download.
    static const char* starts[] = {"<!doctype html", "<html", "<head", "<meta", "<title", "<script", "<?xml"};
    for (const char* s : starts)
        if (head.compare(0, std::string(s).size(), s) == 0) return true;
    return false;
}

// Why Google Drive won't give the file, in words worth showing. "" means the page is not a refusal — the
// ordinary "this file is large, confirm the download" form reaches here too, and that one is fine.
inline std::string driveRefusal(const std::string& html) {
    const std::string t = lowerAscii(html);
    auto has = [&](const char* s) { return t.find(s) != std::string::npos; };
    if (has("too many users have viewed or downloaded this file") || has("download quota") || has("quota for this file has been exceeded"))
        return "Google Drive has hit this file's daily download limit. Try again in about a day, or ask whoever owns it for another copy.";
    if (has("you need access") || has("request access") || has("permission to access"))
        return "This Google Drive file isn't shared with everyone. Ask its owner to share it, or open it in your browser while signed in to the account that may see it.";
    if (has("accounts.google.com/servicelogin") || has("signin/v2/identifier") || has("sign in to continue"))
        return "Google Drive wants you signed in for this file. Open it in your browser first, then send it to DDM again.";
    if (has("file has been deleted") || has("no longer exists") || has("item not found") || has("404. that\xe2\x80\x99s an error") || has("404. that's an error"))
        return "This Google Drive file no longer exists.";
    return "";
}

} // namespace pagecheck
} // namespace ddm
