#pragma once

#include "types.hpp"

namespace roadmap {

struct PlanSummary {
    PlanId id;
    std::string name;
};

struct ProjectSummary {
    std::string title;
    Date today;
    std::vector<PlanSummary> plans;
};

struct Analysis {
    Status status = Status::Todo;  // Effective status, including parent roll-ups.
    bool risk = false;
    bool derivedRisk = false;
    std::vector<TaskId> blockers;
    std::vector<TaskId> riskSources;
    std::vector<TaskId> children;
    int done = 0;
    int total = 0;
    bool overdue = false;
    bool conflict = false;
    bool leaf = true;
};

// A snapshot includes editable properties and derived facts. Fetch history separately.
struct TaskSummary {
    TaskId id;
    PlanId plan;
    std::optional<TaskId> parent;
    std::string title;
    std::string owner;
    std::string notes;
    bool milestone = false;
    std::optional<Date> originalDue;
    std::optional<Date> startDate;
    std::optional<Date> endDate;
    std::optional<Date> followUp;
    std::optional<Date> completedOn;
    bool riskAccepted = false;
    bool archived = false;
    Analysis analysis;
};

struct Relations {
    std::vector<TaskId> predecessors;
    std::vector<TaskId> successors;
    std::vector<Source> inherited;
    std::vector<Dependency> conflicts;
};

struct SearchHit {
    TaskId id;
    std::string path;
};

enum class FollowUpReason { Overdue, DueToday, DueSoon, Missed, FollowUpToday, FollowUpSoon };
enum class FollowUpGroup { Overdue, Today, Upcoming };

struct FollowUp {
    TaskId id;
    FollowUpGroup group;
    std::vector<FollowUpReason> reasons;
    Date date;
};

struct Metrics {
    int completeDone = 0;
    int completeTotal = 0;
    int lateDone = 0;
    int lateTotal = 0;
    double effort = 0;
    Date periodStart;
    Date periodEnd;
    Date weekStart;
    Date observed;
    std::string scopeTitle;
};

}  // namespace roadmap
