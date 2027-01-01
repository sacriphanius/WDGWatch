#pragma once
#include <sstream>
#include <string>
#include <vector>

namespace rf_capture {

inline std::string rawLines(const std::vector<int> &durations) {
    std::ostringstream out;
    size_t count = 0;
    for (int duration : durations) {
        if (!duration) continue;
        if (count % 512 == 0) {
            if (count) out << '\n';
            out << "RAW_Data:";
        }
        out << ' ' << duration;
        ++count;
    }
    if (count) out << '\n';
    return out.str();
}
}
