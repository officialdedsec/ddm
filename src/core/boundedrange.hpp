// Sites whose file servers refuse an open-ended byte range.
//
// Asking for "bytes=0-" — everything from here to the end — is the ordinary way to start a download, and almost
// every server answers it. A few refuse it outright and serve only a range that names where to stop. Google
// Drive is one; Bilibili is another. Both answer "bytes=0-1048575" with the file and "bytes=0-" with a refusal,
// measured against their own servers, so DDM asks them the way they will answer: a fixed stretch at a time,
// the very first request included.
//
// Both also serve a stretch from the middle, so a download of theirs can still be resumed and split.
//
// A pure header with no Windows in it, so it can be tested on its own.
#pragma once
#include <string>

namespace ddm {

// pageSite: the registrable site of the page the file came from ("bilibili.com"), as urlSite() gives it.
// fileHost: the full host the file itself is on ("upos-hz-mirrorakam.akamaized.net"), as urlHost() gives it.
// Both are compared lower-case; pass them as those helpers return them.
inline bool wantsBoundedRange(const std::string& pageSite, const std::string& fileHost) {
    auto lower = [](const std::string& s) {
        std::string o;
        for (char c : s) o += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        return o;
    };
    const std::string site = lower(pageSite), host = lower(fileHost);

    // Bilibili. Its videos come from a different host every time — upos-*.bilivideo.com, and mirrors on Akamai
    // and other networks — so the page it came from is what identifies them, with the known hosts as well for a
    // download that has lost its page.
    if (site == "bilibili.com" || site == "b23.tv" || site == "bilibili.tv") return true;
    auto endsWith = [](const std::string& s, const char* tail) {
        const std::string t = tail;
        return s.size() >= t.size() && s.compare(s.size() - t.size(), t.size(), t) == 0;
    };
    if (endsWith(host, ".bilivideo.com") || endsWith(host, ".bilivideo.cn") || endsWith(host, ".hdslb.com")) return true;
    return false;
}

} // namespace ddm
