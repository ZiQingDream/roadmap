#include "repositories.hpp"
#include "canvasfile.hpp"

namespace roadmap::detail {
namespace {

Result<ProjectDocument> loaded(CanvasFile document, const QString &diagnostic, const std::string &reason) {
    if (document.project) return {std::move(document)};
    const auto code = reason == "device_error" ? ErrorCode::IoError : ErrorCode::InvalidDocument;
    return {{}, {code, reason, "path", diagnostic.toStdString()}};
}

class JsonRepository final : public IProjectRepository {
public:
    Result<ProjectDocument> load(const std::string &path) const override {
        QString diagnostic;
        std::string reason;
        auto document = CanvasFile::open(QString::fromStdString(path), &diagnostic, &reason);
        return loaded(std::move(document), diagnostic, reason);
    }

    Result<void> save(const std::string &path, const ProjectDocument &document, bool saveAs) override {
        QString diagnostic;
        const auto mode = saveAs ? CanvasFile::SaveMode::SaveAs : CanvasFile::SaveMode::Save;
        if (!CanvasFile::save(QString::fromStdString(path), *document.project, document.cameras,
                              &diagnostic, mode, document.listFolds))
            return {{ErrorCode::IoError, "device_error", "path", diagnostic.toStdString()}};
        return {};
    }
};

// Keep committed bytes, not aliases to a session's mutable model. Opening the
// same in-memory path twice must yield independent models and independent views.
class MemoryRepository final : public IProjectRepository {
public:
    Result<ProjectDocument> load(const std::string &path) const override {
        const auto entry = documents_.find(path);
        if (entry == documents_.end()) return {{}, {ErrorCode::IoError, "missing_document", "path"}};
        QString diagnostic;
        std::string reason;
        auto document = CanvasFile::decodeDocument(entry->second, &diagnostic, &reason);
        return loaded(std::move(document), diagnostic, reason);
    }

    Result<void> save(const std::string &path, const ProjectDocument &document, bool) override {
        documents_[path] = CanvasFile::encodeDocument(*document.project, document.cameras, document.listFolds);
        return {};
    }

private:
    std::map<std::string, QByteArray> documents_;
};

}  // namespace

std::shared_ptr<IProjectRepository> memoryRepository() { return std::make_shared<MemoryRepository>(); }

std::shared_ptr<IProjectRepository> jsonRepository() { return std::make_shared<JsonRepository>(); }

}  // namespace roadmap::detail
