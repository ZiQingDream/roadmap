#pragma once

#include <roadmap/application.hpp>

class Project;
class QString;

namespace roadmap::detail {

// One reader shared by the query and analysis ports. It has no browsing state.
class Queries final : public IProjectQuery, public IAnalysisService {
public:
    explicit Queries(const Project &project) : model_(project) {}

    ProjectSummary project() const override;
    Result<TaskSummary> task(const TaskId &id) const override;
    Result<std::string> path(const TaskId &id) const override;
    Result<Relations> relations(const TaskId &id) const override;
    Result<std::vector<History>> history(const TaskId &id) const override;
    Result<std::vector<TaskId>> taskIds(const Scope &scope) const override;
    Result<std::vector<TaskSummary>> list(const Scope &scope) const override;
    Result<std::vector<TaskId>> timeline(const Scope &scope) const override;
    Result<std::vector<SearchHit>> search(const PlanId &plan, const std::string &text) const override;
    Result<Metrics> metrics(const Scope &scope) const override;
    Result<std::vector<FollowUp>> recentFollowUps(const PlanId &plan) const override;
    Result<std::optional<TaskId>> focusMilestone(const PlanId &plan) const override;

private:
    Result<QString> resolve(const Scope &scope) const;
    const Project &model_;
};

}  // namespace roadmap::detail
