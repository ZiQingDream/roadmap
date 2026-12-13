#pragma once

#include <QHash>
#include <QPointF>
#include <QSet>
#include <QString>

namespace roadmap::detail {

bool validPoint(const QPointF &point);
bool validScale(double scale);

using ListFolds = QHash<QString, QSet<QString>>;

struct Browsing {
    struct Selection {
        QString primary;
        QSet<QString> ids;
    };
    QString activePlan;
    QHash<QString, QString> lastCanvas;
    QHash<QString, Selection> selections;

    void forgetSelection(const QString &canvas, const QString &id);
};

}  // namespace roadmap::detail
