#pragma once

#include "repository.hpp"

#include <QJsonObject>

struct CanvasFile : roadmap::detail::ProjectDocument {
    enum class SaveMode { Save, SaveAs };

    using Camera = roadmap::detail::CanvasCamera;

    static QJsonObject encodeProject(const Project &project);
    static std::unique_ptr<Project> decodeProject(const QJsonObject &json, QString *error);
    static QByteArray encodeDocument(const Project &project, const QHash<QString, Camera> &cameras,
                                     const Project::ListFolds &listFolds);
    static CanvasFile decodeDocument(const QByteArray &bytes, QString *error, std::string *reason = nullptr);
    static CanvasFile open(const QString &path, QString *error, std::string *reason = nullptr);
    static bool save(const QString &path, const Project &project,
                     const QHash<QString, Camera> &cameras, QString *error,
                     SaveMode mode = SaveMode::Save, const Project::ListFolds &listFolds = {});
};
