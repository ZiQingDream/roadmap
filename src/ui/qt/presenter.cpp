#include "presenter.hpp"
#include "qt_values.hpp"

#include <QFileInfo>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(resetLog, "roadmap.project")

using namespace display;

WorkbenchPresenter::WorkbenchPresenter(InitialContent content)
    : WorkbenchPresenter(roadmap::makeApplication()->createProject(content).value) {}

WorkbenchPresenter::WorkbenchPresenter(roadmap::Session session) {
    bind(std::move(session));
}

void WorkbenchPresenter::bind(roadmap::Session session) {
    subscription_.reset();
    session_ = std::move(session);
    setMaxTaskDepth(maxDepth_);
    inspectedId_.clear();
    listMoves_.clear();
    refreshProject();
    view_ = session_->view().state();
    subscription_ = session_->changes().subscribe([this](const roadmap::Change &change) { onChange(change); });
}

void WorkbenchPresenter::onChange(const roadmap::Change &change) {
    const auto previous = selection();
    const auto previousCanvas = canvas();
    const auto previousInspector = inspectedId();
    if (change.kind != roadmap::ChangeKind::Layout) refreshProject();
    view_ = session_->view().state();
    if (!inspectedId_.isEmpty()) {
        const auto *n = node(inspectedId_);
        if (!n || n->archived || n->planId != scope() || previousCanvas != canvas()) inspectedId_.clear();
    }
    if (change.replay != roadmap::Replay::None && change.replayId && !change.plans.empty()) {
        const auto &affectedPlan = change.plans.front();
        const auto move = listMoves_.value(change.replayId);
        auto folds = change.replay == roadmap::Replay::Undo ? move.before : move.after;
        const auto saved = view_.listFolds.find(affectedPlan);
        if (saved != view_.listFolds.end())
            for (const auto &id : saved->second) folds.collapsed.insert(text(id));
        emit listMoveReplayed(text(affectedPlan), folds);
    }
    emit undoStateChanged();
    emit changed();
    if (previousCanvas != canvas() || previousInspector != inspectedId() || previous.ids != selection().ids)
        emit selectionChanged(selectedId());
}

void WorkbenchPresenter::replace(roadmap::Session session) {
    bind(std::move(session));
    emit undoStateChanged();
    emit changed();
    emit selectionChanged(selectedId());
}

void WorkbenchPresenter::reset() {
    replace(roadmap::makeApplication()->createProject(InitialContent::Sample).value);
    qCInfo(resetLog, "operation=project.reset result=success");
}

QString WorkbenchPresenter::filePath() const {
    return text(session_->filePath());
}

roadmap::Session WorkbenchPresenter::open(const QString &path, QString *error) {
    auto result = roadmap::makeApplication()->openProject(path.toStdString());
    if (!succeeded(result.error, error)) return {};
    return std::move(result.value);
}

bool WorkbenchPresenter::resolveDraft(Editor &editor) const {
    if (!editor.hasDraft()) return true;
    const auto decision = editor.askAboutDraft();
    if (decision == Decision::Accept) return editor.submitDraft();
    if (decision != Decision::Discard) return false;
    editor.discardDraft();
    return true;
}

WorkbenchPresenter::Leave WorkbenchPresenter::confirmChanges(Editor &editor) const {
    if (!resolveDraft(editor)) return Leave::Cancelled;
    if (!dirty()) return Leave::Proceed;
    const auto decision = editor.askAboutProject();
    if (decision == Decision::Discard) return Leave::Proceed;
    if (decision == Decision::Accept && editor.saveCanvas(false)) return Leave::Saved;
    return Leave::Cancelled;
}

bool WorkbenchPresenter::canClose(Editor &editor) const {
    return confirmChanges(editor) != Leave::Cancelled;
}

bool WorkbenchPresenter::openCanvas(const QString &path, Editor &editor, QString *error) {
    // Validate before disturbing any draft. Save As can replace the validated file.
    auto candidate = open(path, error);
    if (!candidate) return false;
    const auto decision = confirmChanges(editor);
    if (decision == Leave::Cancelled) return false;
    if (decision == Leave::Saved && QFileInfo(filePath()) == QFileInfo(path)) {
        candidate = open(path, error);
        if (!candidate) return false;
    }
    replace(std::move(candidate));
    return true;
}

