#pragma once

#include <cmath>

namespace roadmap::detail {

inline bool validEffortDays(double days) {
    return std::isfinite(days) && days > 0 && std::fmod(days, 0.5) == 0;
}

}  // namespace roadmap::detail
