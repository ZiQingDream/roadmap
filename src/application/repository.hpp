#pragma once

#include "project.hpp"
#include "browsing.hpp"
#include "layout.hpp"
#include <roadmap/application.hpp>

namespace roadmap::detail {

struct CanvasCamera {
    qreal scale = 1;
    QPointF center;
};

struct ProjectDocument {
    std::unique_ptr<Project> project;
    Browsing browsing;
    Layout layout;
    QHash<QString, CanvasCamera> cameras;
    ListFolds listFolds;
};

class IProjectRepository {
public:
    virtual ~IProjectRepository() = default;
    virtual Result<ProjectDocument> load(const std::string &path) const = 0;
    virtual Result<void> save(const std::string &path, const ProjectDocument &document, bool saveAs) = 0;
};

}  // namespace roadmap::detail
