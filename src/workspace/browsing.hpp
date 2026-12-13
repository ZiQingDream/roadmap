#pragma once

#include <QHash>
#include <QPointF>
#include <QSet>
#include <QString>

namespace roadmap::detail {

bool validPoint(const QPointF &point);
bool validScale(double scale);

struct Browsing {
    struct Selection {
        QString primary;
        QSet<QString> ids;
    };
    QString activePlan;
    QHash<QString, QString> lastCanvas;
    QHash<QString, Selection> selections;

    QString canvas() const { return lastCanvas.value(activePlan, activePlan); }
    void forgetSelection(const QString &canvas, const QString &id);
};

}  // namespace roadmap::detail
