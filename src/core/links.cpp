#include "links.hpp"
#include "pagecheck.hpp"
#include "http.hpp"
#include "media.hpp"
#include "mega.hpp"
#include "torrent.hpp"
#include "../common/util.hpp"
#include <map>
#include <mutex>
#include <regex>
#include <set>

namespace ddm {
namespace links {

namespace {
const std::set<std::string> kFileExt = {"zip", "rar", "7z", "tar", "gz", "bz2", "xz", "zst", "apk", "xapk", "apks", "pdf", "doc", "docx", "xls", "xlsx", "ppt", "pptx", "txt", "csv",
    "epub", "mobi", "mp4", "mkv", "webm", "avi", "mov", "m4v", "3gp", "mp3", "m4a", "aac", "flac", "wav", "ogg", "opus", "jpg", "jpeg", "png", "gif", "webp", "iso", "img",
    "exe", "msi", "msix", "appx", "dmg", "bin", "deb", "rpm", "msu", "cab", "wmv", "flv", "ts", "torrent"};

std::string htmlDecode(std::string s) {
    s = replaceAll(s, "&amp;", "&"); s = replaceAll(s, "&quot;", "\""); s = replaceAll(s, "&#39;", "'"); s = replaceAll(s, "&lt;", "<"); s = replaceAll(s, "&gt;", ">");
    return s;
}
std::string esc(const std::string& v) {
    std::string o;
    for (unsigned char c : v) { if (isalnum(c) || c == '-' || c == '.' || c == '_' || c == '~') o += static_cast<char>(c); else { char b[4]; snprintf(b, sizeof b, "%%%02X", c); o += b; } }
    return o;
}
std::string driveId(const std::string& url) {
    static const std::regex re("(?:/file/d/|/d/|[?&](?:id|ids)=|/uc\\?[^#]*\\bid=)([A-Za-z0-9_\\-]{10,})", std::regex::icase);
    std::smatch m;
    return std::regex_search(url, m, re) ? std::string(m[1]) : "";
}
} // namespace

Type classify(const std::string& url) {
    if (isMagnet(url)) return Type::Magnet;
    if (isMegaLink(url)) return Type::Mega;
    if (isDrive(url)) return Type::DirectFile;
    std::string path = url;
    size_t p = path.find("://");
    if (p != std::string::npos) { size_t sl = path.find('/', p + 3); path = sl == std::string::npos ? "" : path.substr(sl); }
    size_t q = path.find_first_of("?#");
    if (q != std::string::npos) path = path.substr(0, q);
    path = lower(path);
    if (endsWith(path, ".torrent")) return Type::TorrentFile;
    if (isVideoSite(url)) return Type::Video;
    std::string last = path.substr(path.rfind('/') == std::string::npos ? 0 : path.rfind('/') + 1);
    size_t dot = last.rfind('.');
    if (dot != std::string::npos && kFileExt.count(last.substr(dot + 1))) return Type::DirectFile;
    return Type::Web;
}

std::string magnetName(const std::string& uri) {
    static const std::regex re("[?&]dn=([^&]+)", std::regex::icase);
    std::smatch m;
    if (!std::regex_search(uri, m, re)) return "";
    return urlDecode(replaceAll(m[1], "+", " "));
}

bool isDrive(const std::string& url) {
    std::string h = lower(urlHost(url));
    return (h == "drive.google.com" || h == "drive.usercontent.google.com" || h == "docs.google.com") && !driveId(url).empty();
}

std::mutex g_driveMu;
std::map<std::string, std::pair<std::string, int64_t>> g_driveCache;   // file id -> (address that works, when)

void forgetDrive(const std::string& url) {
    std::string id = driveId(url);
    if (id.empty()) return;
    std::lock_guard<std::mutex> g(g_driveMu);
    g_driveCache.erase(id);
}

std::string resolveDrive(const std::string& url, const std::string& cookies, std::string* why) {
    std::string id = driveId(url);
    if (id.empty()) return url;
    const std::string direct = "https://drive.usercontent.google.com/download?id=" + id + "&export=download";
    // The address found below is kept for a few minutes and handed to whoever asks next. Google's confirmation
    // page gives out a token that works once, so the window that shows the file's size and the download that
    // follows it must use the same one: asking twice leaves the download holding a token already spent.
    {
        std::lock_guard<std::mutex> g(g_driveMu);
        auto it = g_driveCache.find(id);
        if (it != g_driveCache.end() && nowMs() - it->second.second < 4 * 60 * 1000) return it->second.first;
    }
    auto keep = [&](const std::string& u) {
        std::lock_guard<std::mutex> g(g_driveMu);
        g_driveCache[id] = {u, nowMs()};
        if (g_driveCache.size() > 64) g_driveCache.clear();
        return u;
    };
    RequestInfo r;
    r.url = direct + "&confirm=t";
    r.cookies = cookies;
    ResponseInfo ri;
    // A small file comes straight back. A big one never does: Google always puts its "we can't scan this for
    // viruses" page in the way, and the address behind that page carries a uuid that only the page knows.
    if (probe(r, ri) && ri.status < 400 && ri.mime.find("text/html") == std::string::npos) return keep(direct + "&confirm=t");
    r.url = direct;
    std::string html;
    long st = http::get(r, html, nullptr, 512 * 1024, 30);
    if (st == 404 || st == 410) { if (why) *why = "This Google Drive file no longer exists."; return url; }
    if (st == 403) { if (why) *why = "Google Drive refused this file. It may not be shared with everyone, or its daily download limit is reached."; return url; }
    logLine("drive: " + id + " confirm page " + std::to_string(st) + ", " + std::to_string(html.size()) + " bytes");
    if (st == 200) {
        // Not a page at all: the file itself started arriving, so this address is the right one. (It gets here
        // when the question above went unanswered — some servers won't answer a HEAD.)
        if (!pagecheck::looksLikeHtml(html.data(), html.size())) return keep(direct + "&confirm=t");
        std::string refusal = pagecheck::driveRefusal(html);
        if (!refusal.empty()) { if (why) *why = refusal; return url; }
        // the form is cut out by hand: a regular expression run over a whole page goes very deep (a big page could crash it)
        static const std::regex form("^<form[^>]*\\baction=\"([^\"]+)\"[^>]*>$", std::regex::icase);
        static const std::regex input("<input\\b[^>]*?\\bname=\"([^\"]+)\"[^>]*?\\bvalue=\"([^\"]*)\"", std::regex::icase);
        std::smatch fm;
        std::string lowHtml = lower(html), formTag, inner;
        bool found = false;
        for (size_t fa = lowHtml.find("<form"), n = 0; fa != std::string::npos && n < 20 && !found; fa = lowHtml.find("<form", fa + 5), n++) {   // the first form with an action
            size_t te = lowHtml.find('>', fa), fb = lowHtml.find("</form>", fa);
            if (te == std::string::npos || fb == std::string::npos || te > fb) break;
            if (te - fa > 2048) continue;
            formTag = html.substr(fa, te + 1 - fa);
            found = std::regex_search(formTag, fm, form);
            if (found) inner = html.substr(te + 1, std::min<size_t>(fb - te - 1, 65536));
        }
        if (found) {
            std::string action = htmlDecode(fm[1]);
            if (startsWith(lower(action), "https://") && (lower(urlHost(action)) == "google.com" || endsWith(lower(urlHost(action)), ".google.com"))) {
                // every hidden field the form carries (id, export, authuser, confirm and, on newer pages, uuid)
                std::string out = action;
                bool first = action.find('?') == std::string::npos;
                bool haveConfirm = false;
                for (auto it = std::sregex_iterator(inner.begin(), inner.end(), input); it != std::sregex_iterator(); ++it) {
                    std::string k = (*it)[1], v = htmlDecode((*it)[2]);
                    if (lower(k) == "confirm") haveConfirm = true;
                    out += (first ? "?" : "&");
                    first = false;
                    out += esc(k) + "=" + esc(v);
                }
                if (!haveConfirm) out += "&confirm=t";
                // Not checked with a HEAD first: Google answers a HEAD on this address with the page again,
                // and the token in it is good for one request, so asking would spend it. If it does turn out
                // to be a page, the download notices on the first bytes and stops before anything is saved.
                logLine("drive: form gives host " + urlHost(out) + ", " + std::to_string(out.size()) + " chars");
                return keep(out);
            }
        }
    }
    if (st != 200) {
        if (why) *why = "Google Drive answered " + std::to_string(st) + " for this file.";
        return url;
    }
    // A page with no form DDM could read. The plain address is still the best guess, and if it answers with a
    // page too the download stops on the first bytes and says so, so nothing lands on the disk either way.
    logLine("drive: no form on the page, falling back");
    return direct + "&confirm=t";
}

} // namespace links
} // namespace ddm
