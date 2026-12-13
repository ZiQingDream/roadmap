#include "layout.hpp"

#include <QSet>
#include <cmath>

namespace roadmap::detail {

QPointF Layout::position(const QString &canvas, const QString &id) const {
    const auto saved = positions_.constFind(id);
    if (saved != positions_.cend()) return saved.value();
    return samplePosition(canvas, id).value_or(QPointF(48, 160));
}

QPointF Layout::freePosition(const QString &canvas, const QVector<QString> &siblings) const {
    // Mark the grid origins near existing cards, including manually dragged cards
    // off the grid, then choose the first free spot in row order.
    constexpr int columns = 5, dx = 240, dy = 160;
    constexpr int left = 48, top = 72;
    QSet<QPair<int, int>> occupied;
    for (const auto &id : siblings) {
        const auto p = position(canvas, id);
        const int x = int(std::floor((p.x() - left) / dx));
        const int y = int(std::floor((p.y() - top) / dy));
        for (int i = x; i <= x + 1; ++i)
            for (int j = y; j <= y + 1; ++j)
                if (std::abs(p.x() - (left + i * dx)) < 220 && std::abs(p.y() - (top + j * dy)) < 145)
                    occupied.insert({i, j});
    }
    for (int row = 0; ; ++row)
        for (int col = 0; col < columns; ++col)
            if (!occupied.contains({col, row})) return QPointF(left + col * dx, top + row * dy);
}

std::optional<QPointF> Layout::samplePosition(const QString &scope, const QString &id) {
    static const QHash<QString, QPointF> release = {
        {QStringLiteral("M-RELEASE"), {325, 122}},
        {QStringLiteral("T-LAUNCH"), {573, 269}}, {QStringLiteral("M-SIGN"), {561, 431}},
        {QStringLiteral("T-PACK"), {57, 180}},
    };
    static const QHash<QString, QPointF> pack = {
        {QStringLiteral("T-CHECK"), {57, 135}}, {QStringLiteral("T-ROLL"), {320, 135}},
        {QStringLiteral("T-NOTE"), {583, 135}},
    };
    static const QHash<QString, QPointF> platform = {
        {QStringLiteral("T-MATERIAL"), {56, 192}}, {QStringLiteral("T-SEC"), {309, 181}},
    };
    const auto *positions = scope == QLatin1String("release") ? &release
                            : scope == QLatin1String("T-PACK") ? &pack
                            : scope == QLatin1String("platform") ? &platform : nullptr;
    if (!positions) return std::nullopt;
    const auto position = positions->constFind(id);
    return position == positions->cend() ? std::optional<QPointF>() : std::optional<QPointF>(position.value());
}

}  // namespace roadmap::detail
