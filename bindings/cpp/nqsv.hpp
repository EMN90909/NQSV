#pragma once
#include "../c/nqsv.h"
#include <string>
#include <vector>

namespace nqsv {
inline bool validate(const std::string& s, size_t& rows, size_t& cols) {
    return nqsv_validate(reinterpret_cast<const uint8_t*>(s.data()), s.size(), &rows, &cols) == 0;
}
inline std::string to_csv(const std::string& s) {
    std::string out(s.size() * 2 + 16, '\0');
    size_t n = 0;
    if (nqsv_to_csv(reinterpret_cast<const uint8_t*>(s.data()), s.size(),
                    reinterpret_cast<uint8_t*>(out.data()), out.size(), &n) != 0) return {};
    out.resize(n);
    return out;
}
}
