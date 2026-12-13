#include "session.hpp"
#include "repositories.hpp"

#include <QStringList>
#include <iostream>
#include <stdexcept>

using namespace roadmap;

namespace {
#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)

QStringList warnings;

void captureWarnings(QtMsgType level, const QMessageLogContext &context, const QString &message) {
    if (level == QtWarningMsg && qstrcmp(context.category, "roadmap.project") == 0)
        warnings.append(message);
}

// A public command or a malformed file cannot put an invalid graph on the undo stack.
// Retain access only to inject a fault after the real session has recorded its move.
void rejectCorruptReplay() {
    detail::ProjectDocument document;
    document.project = std::make_unique<Project>(Project::InitialContent::Sample);
    auto *model = document.project.get();
    detail::ProjectSession session(detail::memoryRepository(), std::move(document), "sample");
    const TaskId task{"T-PACK"};
    auto &stack = session.undoService();
    const auto start = session.layout().position(task);
    CHECK(start && session.layout().moveNodes({{task, {300, 310}}}));
    CHECK(session.save() && !session.dirty());
    const auto history = session.query().history(task);
    CHECK(history);
    int changes = 0;
    auto watch = session.changes().subscribe([&](const Change &) { ++changes; });
    model->node("T-PACK")->parentId = "T-CHECK";
    const auto invalid = stack.undo();
    CHECK(!invalid && invalid.error.code == ErrorCode::RuleViolation && invalid.error.reason == "replay_rejected");
    CHECK(invalid.error.tasks == std::vector<TaskId>{task});
    CHECK(stack.undoStep() && stack.undoStep()->kind == ChangeKind::Layout && !stack.redoStep());
    const auto after = session.layout().position(task);
    CHECK(after && after.value.x == 300 && after.value.y == 310);
    CHECK(session.query().history(task).value.size() == history.value.size() && changes == 0);
    model->node("T-PACK")->parentId.clear();
    CHECK(!session.dirty() && stack.undo() && changes == 1);
    const auto restored = session.layout().position(task);
    CHECK(restored && restored.value.x == start.value.x && restored.value.y == start.value.y);
    CHECK(!stack.undoStep() && stack.redoStep() && stack.redo() && changes == 2);
    CHECK(!session.dirty());

    model->node("T-ROLL")->parentId = "private-missing-parent";
    const auto created = session.tasks().createTask({{"release"}, "private-task"});
    CHECK(!created && created.error.reason == "invalid_relations" && changes == 2);
    CHECK(warnings.filter("operation=node.create").filter("reason=invalid_relations").size() == 1);
    CHECK(warnings.filter("operation=project.undo").filter("reason=invalid_relations").size() == 1);
    CHECK(warnings.filter("private-").isEmpty());
}
}  // namespace

int main() {
    const auto previous = qInstallMessageHandler(captureWarnings);
    try {
        rejectCorruptReplay();
    } catch (const std::exception &e) {
        qInstallMessageHandler(previous);
        std::cerr << e.what() << '\n';
        return 1;
    }
    qInstallMessageHandler(previous);
}
