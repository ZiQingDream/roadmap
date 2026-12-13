#pragma once

#include <QHash>
#include <QPointF>
#include <QVector>
#include <QString>
#include <optional>

namespace roadmap::detail {

// A task keeps exactly one position relative to its containing canvas.
class Layout {
public:
    void clear() { positions_.clear(); }
    void forget(const QString &id) { positions_.remove(id); }
    void place(const QString &id, const QPointF &point) { positions_.insert(id, point); }
    QPointF position(const QString &canvas, const QString &id) const;
    QPointF freePosition(const QString &canvas, const QVector<QString> &siblings) const;
    static std::optional<QPointF> samplePosition(const QString &canvas, const QString &id);

private:
    QHash<QString, QPointF> positions_;
};

}  // namespace roadmap::detail
