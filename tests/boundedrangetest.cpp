// Which sites must be asked for a named stretch rather than "everything from here on".
// Native, no Windows: g++ -std=c++17 -I src -o boundedrangetest tests/boundedrangetest.cpp && ./boundedrangetest
#include "../src/core/boundedrange.hpp"
#include <cstdio>
#include <string>

using namespace ddm;

static int fails = 0, total = 0;
static void is(const std::string& site, const std::string& host, bool want, const std::string& what) {
    total++;
    bool got = wantsBoundedRange(site, host);
    if (got == want) return;
    fails++;
    printf("FAIL %-56s got %d want %d\n", what.c_str(), (int)got, (int)want);
}

int main() {
    // The reported case, exactly as it reaches the downloader: the page says bilibili, the file is on an
    // Akamai mirror whose name says nothing about Bilibili at all.
    is("bilibili.com", "upos-hz-mirrorakam.akamaized.net", true, "bilibili page, Akamai mirror");
    is("bilibili.com", "upos-sz-mirror08c.bilivideo.com", true, "bilibili page, its own host");
    is("b23.tv", "upos-hz-mirrorakam.akamaized.net", true, "a short b23.tv link");
    is("bilibili.tv", "upos-sz-mirrorali.bilivideo.com", true, "the international site");

    // A download that has lost its page is recognised by the host alone.
    is("", "upos-sz-mirror08c.bilivideo.com", true, "no page, bilivideo.com host");
    is("", "cn-hk-eq-01.bilivideo.cn", true, "no page, bilivideo.cn host");
    is("", "i0.hdslb.com", true, "no page, hdslb.com host");

    // Case is not to be trusted from either side.
    is("BiliBili.com", "UPOS-HZ-MIRRORAKAM.AKAMAIZED.NET", true, "shouty page and host");
    is("", "UPOS-SZ.BILIVIDEO.COM", true, "a shouty host on its own");

    // Everywhere else is untouched: an open-ended range is how downloads normally start, and this must not
    // quietly change that for the rest of the web.
    is("youtube.com", "rr3---sn-4g5e6nez.googlevideo.com", false, "YouTube");
    is("example.com", "cdn.example.com", false, "an ordinary site");
    is("", "", false, "nothing at all");
    is("", "example.com", false, "a host with no page");
    is("github.com", "objects.githubusercontent.com", false, "GitHub releases");
    is("vimeo.com", "vod-progressive.akamaized.net", false, "another site on the same Akamai network");
    is("dailymotion.com", "proxy-001.dc3.dailymotion.com", false, "Dailymotion");

    // Names that merely look like Bilibili's must not be caught.
    is("notbilibili.com", "x.example.com", false, "a site whose name ends in bilibili.com");
    is("bilibili.com.evil.test", "x.example.com", false, "a look-alike site");
    is("", "bilivideo.com.evil.test", false, "a look-alike host");
    is("", "notbilivideo.com", false, "a host ending in bilivideo.com without the dot");
    is("", "hdslb.com.attacker.test", false, "a look-alike hdslb host");

    // The page decides even when the file's host is unknown, and the host decides even when the page is odd.
    is("bilibili.com", "something-new-we-have-not-seen.example", true, "a host Bilibili has not used before");
    is("someblog.example", "upos-sz-mirror08c.bilivideo.com", true, "a bilibili file embedded elsewhere");

    printf("%d/%d passed\n", total - fails, total);
    return fails ? 1 : 0;
}
