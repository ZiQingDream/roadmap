#include "session.hpp"
#include "convert.hpp"

#include <algorithm>
#include <utility>

namespace roadmap::detail {
namespace {

Error validatePath(const std::string &path) {
    if (path.empty()) return {ErrorCode::InvalidArgument, "empty_path", "path"};
    if (path.find('\0') != std::string::npos || qt(path).toStdString() != path)
        return {ErrorCode::InvalidArgument, "invalid_path", "path"};
    return {};
}

class Application final : public IRoadmapApplication {
public:
    explicit Application(std::shared_ptr<IProjectRepository> repository) : repository_(std::move(repository)) {}

    Result<Session> createProject(InitialContent content) override {
        ProjectDocument document;
        const auto initial = content == InitialContent::Sample
            ? Project::InitialContent::Sample : Project::InitialContent::Empty;
        document.project = std::make_unique<Project>(initial);
        if (content == InitialContent::Sample) {
            const auto selected = QStringLiteral("M-RELEASE");
            document.browsing.activePlan = QStringLiteral("release");
            document.browsing.selections.insert(document.browsing.activePlan, {selected, {selected}});
        }
        return {std::make_unique<ProjectSession>(repository_, std::move(document), "")};
    }

    Result<Session> openProject(const std::string &path) override {
        if (auto e = validatePath(path); e.code != ErrorCode::Ok) return {{}, std::move(e)};
        auto loaded = repository_->load(path);
        if (!loaded) return {{}, std::move(loaded.error)};
        return {std::make_unique<ProjectSession>(repository_, std::move(loaded.value), path)};
    }

private:
    std::shared_ptr<IProjectRepository> repository_;
};

}  // namespace

std::unique_ptr<IRoadmapApplication> application(std::shared_ptr<IProjectRepository> repository) {
    return std::make_unique<Application>(std::move(repository));
}

ProjectSession::ProjectSession(std::shared_ptr<IProjectRepository> repository, ProjectDocument document,
                               std::string path)
    : repository_(std::move(repository)), document_(std::move(document)), model_(*document_.project),
      queries_(model_), path_(std::move(path)), savedPositions_(positions()) {}

QHash<QString, QPointF> ProjectSession::positions() const {
    QHash<QString, QPointF> result;
    for (const auto &id : model_.listIds(QStringLiteral("all")))
        result.insert(id, document_.layout.position(model_.containerOf(id), id));
    return result;
}

bool ProjectSession::dirty() const {
    // Business commands append history even on replay. A layout-only undo, however,
    // can restore the exact saved coordinates without leaving a persistent record.
    return businessChanged_ || savedPositions_ != positions();
}

Result<void> ProjectSession::save() { return write(path_, false); }

Result<void> ProjectSession::saveAs(const std::string &path) { return write(path, true); }

Result<void> ProjectSession::write(const std::string &path, bool saveAs) {
    if (auto e = validatePath(path); e.code != ErrorCode::Ok) return {std::move(e)};
    auto result = repository_->save(path, document_, saveAs);
    if (!result) return result;
    path_ = path;
    savedPositions_ = positions();
    businessChanged_ = false;
    return {};
}

Result<PlanId> ProjectSession::createPlan(const std::string &name) {
    const QString title = qt(name);
    if (title.toStdString() != name)
        return {{}, {ErrorCode::InvalidArgument, "invalid_utf8", "name", "文本编码无效。"}};
    QString diagnostic;
    const auto key = model_.createPlan(title, &diagnostic);
    if (key.isEmpty()) {
        const bool empty = title.trimmed().isEmpty();
        return {{}, {empty ? ErrorCode::InvalidArgument : ErrorCode::RuleViolation,
                     empty ? "empty_name" : "duplicate_name", "name", diagnostic.toStdString()}};
    }
    if (document_.browsing.activePlan.isEmpty()) document_.browsing.activePlan = key;
    const PlanId id{key.toStdString()};
    publish({ChangeKind::PlanCreated, {id}, {}, true, true});
    return {id};
}

std::unique_ptr<ISubscription> ProjectSession::subscribe(Observer callback) {
    struct Subscription final : ISubscription {
        std::shared_ptr<Observer> handler;
    };
    auto token = std::make_unique<Subscription>();
    if (callback) {
        token->handler = std::make_shared<Observer>(std::move(callback));
        observers_.push_back(token->handler);
    }
    return token;
}

void ProjectSession::publish(Change change) {
    finishWorkspace(change);
    if (change.kind != ChangeKind::Layout) businessChanged_ = true;
    observers_.erase(std::remove_if(observers_.begin(), observers_.end(),
                                    [](const auto &observer) { return observer.expired(); }),
                     observers_.end());
    // A callback can unsubscribe or register another observer. New observers
    // should not see the change already being dispatched.
    const auto listeners = observers_;
    for (const auto &entry : listeners)
        if (auto observer = entry.lock()) (*observer)(change);
}

}  // namespace roadmap::detail
