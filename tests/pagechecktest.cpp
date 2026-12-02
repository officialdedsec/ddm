// The guards that stop a web page being saved as somebody's file, and the rule that decides how often a new
// version is announced. Plain C++ with no Windows in it, so it runs anywhere:
//     g++ -std=c++17 -o pagechecktest tests/pagechecktest.cpp && ./pagechecktest
#include "../src/core/dashfmt.hpp"
#include "../src/core/pagecheck.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace ddm::pagecheck;

static int failed = 0, passed = 0;

static void ok(bool cond, const std::string& what) {
    if (cond) { passed++; return; }
    failed++;
    printf("FAIL  %s\n", what.c_str());
}

// ---------------------------------------------------------------- is it a page?
static void htmlTests() {
    struct { const char* body; bool page; const char* what; } cases[] = {
        {"<!DOCTYPE html><html><head><title>Sign in</title>", true, "a plain page"},
        {"\xEF\xBB\xBF<!doctype HTML>", true, "a page behind a byte-order mark"},
        {"\n\n   <html lang=\"en\">", true, "a page behind blank lines"},
        {"<HTML>", true, "shouting tags"},
        {"<meta charset=utf-8><html>", true, "a meta tag first"},
        {"<script>window.location=", true, "a page that is only a redirect"},
        {"\x1a\x45\xdf\xa3 matroska", false, "a video file"},
        {"PK\x03\x04", false, "a zip"},
        {"%PDF-1.7", false, "a pdf"},
        {"\x00\x00\x00\x18" "ftypmp42", false, "an mp4"},
        {"", false, "nothing at all"},
        {"   ", false, "only spaces"},
        {"The word <html> appears far later on, well past the first couple of hundred characters of this file, "
         "which is a perfectly ordinary text file and must not be mistaken for a web page. Padding padding "
         "padding padding padding padding padding padding padding padding padding padding padding padding "
         "padding padding padding padding padding padding padding padding padding <html>", false,
         "a text file that merely mentions html"},
    };
    for (auto& c : cases) {
        size_t n = std::string(c.body).size();
        if (std::string(c.body) == std::string("\x00\x00\x00\x18" "ftypmp42", 12)) n = 12;
        ok(looksLikeHtml(c.body, n ? n : std::string(c.body).size()) == c.page, std::string("looksLikeHtml: ") + c.what);
    }
    // a real mp4 header starts with a zero byte
    const char mp4[] = {0, 0, 0, 0x18, 'f', 't', 'y', 'p', 'm', 'p', '4', '2'};
    ok(!looksLikeHtml(mp4, sizeof mp4), "looksLikeHtml: an mp4 beginning with a zero byte");
}

// ---------------------------------------------------------------- what is Drive saying?
static void driveTests() {
    ok(!driveRefusal("<html><body><form id=\"download-form\" action=\"https://drive.usercontent.google.com/download\">"
                     "<input type=\"hidden\" name=\"confirm\" value=\"t\"></form>"
                     "Google Drive can't scan this file for viruses.</body></html>").empty() == false,
       "the ordinary virus-scan confirm form is not a refusal");

    ok(driveRefusal("<p>Sorry, you can't view or download this file at this time.</p>"
                    "<p>Too many users have viewed or downloaded this file recently.</p>").find("daily download limit") != std::string::npos,
       "the quota page is reported as the daily limit");
    ok(driveRefusal("<title>Meeting notes</title><div>You need access</div><div>Request access or switch to an account"
                    " with access.</div>").find("isn't shared with everyone") != std::string::npos,
       "the no-permission page is reported");
    ok(driveRefusal("<meta http-equiv=refresh content=\"0;url=https://accounts.google.com/ServiceLogin?passive=true\">")
           .find("signed in") != std::string::npos,
       "the sign-in redirect is reported");
    ok(driveRefusal("<p>Sorry, the file you have requested does not exist.</p><p>Item not found</p>")
           .find("no longer exists") != std::string::npos,
       "the deleted-file page is reported");
    ok(driveRefusal("DOWNLOAD QUOTA exceeded for this file").find("daily download limit") != std::string::npos,
       "the wording is matched whatever its case");
    ok(driveRefusal("<html><body>Here is your file</body></html>").empty(),
       "an ordinary page is not treated as a refusal");
    ok(driveRefusal("").empty(), "nothing at all is not a refusal");
}

