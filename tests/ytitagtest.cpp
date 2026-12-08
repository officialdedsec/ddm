// What YouTube's stream numbers mean: the table DDM leans on when YouTube itself won't answer.
// Native, no Windows: g++ -std=c++17 -I src -o ytitagtest tests/ytitagtest.cpp && ./ytitagtest
#include "../src/core/ytitag.hpp"
#include <cstdio>
#include <set>
#include <string>

using namespace ddm::youtube;

static int fails = 0, total = 0;
static void check(bool ok, const std::string& what) {
    total++;
    if (ok) return;
    fails++;
    printf("FAIL %s\n", what.c_str());
}
static void sizeIs(int itag, int height, int fps, const char* what) {
    ItagInfo i;
    total++;
    if (!itagInfo(itag, i)) { fails++; printf("FAIL %s: itag %d isn't listed\n", what, itag); return; }
    if (i.height == height && i.fps == fps) return;
    fails++;
    printf("FAIL %s: itag %d is %dp%d, expected %dp%d\n", what, itag, i.height, i.fps, height, fps);
}

int main() {
    ItagInfo i;

    // The sizes people actually pick.
    sizeIs(137, 1080, 0, "1080p H.264");
    sizeIs(136, 720, 0, "720p H.264");
    sizeIs(135, 480, 0, "480p H.264");
    sizeIs(134, 360, 0, "360p H.264");
    sizeIs(248, 1080, 0, "1080p VP9");
    sizeIs(313, 2160, 0, "4K VP9");
    sizeIs(315, 2160, 60, "4K60 VP9");
    sizeIs(299, 1080, 60, "1080p60 H.264");
    sizeIs(399, 1080, 0, "1080p AV1");
    sizeIs(401, 2160, 0, "4K AV1");

    // Picture only, sound only, and the old both-in-one.
    check(itagVideoOnly(137), "137 is picture only");
    check(itagVideoOnly(248), "248 is picture only");
    check(itagVideoOnly(399), "399 is picture only");
    check(itagAudioOnly(140), "140 is sound only");
    check(itagAudioOnly(251), "251 is sound only");
    check(!itagVideoOnly(18) && itagHasVideo(18) && itagHasAudio(18), "18 carries both");
    check(!itagVideoOnly(22) && itagHasVideo(22) && itagHasAudio(22), "22 carries both");
    check(!itagAudioOnly(18), "18 is not sound only");

    // The sound streams rank by how good they are, so the best one is picked.
    ItagInfo a139, a140, a141, a249, a250, a251;
    check(itagInfo(139, a139) && itagInfo(140, a140) && itagInfo(141, a141), "the m4a sound streams are listed");
    check(itagInfo(249, a249) && itagInfo(250, a250) && itagInfo(251, a251), "the opus sound streams are listed");
    check(a139.kbps < a140.kbps && a140.kbps < a141.kbps, "m4a: 139 < 140 < 141");
    check(a249.kbps < a250.kbps && a250.kbps < a251.kbps, "opus: 249 < 250 < 251");

    // What a file joined from these should be called.
    check(itagInfo(137, i) && std::string(i.ext) == "mp4", "137 is mp4");
    check(itagInfo(248, i) && std::string(i.ext) == "webm", "248 is webm");
    check(itagInfo(140, i) && std::string(i.ext) == "m4a", "140 is m4a");
    check(itagInfo(251, i) && std::string(i.ext) == "webm", "251 is webm");

    // A number nobody knows: no guesses.
    check(!itagInfo(0, i), "0 isn't a stream number");
    check(!itagInfo(-1, i), "a negative number isn't one either");
    check(!itagInfo(99999, i), "an unheard-of number is left alone");
    check(!itagHasVideo(99999) && !itagHasAudio(99999), "an unknown number claims nothing");
    check(!itagVideoOnly(99999) && !itagAudioOnly(99999), "and is neither kind");

    // Nothing is listed twice, and nothing claims to be neither picture nor sound.
    std::set<int> seen;
    int listed = 0;
    for (int n = 0; n <= 1000; n++) {
        if (!itagInfo(n, i)) continue;
        listed++;
        check(seen.insert(n).second, "itag " + std::to_string(n) + " appears once");
        check(itagHasVideo(n) || itagHasAudio(n), "itag " + std::to_string(n) + " carries something");
        check(i.height >= 0 && i.height <= 4320, "itag " + std::to_string(n) + " has a sane height");
        check(!itagHasVideo(n) || i.height > 0, "a picture stream has a height");
        check(!itagAudioOnly(n) || i.kbps > 0, "a sound-only stream says how good it is");
    }
    check(listed >= 40, "the table has the well-known numbers in it");

    printf("%d/%d passed (%d stream numbers listed)\n", total - fails, total, listed);
    return fails ? 1 : 0;
}
