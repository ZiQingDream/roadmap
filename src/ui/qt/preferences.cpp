#include "preferences.hpp"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QLockFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

namespace {
constexpr int version = 1;
struct FileState {
    QJsonObject data;
    QByteArray original;
    QString error;
    bool damaged = false;
    bool newer = false;
};

FileState readFile(const QString &path) {
    FileState state;
    QFile file(path);
    if (path.isEmpty() || !file.exists()) return state;
    if (!file.open(QIODevice::ReadOnly)) {
        state.error = QStringLiteral("无法读取工作台偏好。%1").arg(file.errorString());
        return state;
    }
    state.original = file.readAll();
    if (file.error() != QFile::NoError) {
        state.error = file.errorString();
        return state;
    }
    const auto json = QJsonDocument::fromJson(state.original);
    const auto data = json.object();
    state.newer = data.value("version").toDouble() > version;
    if (state.newer)
        state.error = QStringLiteral("偏好文件来自更高版本。已使用默认设置并暂停写入。");
    else if (!json.isObject() || data.value("version").toInt() != version)
        state.damaged = true;
    else state.data = data;
    return state;
}

Preferences decode(const QJsonObject &data) {
    Preferences result;
    result.maxDepth = qMax(0, data.value("maxTaskDepth").toInt());
    const int scale = data.value("scale").toInt();
    if (scale == 90 || scale == 110 || scale == 125) result.scale = scale;
    result.font = data.value("font").toString();
    result.dark = data.value("dark").toBool();
    result.shortcuts = data.value("shortcuts").toObject();
    result.rememberWindow = data.value("rememberWindow").toBool(true);
    result.rememberDocks = data.value("rememberDocks").toBool(true);
    result.windowGeneration = data.value("windowGeneration").toString();
    result.dockGeneration = data.value("dockGeneration").toString();
    if (result.rememberWindow)
        result.geometry = QByteArray::fromBase64(data.value("geometry").toString().toLatin1());
    if (result.rememberDocks) {
        auto docks = data.value("docks").toObject();
        for (int page = 0; page < 3; ++page) {
            auto bytes = QByteArray::fromBase64(docks.value(QString::number(page)).toString().toLatin1());
            if (!bytes.isEmpty()) result.docks.insert(page, bytes);
        }
    }
    return result;
}

void setMemory(QJsonObject &data, const QString &key, const QString &generation, const QString &layout, bool enabled) {
    if (data.value(key).toBool(true) == enabled) return;
    data[key] = enabled;
    // A durable generation distinguishes "off, then on again" from "always on".
    data[generation] = QUuid::createUuid().toString();
    data.remove(layout);
}
}

QString PreferenceStore::defaultPath() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
        .filePath(QStringLiteral("roadmap-workbench/preferences.json"));
}

Preferences PreferenceStore::load() const {
    auto state = readFile(path_);
    auto prefs = decode(state.data);
    prefs.protectedFile = state.damaged || !state.error.isEmpty();
    prefs.warning = state.damaged ? QStringLiteral("偏好文件已损坏。使用默认设置，主动保存时将先备份原件。") : state.error;
    return prefs;
}

QString PreferenceStore::update(bool automatic, const std::function<QString(QJsonObject &)> &merge) const {
    if (!QDir().mkpath(QFileInfo(path_).absolutePath())) return QStringLiteral("无法建立偏好目录。");
    QLockFile lock(path_ + ".lock");
    if (!lock.tryLock(1500)) return QStringLiteral("无法锁定偏好文件，请检查目录权限或稍后重试。");
    const auto state = readFile(path_);
    if (automatic && (state.newer || state.damaged)) return {};
    if (!state.error.isEmpty()) return state.error;
    auto data = state.data;
    if (auto error = merge(data); !error.isEmpty()) return error;
    if (data == state.data && !state.damaged) return {};
    data["version"] = version;
    if (QFileInfo::exists(path_) && !(QFile::permissions(path_) & (QFile::WriteOwner | QFile::WriteGroup | QFile::WriteOther)))
        return QStringLiteral("偏好文件为只读，请检查文件权限。");
    if (state.damaged) {
        const auto folder = path_ + ".backups";
        QFile backup(folder + "/" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".bak");
        if (!QDir().mkpath(folder) || !backup.open(QIODevice::WriteOnly | QIODevice::NewOnly) ||
            backup.write(state.original) != state.original.size() || !backup.flush())
            return QStringLiteral("无法备份损坏的偏好文件，已保留原件。");
    }
    QSaveFile file(path_);
    const auto bytes = QJsonDocument(data).toJson();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        return QStringLiteral("无法保存工作台偏好。%1").arg(file.errorString());
    return {};
}

QString PreferenceStore::save(const Preferences &base, const Preferences &draft, Preferences &saved,
                              const Validate &validate) const {
    if (path_.isEmpty()) {
        if (validate) {
            auto error = validate(draft.shortcuts, base.shortcuts);
            if (!error.isEmpty()) return error;
        }
        saved = draft;
        return {};
    }
    Preferences candidate;
    auto error = update(false, [&](QJsonObject &data) -> QString {
        if (draft.dark != base.dark) data["dark"] = draft.dark;
        if (draft.scale != base.scale) data["scale"] = draft.scale;
        if (draft.font != base.font) data["font"] = draft.font;
        if (draft.maxDepth != base.maxDepth) data["maxTaskDepth"] = draft.maxDepth;
        if (draft.rememberWindow != base.rememberWindow)
            setMemory(data, "rememberWindow", "windowGeneration", "geometry", draft.rememberWindow);
        if (draft.rememberDocks != base.rememberDocks)
            setMemory(data, "rememberDocks", "dockGeneration", "docks", draft.rememberDocks);
        const auto latest = data.value("shortcuts").toObject();
        auto keys = latest;
        if (base.shortcuts != draft.shortcuts) {
            for (const auto &id : base.shortcuts.keys())
                if (!draft.shortcuts.contains(id)) keys.remove(id);
            for (auto it = draft.shortcuts.begin(); it != draft.shortcuts.end(); ++it)
                if (it.value() != base.shortcuts.value(it.key())) keys[it.key()] = it.value();
            data["shortcuts"] = keys;
        }
        candidate = decode(data);
        return validate ? validate(keys, latest) : QString();
    });
    if (error.isEmpty()) saved = candidate;
    return error;
}

QString PreferenceStore::saveLayout(const Preferences &base, const QByteArray &geometry,
                                    const QMap<int, QByteArray> &changed) const {
    if (path_.isEmpty() || base.protectedFile || (geometry.isEmpty() && changed.isEmpty())) return {};
    return update(true, [&](QJsonObject &data) -> QString {
        const auto latest = decode(data);
        if (!geometry.isEmpty() && latest.rememberWindow && base.rememberWindow &&
            base.windowGeneration == latest.windowGeneration)
            data["geometry"] = QString::fromLatin1(geometry.toBase64());
        if (!changed.isEmpty() && latest.rememberDocks && base.rememberDocks &&
            base.dockGeneration == latest.dockGeneration) {
            auto docks = data.value("docks").toObject();
            for (auto it = changed.cbegin(); it != changed.cend(); ++it)
                docks[QString::number(it.key())] = QString::fromLatin1(it.value().toBase64());
            data["docks"] = docks;
        }
        return {};
    });
}