// ---------------------------------------------------------------- how often a new version is announced
// The rule in App::offerUpdate: a version is announced at most three times, and never twice in one day. A
// check the person asks for themselves always answers.
struct Mark { std::string version; int shown = 0; long long day = -1; };

static bool wouldShow(Mark& m, const std::string& version, long long day, bool manual) {
    bool same = m.version == version;
    int shown = same ? m.shown : 0;
    long long last = same ? m.day : -1;
    if (!manual) {
        if (shown >= 3) return false;
        if (last == day) return false;
    }
    if (!manual) { m.version = version; m.shown = shown + 1; m.day = day; }
    return true;
}

static void updateTests() {
    {   // a new version: announced on three different days, then left alone
        Mark m;
        int said = 0;
        for (long long day = 0; day < 10; day++)
            for (int startsToday = 0; startsToday < 4; startsToday++)      // DDM opened several times a day
                if (wouldShow(m, "4.4.0", day, false)) said++;
        ok(said == 3, "a version is announced three times, not once per start (got " + std::to_string(said) + ")");
    }
    {   // never twice in one day, however often DDM starts
        Mark m;
        int said = 0;
        for (int i = 0; i < 20; i++) if (wouldShow(m, "4.4.0", 5, false)) said++;
        ok(said == 1, "a version is announced once a day at most (got " + std::to_string(said) + ")");
    }
    {   // the count starts again for the next version
        Mark m;
        for (long long d = 0; d < 5; d++) wouldShow(m, "4.4.0", d, false);
        ok(m.shown == 3 && m.version == "4.4.0", "the older version stopped at three");
        ok(wouldShow(m, "4.5.0", 5, false), "a newer version is announced even so");
        ok(m.shown == 1 && m.version == "4.5.0", "and its own count starts at one");
    }
    {   // a check the person asks for always answers, and doesn't use up the three
        Mark m;
        for (long long d = 0; d < 5; d++) wouldShow(m, "4.4.0", d, false);
        ok(wouldShow(m, "4.4.0", 9, true), "a check the person asks for still answers");
        ok(m.shown == 3, "and it doesn't count towards the three");
    }
}

// ---------------------------------------------------------------- the number in a DASH segment template
// The width comes out of the site's manifest and must never be run as a printf format.
static void dashTests() {
    using ddm::streams::dashNumber;
    struct { int64_t v; const char* fmt; const char* want; const char* what; } cases[] = {
        {7, "%d", "7", "a plain number"},
        {7, "%05d", "00007", "padded to five"},
        {123456, "%05d", "123456", "a number wider than the padding is left alone"},
        {7, "%5d", "00007", "a width without the zero still pads (DASH pads with zeros)"},
        {0, "%03d", "000", "zero pads like any other number"},
        {1733000000000, "%d", "1733000000000", "a timestamp, which needs 64 bits"},
        {7, "%0d", "7", "a zero with no width"},
        {7, "", "7", "no format at all"},
        // what a hostile manifest might try
        {7, "%n", "7", "%n is not a format DDM will run"},
        {7, "%s", "7", "%s is not a format DDM will run"},
        {7, "%99999999999d", "7", "an absurd width is refused, not allocated"},
        {7, "%999d", "7", "a width over two digits is refused"},
        {7, "%05d%n", "7", "a second directive tacked on is refused"},
        {7, "%-5d", "7", "left-alignment is not DASH, so it is not applied"},
        {7, "%05x", "7", "a format that isn't decimal is refused"},
        {7, "%%d", "7", "a doubled percent is refused"},
    };
    for (auto& c : cases)
        ok(dashNumber(c.v, c.fmt) == c.want,
           std::string("dashNumber: ") + c.what + " (got \"" + dashNumber(c.v, c.fmt) + "\")");
}

int main() {
    htmlTests();
    driveTests();
    dashTests();
    updateTests();
    printf("%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
