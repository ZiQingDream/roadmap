#pragma once

#include "graphview.hpp"
#include "project.hpp"

struct CanvasFile {
    enum class SaveMode { Save, SaveAs };

    using ListFolds = QHash<QString, QSet<QString>>;

    std::unique_ptr<Project> project;
    QHash<QString, GraphView::Camera> cameras;
    ListFolds listFolds;

    static CanvasFile open(const QString &path, QString *error);
    static bool save(const QString &path, const Project &project,
                     const QHash<QString, GraphView::Camera> &cameras, QString *error,
                     SaveMode mode = SaveMode::Save, const ListFolds &listFolds = {});
};
