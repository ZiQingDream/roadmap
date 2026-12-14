#pragma once

#include <QJsonObject>
#include <QKeySequence>
#include <QMap>
#include <QVector>
#include <array>

namespace Shortcuts {
enum Scope { Canvas = 1, List = 2, Gantt = 4, Empty = 8, Everywhere = 15 };
using Pair = std::array<QString, 2>;
struct Command {
    QString id, name;
    Pair defaults;
    int scope = Everywhere;
};
struct Conflict {
    QString first, second, key;
    int scope;
};
struct Bindings {
    QMap<QString, Pair> keys;
    QVector<Conflict> conflicts;
    QStringList suspended;
    QString label(const QString &id) const;
    QString hint(const QString &id, const QString &text) const;
};
const QVector<Command> &catalog();
QString name(const QString &id);
QString portable(const QKeySequence &sequence);
bool valid(const QKeySequence &sequence);
Bindings resolve(const QJsonObject &custom, bool recover = false, const QVector<Command> &commands = catalog());
void assign(QJsonObject &custom, const QString &id, const Pair &keys);
void transfer(QJsonObject &custom, const QString &id);
}