bool WorkbenchPresenter::save(const QString &path, bool saveAs, const Cameras &cameras,
                               const ListFolds &folds, QString *error) {
    auto next = view_;
    next.cameras.clear();
    for (auto it = cameras.cbegin(); it != cameras.cend(); ++it) {
        const auto *item = node(it.key());
        if (!hasScope(it.key()) && (!item || item->archived)) continue;
        next.cameras[layer(it.key())] = {point(it->center), it->scale};
    }
    next.listFolds.clear();
    for (auto it = folds.cbegin(); it != folds.cend(); ++it) {
        for (const auto &id : it.value()) {
            const auto *item = node(id);
            if (item && !item->archived && !item->analysis.leaf && item->planId == it.key())
                next.listFolds[plan(it.key())].push_back(task(id));
        }
    }
    if (!succeeded(session_->view().setState(next).error, error)) return false;
    view_ = std::move(next);
    auto result = saveAs || filePath() != path ? session_->saveAs(path.toStdString()) : session_->save();
    return succeeded(result.error, error);
}

WorkbenchPresenter::Cameras WorkbenchPresenter::cameras() const {
    Cameras result;
    for (const auto &[id, value] : view_.cameras) result.insert(text(id), {value.scale, point(value.center)});
    return result;
}

WorkbenchPresenter::ListFolds WorkbenchPresenter::listFolds() const {
    ListFolds result;
    for (const auto &[id, folds] : view_.listFolds)
        for (const auto &key : folds) result[text(id)].insert(text(key));
    return result;
}

roadmap::Canvas WorkbenchPresenter::layer(const QString &id) const {
    if (hasScope(id)) return plan(id);
    return task(id);
}

QString WorkbenchPresenter::scope() const {
    return view_.activePlan ? text(*view_.activePlan) : QString();
}

QString WorkbenchPresenter::canvas() const {
    if (!view_.activePlan) return {};
    const auto it = view_.lastCanvas.find(*view_.activePlan);
    return it == view_.lastCanvas.end() ? scope() : text(it->second);
}

QString WorkbenchPresenter::canvasOf(const QString &id) const {
    const auto *item = node(id);
    if (!item) return {};
    return item->parentId.isEmpty() ? item->planId : item->parentId;
}

void WorkbenchPresenter::setScope(const QString &id) {
    if (!hasScope(id)) return;
    auto it = view_.lastCanvas.find(plan(id));
    setCanvas(it == view_.lastCanvas.end() ? id : text(it->second));
}

void WorkbenchPresenter::setCanvas(const QString &id) {
    if (id == canvas()) return;
    const auto *item = node(id);
    auto next = view_;
    next.activePlan = plan(item ? item->planId : id);
    next.lastCanvas[*next.activePlan] = layer(id);
    if (!session_->view().setState(next)) return;
    view_ = std::move(next);
    inspectedId_.clear();
    emit changed();
    emit selectionChanged(selectedId());
}

WorkbenchPresenter::Selection WorkbenchPresenter::selection() const {
    const auto it = view_.selections.find(layer(canvas()));
    if (it == view_.selections.end()) return {};
    Selection result{text(it->second.primary), {}};
    for (const auto &id : it->second.ids) result.ids.insert(text(id));
    return result;
}

void WorkbenchPresenter::inspectTask(const QString &id) {
    if (id.isEmpty() || canvasOf(id) == canvas()) setSelectedId(id);
    else previewTask(id);
}

void WorkbenchPresenter::previewTask(const QString &id) {
    const auto *item = node(id);
    if (!item || item->archived || item->planId != scope() || inspectedId_ == id) return;
    inspectedId_ = id;
    emit selectionChanged(selectedId());
}

void WorkbenchPresenter::setSelectedId(const QString &id) {
    setSelection(id.isEmpty() ? Selection{} : Selection{id, {id}});
}

void WorkbenchPresenter::setSelection(Selection selected) {
    const auto current = selection();
    if (inspectedId_.isEmpty() && current.primary == selected.primary && current.ids == selected.ids) return;
    const auto here = layer(canvas());
    auto next = view_;
    if (selected.ids.isEmpty()) next.selections.erase(here);
    else next.selections[here] = {task(selected.primary), tasks(selected.ids)};
    if (!session_->view().setState(next)) return;
    view_ = std::move(next);
    inspectedId_.clear();
    emit selectionChanged(selectedId());
}
