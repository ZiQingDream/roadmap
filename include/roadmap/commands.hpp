#pragma once

#include "types.hpp"

#include <cstdint>

namespace roadmap {

enum class ErrorCode {
    Ok, InvalidArgument, NotFound, RuleViolation, ConfirmationRequired, InvalidDocument, IoError
};

struct Impact {
    enum class Kind { Split, RiskCompletion };
    Kind kind;
    TaskId target;
    std::vector<Source> blockers;
    Status parentStatus = Status::Todo;
    std::vector<TaskId> waiting;
    std::vector<TaskId> completed;
    std::string token;  // Opaque. Resubmit with the same request after approval.
};

struct Error {
    ErrorCode code = ErrorCode::Ok;
    std::string reason;  // Stable machine code, e.g. "cross_plan" or "cycle".
    std::string field;
    std::string diagnostic;
    std::vector<TaskId> tasks;
    std::vector<PlanId> plans;
    std::vector<TaskId> conflictPath;
    std::optional<Impact> impact;
    struct DepthViolation { int limit, projected; };
    std::optional<DepthViolation> depth;
};

// Value is meaningful only on success. Inspect code and reason, never diagnostic.
template<class T> struct [[nodiscard]] Result {
    T value{};
    Error error;
    explicit operator bool() const { return error.code == ErrorCode::Ok; }
};
template<> struct [[nodiscard]] Result<void> {
    Error error;
    explicit operator bool() const { return error.code == ErrorCode::Ok; }
};

struct Point {
    double x = 0;
    double y = 0;
};

struct CreateTask {
    PlanId plan;
    std::string title;
    std::optional<TaskId> parent;
    std::optional<std::string> owner;  // Omit to inherit, set "" to clear.
    std::optional<std::optional<Date>> endDate;  // Omit to inherit, emplace() to clear.
    bool milestone = false;
    std::string notes;
    std::optional<Date> originalDue;
    std::optional<Date> startDate;
    std::optional<Date> followUp;
    std::optional<Point> position;
    std::string confirmation;
};

// Full form submission. Omit status to leave a leaf unchanged or use the derived status.
struct EditTask {
    TaskId id;
    std::string title;
    std::string owner;
    std::string notes;
    std::optional<Date> originalDue;
    std::optional<Date> startDate;
    std::optional<Date> endDate;
    std::optional<Date> followUp;
    bool milestone = false;
    std::optional<Status> status;
    std::string confirmation;
};

struct ListMove {
    std::vector<TaskId> before;
    std::vector<TaskId> after;
    std::uint64_t replayId = 0;  // Optional caller key for its transient filtered folds.
};

struct MoveBranch {
    TaskId id;
    PlanId plan;
    std::optional<TaskId> parent;
    std::optional<Point> position;
    bool navigate = false;  // Opt into the canvas interaction, including during replay.
    std::optional<ListMove> listMove;
    std::string confirmation;
};

struct RecordFollowUp {
    TaskId id;
    std::string text;
    std::optional<Date> next;
    bool clearNext = false;
    std::optional<Effort> effort;
};

}  // namespace roadmap
