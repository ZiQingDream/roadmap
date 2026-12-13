#pragma once

#include <roadmap/application.hpp>
#include <QDate>
#include <QString>

namespace roadmap::detail {

inline QString qt(const std::string &value) { return QString::fromStdString(value); }
inline QString qt(const TaskId &id) { return qt(id.value); }
inline QString qt(const PlanId &id) { return qt(id.value); }
inline QDate qt(Date value) { return QDate(value.year, value.month, value.day); }
inline QDate qt(std::optional<Date> value) { return value ? qt(*value) : QDate{}; }
inline Date date(QDate day) { return {day.year(), day.month(), day.day()}; }
inline std::optional<Date> optionalDate(QDate day) {
    return day.isValid() ? std::make_optional(date(day)) : std::nullopt;
}
inline Status status(const QString &value) {
    if (value == QLatin1String("done")) return Status::Done;
    if (value == QLatin1String("doing")) return Status::Doing;
    return Status::Todo;
}

template<class Range>
std::vector<TaskId> ids(const Range &values) {
    std::vector<TaskId> result;
    result.reserve(values.size());
    for (const auto &value : values) result.push_back({value.toStdString()});
    return result;
}

inline Error missing(const TaskId &id) {
    return {ErrorCode::NotFound, "node_not_found", "id", "任务不存在。", {id}};
}
inline Error missing(const PlanId &id) {
    return {ErrorCode::NotFound, "invalid_plan", "plan", "计划不存在。", {}, {id}};
}

}  // namespace roadmap::detail
