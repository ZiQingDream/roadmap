#pragma once

#include "convert.hpp"
#include "project.hpp"

#include <QCryptographicHash>
#include <QUuid>

namespace roadmap::detail {

// Approval belongs to one operation, in one session, with the impact actually shown.
// Never trust caller-supplied source IDs or a blanket 'force' flag.
class Confirmations {
public:
    std::optional<Impact> split(const Project &model, const TaskId &parent, std::optional<TaskId> moving) const {
        auto preview = model.splitImpact(qt(parent), moving ? qt(*moving) : QString{});
        if (!preview) return {};
        Impact result{Impact::Kind::Split, parent};
        result.parentStatus = status(preview->parentStatus);
        result.waiting = ids(preview->waiting);
        result.completed = ids(preview->completed);
        result.token = token(result, moving ? "move" : "create", moving.value_or(TaskId{}));
        return result;
    }

    std::optional<Impact> completion(const Project &model, const TaskId &id, const char *operation) const {
        const auto key = qt(id);
        const auto info = model.analysisOf(key);
        if (info.status == QLatin1String("done") || info.blockers.isEmpty()) return {};
        Impact result{Impact::Kind::RiskCompletion, id};
        for (const auto &from : model.predecessors(key))
            if (info.blockers.contains(from)) result.blockers.push_back({{from.toStdString()}, id});
        for (const auto &pair : model.inheritedPredecessors(key))
            if (info.blockers.contains(pair.first))
                result.blockers.push_back({{pair.first.toStdString()}, {pair.second.toStdString()}});
        result.token = token(result, operation, {});
        return result;
    }

    static Error required(Impact impact) {
        const bool split = impact.kind == Impact::Kind::Split;
        Error error{ErrorCode::ConfirmationRequired, split ? "split" : "blocked", split ? "parent" : "status",
                    split ? "请确认拆分已完成的任务。" : "前置尚未完成，请确认是否风险完成。", {impact.target}};
        error.impact = std::move(impact);
        return error;
    }

private:
    std::string token(const Impact &impact, const char *operation, const TaskId &moving) const {
        QCryptographicHash hash(QCryptographicHash::Sha256);
        hash.addData(session_);
        const auto append = [&](const std::string &value) {
            hash.addData(QByteArray::number(qulonglong(value.size())));
            hash.addData(":", 1);
            hash.addData(QByteArray::fromStdString(value));
        };
        append(operation);
        append(impact.target.value);
        append(moving.value);
        append(std::to_string(static_cast<int>(impact.parentStatus)));
        append(std::to_string(impact.waiting.size()));
        for (const auto &id : impact.waiting) append(id.value);
        for (const auto &id : impact.completed) append(id.value);
        for (const auto &source : impact.blockers) {
            append(source.prerequisite.value);
            append(source.declaredOn.value);
        }
        return hash.result().toHex().toStdString();
    }
    const QByteArray session_ = QUuid::createUuid().toRfc4122();
};

}  // namespace roadmap::detail
