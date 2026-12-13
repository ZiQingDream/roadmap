#include "session.hpp"

namespace roadmap::detail {

// Replaced by the workspace slice.
static const Error pending{ErrorCode::RuleViolation, "workspace_pending"};
std::optional<UndoStep> ProjectSession::undoStep() const { return {}; }
std::optional<UndoStep> ProjectSession::redoStep() const { return {}; }
Result<void> ProjectSession::undo() { return {pending}; }
Result<void> ProjectSession::redo() { return {pending}; }
ViewState ProjectSession::state() const { return {}; }
Result<void> ProjectSession::setState(const ViewState &) { return {pending}; }
Result<Point> ProjectSession::position(const TaskId &) const { return {{}, pending}; }
std::optional<Point> ProjectSession::samplePosition(const TaskId &) const { return {}; }
Result<void> ProjectSession::moveNodes(const std::vector<Placement> &, LayoutAction) { return {pending}; }

}  // namespace roadmap::detail
