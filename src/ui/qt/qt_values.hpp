#pragma once

#include <roadmap/application.hpp>

#include <QDate>
#include <QPointF>
#include <QStringList>

namespace display {
inline QString text(const std::string &s) { return QString::fromStdString(s); }
template<class Tag> QString text(const roadmap::Id<Tag> &id) { return text(id.value); }
inline QString text(const roadmap::Canvas &canvas) { return std::visit([](const auto &id){ return text(id); }, canvas); }
inline roadmap::TaskId task(const QString &id) { return {id.toStdString()}; }
inline roadmap::PlanId plan(const QString &id) { return {id.toStdString()}; }
inline QString status(roadmap::Status value) {
    if (value == roadmap::Status::Done) return QStringLiteral("done");
    if (value == roadmap::Status::Doing) return QStringLiteral("doing");
    return QStringLiteral("todo");
}
inline QDate day(roadmap::Date d) { return {d.year, d.month, d.day}; }
inline QDate day(std::optional<roadmap::Date> d) { return d ? day(*d) : QDate{}; }
inline std::optional<roadmap::Date> date(QDate d) {
    if (!d.isValid()) return {};
    return roadmap::Date{d.year(), d.month(), d.day()};
}
inline QPointF point(roadmap::Point p) { return {p.x, p.y}; }
inline roadmap::Point point(QPointF p) { return {p.x(), p.y()}; }
inline QStringList strings(const std::vector<roadmap::TaskId> &ids) {
    QStringList out;
    out.reserve(int(ids.size()));
    for (const auto &id : ids) out.append(text(id));
    return out;
}
template<class Range>
std::vector<roadmap::TaskId> tasks(const Range &ids) {
    std::vector<roadmap::TaskId> out;
    out.reserve(ids.size());
    for (const auto &id : ids) out.push_back(task(id));
    return out;
}
inline bool succeeded(const roadmap::Error &error, QString *message) {
    if (error.code == roadmap::ErrorCode::Ok) return true;
    if (message) *message = text(error.diagnostic.empty() ? error.reason : error.diagnostic);
    return false;
}
}  // namespace display
