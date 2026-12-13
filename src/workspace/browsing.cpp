#include "browsing.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace roadmap::detail {

bool validPoint(const QPointF &point) {
    // Reserve integer scroll range for the zoomed extents of a canvas.
    constexpr double limit = std::numeric_limits<int>::max() / 4.0;
    return std::abs(point.x()) <= limit && std::abs(point.y()) <= limit;
}

bool validScale(double scale) {
    return scale >= 1.0 / std::numeric_limits<int>::max() && scale <= 2.4;
}

void Browsing::forgetSelection(const QString &canvas, const QString &id) {
    auto it = selections.find(canvas);
    if (it == selections.end() || !it->ids.remove(id)) return;
    if (it->ids.isEmpty()) selections.erase(it);
    else if (it->primary == id) it->primary = *std::min_element(it->ids.cbegin(), it->ids.cend());
}

}  // namespace roadmap::detail
