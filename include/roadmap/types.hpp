#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace roadmap {

// All strings, including file names, are UTF-8. IDs are opaque and stable across saves.
template<class Tag> struct Id {
    std::string value;
    friend bool operator==(const Id &a, const Id &b) { return a.value == b.value; }
    friend bool operator!=(const Id &a, const Id &b) { return !(a == b); }
    friend bool operator<(const Id &a, const Id &b) { return a.value < b.value; }
};
using PlanId = Id<struct PlanTag>;
using TaskId = Id<struct TaskTag>;

struct Date {
    int year = 0;
    int month = 0;
    int day = 0;
    friend bool operator==(Date a, Date b) {
        return a.year == b.year && a.month == b.month && a.day == b.day;
    }
    friend bool operator!=(Date a, Date b) { return !(a == b); }
};
enum class Status { Todo, Doing, Done };
enum class Replay { None, Undo, Redo };

struct Dependency {
    TaskId from;
    TaskId to;
};

// declaredOn is the task itself for a direct prerequisite, its ancestor otherwise.
struct Source {
    TaskId prerequisite;
    TaskId declaredOn;
};

struct Effort {
    Date date;
    double days = 0;
};

enum class HistoryType {
    Created, Archived, Restored, Moved, Split, BecameLeaf,
    TitleChanged, OwnerChanged, NotesChanged, MilestoneChanged,
    OriginalDueChanged, StartDateChanged, EndDateChanged, FollowUpChanged,
    StatusChanged, RiskAccepted, RiskChanged, RiskCleared,
    DependencyAdded, DependencyRemoved, FollowUpRecorded, EffortRecorded
};

struct Location {
    PlanId plan;
    std::optional<TaskId> parent;
    std::string path;
};

// monostate denotes an absent value, distinct from an explicitly empty string.
using HistoryValue = std::variant<std::monostate, std::string, Date, Status, bool, Location>;

struct HistorySource {
    Source source;
    std::string prerequisitePath;
    std::string declaredOnPath;
};

// All names and paths are captured at event time. Follow-up text is stored verbatim.
struct History {
    HistoryType type;
    std::chrono::system_clock::time_point at;
    TaskId task;
    Replay replay = Replay::None;
    HistoryValue before;
    HistoryValue after;
    std::vector<HistorySource> sources;
    std::optional<Dependency> dependency;
    std::string fromTitle;
    std::string toTitle;
    std::string text;
    std::optional<Date> recordedOn;
    std::optional<Effort> effort;
    bool derived = false;
};

// Project covers all plans, Branch includes its root, Children includes only direct children.
struct Scope {
    enum class Kind { Project, Plan, Branch, Children };
    Kind kind;
    PlanId planId;
    TaskId taskId;

    static Scope project() { return {Kind::Project, {}, {}}; }
    static Scope plan(PlanId id) { return {Kind::Plan, id, {}}; }
    static Scope branch(TaskId id) { return {Kind::Branch, {}, id}; }
    static Scope children(PlanId id) { return {Kind::Children, id, {}}; }
    static Scope children(TaskId id) { return {Kind::Children, {}, id}; }
};

}  // namespace roadmap
