// Which country a server's address is in, worked out on this PC and nowhere else.
//
// DDM carries the table inside DDM.exe (res/geoip.bin, built by tools/make_geoip.py from the public-domain
// `server-country` data set). Nothing is looked up over the network, so no one learns which addresses you
// connect to or what you download - and it keeps working with no connection at all.
#pragma once
#include <string>

namespace ddm {
namespace geoip {

struct Place {
    std::string code;   // "JP", or "" when the table doesn't say
    std::string name;   // "Japan", or ""
    bool known() const { return !code.empty(); }
};

// The country for a numeric address as curl reports it ("203.0.113.7", "2400:cb00::1"). The first call loads
// the table (about 50 ms and 2 MB), so prefer calling it off the UI thread, or call preload() first.
Place of(const std::string& ip);

bool ready();     // the table is in memory already
void preload();   // load it in the background, so the first download window has the answer at once

} // namespace geoip
} // namespace ddm
