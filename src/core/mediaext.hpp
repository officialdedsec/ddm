// What to call a video file when its address won't say.
//
// Plenty of sites hand a video out from something like player.php, get_file.cgi or stream.aspx. The ending of
// such an address describes the program that served the file, not the file itself, and taking it at its word is
// how a quality came to be listed as "PHP". So an ending is believed only when it is one a video or sound
// really comes in; failing that, what the browser was told the file is; failing both, mp4.
//
// A pure header with no Windows in it, so it can be tested on its own.
#pragma once
#include <string>

namespace ddm {

// true = an ending a video or sound file really comes in.
inline bool isMediaExt(const std::string& ext) {
    static const char* kExts[] = {
        "mp4", "m4v", "webm", "mkv", "mov", "avi", "flv", "ts", "m2ts", "mts", "wmv", "3gp", "3g2", "ogv",
        "mpg", "mpeg", "mpe", "divx", "rm", "rmvb", "asf", "vob", "f4v",
        "mp3", "m4a", "m4b", "aac", "flac", "wav", "opus", "ogg", "oga", "wma", "aiff", "ape", "mka",
    };
    if (ext.empty() || ext.size() > 4) return false;
    for (const char* e : kExts) if (ext == e) return true;
    return false;
}

// The ending that goes with a type the browser was given ("" = not one that is recognised).
inline std::string extFromMime(const std::string& mime) {
    std::string m;
    for (char c : mime) {
        if (c == ';' || c == ' ') break;
        m += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    }
    struct Row { const char* mime; const char* ext; };
    static const Row kRows[] = {
        {"video/mp4", "mp4"}, {"video/x-m4v", "m4v"}, {"video/webm", "webm"}, {"video/x-matroska", "mkv"},
        {"video/quicktime", "mov"}, {"video/x-msvideo", "avi"}, {"video/avi", "avi"}, {"video/x-flv", "flv"},
        {"video/flv", "flv"}, {"video/mp2t", "ts"}, {"video/3gpp", "3gp"}, {"video/3gpp2", "3g2"},
        {"video/ogg", "ogv"}, {"video/mpeg", "mpg"}, {"video/x-ms-wmv", "wmv"}, {"video/x-ms-asf", "asf"},
        {"audio/mpeg", "mp3"}, {"audio/mp3", "mp3"}, {"audio/mp4", "m4a"}, {"audio/x-m4a", "m4a"},
        {"audio/aac", "aac"}, {"audio/flac", "flac"}, {"audio/x-flac", "flac"}, {"audio/wav", "wav"},
        {"audio/x-wav", "wav"}, {"audio/wave", "wav"}, {"audio/opus", "opus"}, {"audio/ogg", "ogg"},
        {"audio/webm", "webm"}, {"audio/x-ms-wma", "wma"},
    };
    for (const Row& r : kRows) if (m == r.mime) return r.ext;
    return "";
}

// What to call the file: its address's ending when that means something, else the type the browser was told it
// is, else mp4 — which is what a video served from a program's address almost always turns out to be.
inline std::string mediaExtFor(const std::string& urlExt, const std::string& mime) {
    std::string e;
    for (char c : urlExt) e += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    if (isMediaExt(e)) return e;
    std::string byType = extFromMime(mime);
    if (!byType.empty()) return byType;
    return "mp4";
}

} // namespace ddm
