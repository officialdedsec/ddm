// What a video file gets called when its address won't say.
// Native, no Windows: g++ -std=c++17 -I src -o mediaexttest tests/mediaexttest.cpp && ./mediaexttest
#include "../src/core/mediaext.hpp"
#include <cstdio>
#include <string>

using namespace ddm;

static int fails = 0, total = 0;
static void eq(const std::string& got, const std::string& want, const std::string& what) {
    total++;
    if (got == want) return;
    fails++;
    printf("FAIL %-56s got [%s] want [%s]\n", what.c_str(), got.c_str(), want.c_str());
}
static void yes(bool got, bool want, const std::string& what) {
    total++;
    if (got == want) return;
    fails++;
    printf("FAIL %-56s got %d want %d\n", what.c_str(), (int)got, (int)want);
}

int main() {
    // The reported case: a site that serves its videos from a program's address.
    eq(mediaExtFor("php", ""), "mp4", "player.php with nothing else known");
    eq(mediaExtFor("php", "video/mp4"), "mp4", "player.php that the browser was told is mp4");
    eq(mediaExtFor("php", "video/webm"), "webm", "player.php that is really webm");
    eq(mediaExtFor("cgi", "video/x-matroska"), "mkv", "get_file.cgi that is really mkv");
    eq(mediaExtFor("aspx", "video/quicktime"), "mov", "stream.aspx that is really mov");
    eq(mediaExtFor("do", ""), "mp4", "a .do address");
    eq(mediaExtFor("jsp", ""), "mp4", "a .jsp address");
    eq(mediaExtFor("", ""), "mp4", "an address with no ending at all");

    // A real ending is still believed, and beats the type.
    eq(mediaExtFor("mp4", ""), "mp4", "a plain .mp4");
    eq(mediaExtFor("webm", ""), "webm", "a plain .webm");
    eq(mediaExtFor("mkv", "video/mp4"), "mkv", "the address wins when it means something");
    eq(mediaExtFor("MP4", ""), "mp4", "shouty endings are lowercased");
    eq(mediaExtFor("M4A", "audio/mpeg"), "m4a", "a shouty sound ending still wins");
    eq(mediaExtFor("mov", ""), "mov", "quicktime");
    eq(mediaExtFor("ts", ""), "ts", "a short ending is fine");

    // Sound.
    eq(mediaExtFor("php", "audio/mpeg"), "mp3", "sound served from a program's address");
    eq(mediaExtFor("php", "audio/mp4"), "m4a", "m4a sound");
    eq(mediaExtFor("php", "audio/ogg"), "ogg", "ogg sound");
    eq(mediaExtFor("php", "audio/x-flac"), "flac", "flac sound");

    // The type comes with extra words on it, as servers send it.
    eq(mediaExtFor("php", "video/mp4; charset=utf-8"), "mp4", "a type with a charset after it");
    eq(mediaExtFor("php", "VIDEO/MP4"), "mp4", "a shouty type");
    eq(mediaExtFor("php", " video/mp4"), "mp4", "a type with a space in front");

    // A type nobody knows is no better than nothing.
    eq(mediaExtFor("php", "application/octet-stream"), "mp4", "a type that says nothing");
    eq(mediaExtFor("php", "text/html"), "mp4", "a page's type");
    eq(mediaExtFor("php", "binary/octet-stream"), "mp4", "another type that says nothing");

    // Nothing absurd is ever believed as an ending.
    eq(mediaExtFor("html", ""), "mp4", "html is not a video");
    eq(mediaExtFor("exe", ""), "mp4", "nor is a program");
    eq(mediaExtFor("mp44444", ""), "mp4", "nor is a very long ending");
    eq(mediaExtFor("m", ""), "mp4", "nor a single letter nobody uses");

    // The ending test on its own.
    yes(isMediaExt("mp4"), true, "mp4 is a media ending");
    yes(isMediaExt("mkv"), true, "mkv is a media ending");
    yes(isMediaExt("opus"), true, "opus is a media ending");
    yes(isMediaExt("php"), false, "php is not");
    yes(isMediaExt("aspx"), false, "aspx is not");
    yes(isMediaExt(""), false, "nothing is not");
    yes(isMediaExt("mpeg4"), false, "a five-letter ending is refused");

    // Whatever comes out must always be usable as a file ending.
    for (const char* e : {"php", "", "mp4", "HTML", "zzz", "exe"}) {
        for (const char* m : {"", "video/mp4", "nonsense", "audio/mpeg", "text/html"}) {
            std::string r = mediaExtFor(e, m);
            total++;
            bool ok = !r.empty() && r.size() <= 4;
            for (char c : r) if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9')) ok = false;
            if (!ok) { fails++; printf("FAIL mediaExtFor(%s,%s) gave an unusable ending [%s]\n", e, m, r.c_str()); }
        }
    }

    printf("%d/%d passed\n", total - fails, total);
    return fails ? 1 : 0;
}
