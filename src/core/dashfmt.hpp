// The number inside a DASH segment template, printed the way the manifest asks.
//
// A template looks like "chunk-$Number%05d$.m4s", and the "%05d" comes out of the site's own manifest. It must
// never reach snprintf as a format string: "$Number%n$" would hand a stranger's text to printf and let it write
// into DDM's memory, and "$Number%s$" would read the number as a pointer. DASH (ISO/IEC 23009-1) allows nothing
// but %0<width>d there, so the width is read out here by hand and anything else prints as a plain number.
//
// No Windows in it, so tests/pagechecktest.cpp exercises it on any machine.
#pragma once
#include <cstdint>
#include <string>

namespace ddm {
namespace streams {

inline std::string dashNumber(int64_t v, const std::string& fmt) {
    int width = 0;
    if (fmt.size() >= 2 && fmt[0] == '%' && fmt.back() == 'd') {
        size_t k = 1;
        while (k + 1 < fmt.size() && fmt[k] == '0') k++;
        std::string digits;
        while (k + 1 < fmt.size() && fmt[k] >= '0' && fmt[k] <= '9') digits += fmt[k++];
        if (k + 1 == fmt.size() && digits.size() <= 2) width = atoi(digits.c_str());   // at most 99 wide
    }
    std::string s = std::to_string(v);
    if (width > 0 && s[0] != '-' && static_cast<int>(s.size()) < width) s.insert(0, width - s.size(), '0');
    return s;
}

} // namespace streams
} // namespace ddm
