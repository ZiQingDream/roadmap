#pragma once

#include <QJsonObject>
#include <QMap>
#include <functional>

struct Preferences {
    int maxDepth = 0; // No limit
    int scale = 100;
    QString font;
    bool dark = false;
    bool rememberWindow = true;
    bool rememberDocks = true;
    QJsonObject shortcuts; // Absent = platform defaults. Two empty strings = explicitly unbound.
    QString windowGeneration, dockGeneration;
    QByteArray geometry;
    QMap<int, QByteArray> docks;

    QString warning;
    bool protectedFile = false;
};

class PreferenceStore {
public:
    // An empty path keeps embedded/test windows and CLI captures entirely in memory.
    explicit PreferenceStore(QString path = {}) : path_(std::move(path)) {}
    static QString defaultPath();
    Preferences load() const;
    using Validate = std::function<QString(const QJsonObject &, const QJsonObject &)>;
    // On failure the caller keeps both base and draft. Validation runs under the file lock.
    QString save(const Preferences &base, const Preferences &draft, Preferences &saved,
                 const Validate &validate = {}) const;
    QString saveLayout(const Preferences &base, const QByteArray &geometry,
                       const QMap<int, QByteArray> &changed) const;
private:
    QString path_;
    QString update(bool automatic, const std::function<QString(QJsonObject &)> &merge) const;
};
