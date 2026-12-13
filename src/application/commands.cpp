#include "session.hpp"

namespace roadmap::detail {

// Replaced by the business command slice.
static const Error pending{ErrorCode::RuleViolation, "commands_pending"};
Result<std::optional<Impact>> ProjectSession::splitImpact(const TaskId &, std::optional<TaskId>) const { return {{}, pending}; }
Result<TaskId> ProjectSession::createTask(const CreateTask &) { return {{}, pending}; }
Result<void> ProjectSession::editTask(const EditTask &) { return {pending}; }
Result<void> ProjectSession::moveBranch(const MoveBranch &) { return {pending}; }
Result<void> ProjectSession::setStatus(const TaskId &, Status, const std::string &) { return {pending}; }
Result<void> ProjectSession::setMilestone(const TaskId &, bool) { return {pending}; }
Result<void> ProjectSession::checkDependency(const Dependency &) const { return {pending}; }
Result<void> ProjectSession::addDependency(const Dependency &) { return {pending}; }
Result<void> ProjectSession::removeDependency(const Dependency &) { return {pending}; }
Result<void> ProjectSession::recordFollowUp(const RecordFollowUp &) { return {pending}; }

}  // namespace roadmap::detail
