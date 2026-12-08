// What YouTube's stream numbers mean.
//
// Every YouTube stream address carries an "itag": the number of the exact shape that stream is in — its size, how
// many pictures a second, and which codecs. Normally YouTube tells DDM all of that itself. When it won't, and DDM
// falls back to what the browser on this PC is already playing, the number in the address is all there is to go
// on, so the well-known ones are written down here. Anything not listed still downloads; it is simply shown by
// its number rather than by a name.
//
// A pure header with no Windows in it, so it can be tested on its own.
#pragma once
#include <string>

namespace ddm {
namespace youtube {

struct ItagInfo {
    int height = 0;            // 0 = sound only
    int fps = 0;               // 0 = the usual (24-30)
    const char* vcodec = "none";
    const char* acodec = "none";
    const char* ext = "mp4";
    int kbps = 0;              // sound only: roughly what it runs at
};

// true = this number is one of the well-known ones, and "out" now describes it.
inline bool itagInfo(int itag, ItagInfo& out) {
    struct Row { int itag, height, fps; const char* v; const char* a; const char* ext; int kbps; };
    static const Row rows[] = {
        // picture only, H.264 — what plays everywhere
        {160, 144, 0, "avc1", "none", "mp4", 0},  {133, 240, 0, "avc1", "none", "mp4", 0},
        {134, 360, 0, "avc1", "none", "mp4", 0},  {135, 480, 0, "avc1", "none", "mp4", 0},
        {136, 720, 0, "avc1", "none", "mp4", 0},  {137, 1080, 0, "avc1", "none", "mp4", 0},
        {264, 1440, 0, "avc1", "none", "mp4", 0}, {266, 2160, 0, "avc1", "none", "mp4", 0},
        {298, 720, 60, "avc1", "none", "mp4", 0}, {299, 1080, 60, "avc1", "none", "mp4", 0},
        // picture only, VP9 — smaller for the same quality
        {278, 144, 0, "vp9", "none", "webm", 0},  {242, 240, 0, "vp9", "none", "webm", 0},
        {243, 360, 0, "vp9", "none", "webm", 0},  {244, 480, 0, "vp9", "none", "webm", 0},
        {247, 720, 0, "vp9", "none", "webm", 0},  {248, 1080, 0, "vp9", "none", "webm", 0},
        {271, 1440, 0, "vp9", "none", "webm", 0}, {313, 2160, 0, "vp9", "none", "webm", 0},
        {302, 720, 60, "vp9", "none", "webm", 0}, {303, 1080, 60, "vp9", "none", "webm", 0},
        {308, 1440, 60, "vp9", "none", "webm", 0},{315, 2160, 60, "vp9", "none", "webm", 0},
        // picture only, VP9 with brighter colour (HDR)
        {330, 144, 60, "vp9", "none", "webm", 0}, {331, 240, 60, "vp9", "none", "webm", 0},
        {332, 360, 60, "vp9", "none", "webm", 0}, {333, 480, 60, "vp9", "none", "webm", 0},
        {334, 720, 60, "vp9", "none", "webm", 0}, {335, 1080, 60, "vp9", "none", "webm", 0},
        {336, 1440, 60, "vp9", "none", "webm", 0},{337, 2160, 60, "vp9", "none", "webm", 0},
        // picture only, AV1 — smaller again, newer players only
        {394, 144, 0, "av01", "none", "mp4", 0},  {395, 240, 0, "av01", "none", "mp4", 0},
        {396, 360, 0, "av01", "none", "mp4", 0},  {397, 480, 0, "av01", "none", "mp4", 0},
        {398, 720, 0, "av01", "none", "mp4", 0},  {399, 1080, 0, "av01", "none", "mp4", 0},
        {400, 1440, 0, "av01", "none", "mp4", 0}, {401, 2160, 0, "av01", "none", "mp4", 0},
        // sound only
        {139, 0, 0, "none", "mp4a", "m4a", 48},   {140, 0, 0, "none", "mp4a", "m4a", 128},
        {141, 0, 0, "none", "mp4a", "m4a", 256},  {171, 0, 0, "none", "vorbis", "webm", 128},
        {249, 0, 0, "none", "opus", "webm", 50},  {250, 0, 0, "none", "opus", "webm", 70},
        {251, 0, 0, "none", "opus", "webm", 160},
        // picture and sound together in one file — the old way, still served for small sizes
        {17, 144, 0, "mp4v", "mp4a", "3gp", 24},  {18, 360, 0, "avc1", "mp4a", "mp4", 96},
        {22, 720, 0, "avc1", "mp4a", "mp4", 192}, {43, 360, 0, "vp8", "vorbis", "webm", 128},
    };
    for (const Row& r : rows) {
        if (r.itag != itag) continue;
        out.height = r.height;
        out.fps = r.fps;
        out.vcodec = r.v;
        out.acodec = r.a;
        out.ext = r.ext;
        out.kbps = r.kbps;
        return true;
    }
    return false;
}

// true = this stream carries a picture (on its own, or together with sound).
inline bool itagHasVideo(int itag) {
    ItagInfo i;
    return itagInfo(itag, i) && std::string(i.vcodec) != "none";
}

// true = this stream carries sound (on its own, or together with a picture).
inline bool itagHasAudio(int itag) {
    ItagInfo i;
    return itagInfo(itag, i) && std::string(i.acodec) != "none";
}

// true = sound with no picture, which is what a picture-only stream has to be joined with.
inline bool itagAudioOnly(int itag) { return itagHasAudio(itag) && !itagHasVideo(itag); }

// true = a picture with no sound.
inline bool itagVideoOnly(int itag) { return itagHasVideo(itag) && !itagHasAudio(itag); }

} // namespace youtube
} // namespace ddm
