#pragma once

#include "graphview.hpp"
#include "project.hpp"

struct CanvasFile {
    std::unique_ptr<Project> project;
    QHash<QString, GraphView::Camera> cameras;

    static CanvasFile open(const QString &path, QString *error);
    static bool save(const QString &path, const Project &project,
                     const QHash<QString, GraphView::Camera> &cameras, QString *error);
};
