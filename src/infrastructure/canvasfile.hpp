#pragma once

#include "repository.hpp"

#include <QJsonObject>

struct CanvasFile : roadmap::detail::ProjectDocument {
    enum class SaveMode { Save, SaveAs };

    using Camera = roadmap::detail::CanvasCamera;

    using Document = roadmap::detail::ProjectDocument;
    static QJsonObject encodeProject(const Document &document);
    static std::unique_ptr<Project> decodeProject(const QJsonObject &json, roadmap::detail::Layout &layout,
                                                  QString *error);
    static QByteArray encodeDocument(const Document &document);
    static CanvasFile decodeDocument(const QByteArray &bytes, QString *error, std::string *reason = nullptr);
    static CanvasFile open(const QString &path, QString *error, std::string *reason = nullptr);
    static bool save(const QString &path, const Document &document, QString *error, SaveMode mode);
};
