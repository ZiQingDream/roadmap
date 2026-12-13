#include "historycodec.hpp"

#include <QDateTime>
#include <QJsonArray>

#include <algorithm>
#include <cmath>

namespace historycodec {
namespace {
using namespace roadmap;
using Event = HistoryType;

enum class Fields { Creation, Archive, Restore, Branch, Status, Text, Flag, Date, Risk, Edge, FollowUp, Effort };
struct Definition {
    Event type;
    const char *key;
    Fields fields;
};

constexpr Definition events[] = {
    {Event::Created, "created", Fields::Creation},
    {Event::Archived, "archived", Fields::Archive},
    {Event::Restored, "restored", Fields::Restore},
    {Event::Moved, "moved", Fields::Branch},
    {Event::Split, "split", Fields::Status},
    {Event::BecameLeaf, "became_leaf", Fields::Status},
    {Event::TitleChanged, "title_changed", Fields::Text},
    {Event::OwnerChanged, "owner_changed", Fields::Text},
    {Event::NotesChanged, "notes_changed", Fields::Text},
    {Event::MilestoneChanged, "milestone_changed", Fields::Flag},
    {Event::OriginalDueChanged, "original_due_changed", Fields::Date},
    {Event::StartDateChanged, "start_date_changed", Fields::Date},
    {Event::EndDateChanged, "end_date_changed", Fields::Date},
    {Event::FollowUpChanged, "follow_up_changed", Fields::Date},
    {Event::StatusChanged, "status_changed", Fields::Status},
    {Event::RiskAccepted, "risk_accepted", Fields::Risk},
    {Event::RiskChanged, "risk_changed", Fields::Risk},
    {Event::RiskCleared, "risk_cleared", Fields::Risk},
    {Event::DependencyAdded, "dependency_added", Fields::Edge},
    {Event::DependencyRemoved, "dependency_removed", Fields::Edge},
    {Event::FollowUpRecorded, "follow_up_recorded", Fields::FollowUp},
    {Event::EffortRecorded, "effort_recorded", Fields::Effort},
};
static_assert(std::size(events) == static_cast<unsigned>(Event::EffortRecorded) + 1);

QString text(const std::string &s) { return QString::fromStdString(s); }

QString iso(Date day) { return QDate(day.year, day.month, day.day).toString(Qt::ISODate); }

std::optional<Date> readDay(const QJsonValue &value) {
    const auto day = QDate::fromString(value.toString(), Qt::ISODate);
    if (!day.isValid() || day.year() < 1 || day.year() > 9999 || day.toString(Qt::ISODate) != value.toString())
        return {};
    return Date{day.year(), day.month(), day.day()};
}

QJsonValue writeValue(const HistoryValue &value) {
    if (const auto *name = std::get_if<std::string>(&value)) return text(*name);
    if (const auto *day = std::get_if<Date>(&value)) return iso(*day);
    if (const auto *flag = std::get_if<bool>(&value)) return *flag;
    if (const auto *s = std::get_if<Status>(&value))
        return *s == Status::Done ? "done" : *s == Status::Doing ? "doing" : "todo";
    if (const auto *p = std::get_if<Location>(&value))
        return QJsonObject{{"plan", text(p->plan.value)}, {"path", text(p->path)},
                           {"parent", p->parent ? QJsonValue(text(p->parent->value)) : QJsonValue::Null}};
    return QJsonValue::Null;
}

bool readValue(const QJsonValue &value, Fields fields, HistoryValue &result) {
    switch (fields) {
    case Fields::Date:
        if (value.isNull()) return true;
        if (const auto day = readDay(value)) { result = *day; return true; }
        return false;
    case Fields::Text:
        if (!value.isString()) return false;
        result = value.toString().toStdString();
        return true;
    case Fields::Flag:
    case Fields::Risk:
        if (!value.isBool()) return false;
        result = value.toBool();
        return true;
    case Fields::Status:
        if (value == QLatin1String("todo")) result = Status::Todo;
        else if (value == QLatin1String("doing")) result = Status::Doing;
        else if (value == QLatin1String("done")) result = Status::Done;
        else return false;
        return true;
    case Fields::Branch: {
        const auto object = value.toObject();
        Location place;
        place.plan = {object["plan"].toString().toStdString()};
        place.path = object["path"].toString().toStdString();
        if (!object["parent"].isNull()) {
            if (object["parent"].toString().isEmpty()) return false;
            place.parent = TaskId{object["parent"].toString().toStdString()};
        }
        if (place.plan.value.empty() || place.path.empty()) return false;
        result = std::move(place);
        return true;
    }
    default: return false;
    }
}

}  // namespace

QJsonObject encode(const History &event) {
    const auto def = std::find_if(std::begin(events), std::end(events), [&](Definition d) { return d.type == event.type; });
    Q_ASSERT(def != std::end(events));
    QJsonObject payload;
    if (event.replay != Replay::None)
        payload.insert("replay", event.replay == Replay::Undo ? "undo" : "redo");
    if (event.derived) payload.insert("derived", true);
    switch (def->fields) {
    case Fields::Edge:
        payload.insert("from", text(event.dependency->from.value));
        payload.insert("to", text(event.dependency->to.value));
        payload.insert("fromTitle", text(event.fromTitle));
        payload.insert("toTitle", text(event.toTitle));
        break;
    case Fields::FollowUp:
        payload.insert("text", text(event.text));
        payload.insert("recordedOn", iso(*event.recordedOn));
        break;
    case Fields::Effort:
        payload.insert("date", iso(event.effort->date));
        payload.insert("days", event.effort->days);
        break;
    case Fields::Risk: {
        QJsonArray sources;
        for (const auto &item : event.sources) {
            sources.append(QJsonObject{{"prerequisite", text(item.source.prerequisite.value)},
                                       {"declaredOn", text(item.source.declaredOn.value)},
                                       {"prerequisitePath", text(item.prerequisitePath)},
                                       {"declaredOnPath", text(item.declaredOnPath)}});
        }
        payload.insert("sources", sources);
        [[fallthrough]];
    }
    default:
        if (def->fields == Fields::Creation) payload.insert("title", text(event.text));
        payload.insert("before", writeValue(event.before));
        payload.insert("after", writeValue(event.after));
    }
    const auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(event.at.time_since_epoch()).count();
    return {{"type", QLatin1String(def->key)}, {"at", QDateTime::fromMSecsSinceEpoch(millis, Qt::UTC).toString(Qt::ISODateWithMs)},
            {"payload", payload}};
}

std::optional<History> decode(const QJsonObject &event, const QString &task) {
    const auto type = event["type"].toString();
    const auto def = std::find_if(std::begin(events), std::end(events), [&](Definition d) {
        return QLatin1String(d.key) == type;
    });
    if (def == std::end(events) || !event["payload"].isObject()) return {};
    const auto at = QDateTime::fromString(event["at"].toString(), Qt::ISODateWithMs);
    if (!at.isValid() || at.timeSpec() == Qt::LocalTime ||
        at.toString(Qt::ISODateWithMs) != event["at"].toString() ||
        at.toUTC().date().year() < 1 || at.toUTC().date().year() > 9999) return {};
    // A millisecond timestamp may overflow when converted to a nanosecond clock.
    using namespace std::chrono;
    const milliseconds elapsed(at.toMSecsSinceEpoch());
    if (elapsed < duration_cast<milliseconds>(system_clock::duration::min()) ||
        elapsed > duration_cast<milliseconds>(system_clock::duration::max())) return {};
    History entry{def->type, system_clock::time_point(elapsed), {task.toStdString()}};
    const auto payload = event["payload"].toObject();
    if (payload.contains("replay")) {
        if (payload["replay"] == QLatin1String("undo")) entry.replay = Replay::Undo;
        else if (payload["replay"] == QLatin1String("redo")) entry.replay = Replay::Redo;
        else return {};
    }
    if (payload.contains("derived") && !payload["derived"].isBool()) return {};
    entry.derived = payload["derived"].toBool();
    const auto before = payload["before"];
    const auto after = payload["after"];
    switch (def->fields) {
    case Fields::Creation:
        if (payload["title"].toString().trimmed().isEmpty()) return {};
        entry.text = payload["title"].toString().toStdString();
        [[fallthrough]];
    case Fields::Restore:
        if (!before.isNull() || !readValue(after, Fields::Branch, entry.after)) return {};
        break;
    case Fields::Archive:
        if (!after.isNull() || !readValue(before, Fields::Branch, entry.before)) return {};
        break;
    case Fields::Edge:
        if (payload["from"].toString().isEmpty() || payload["to"].toString() != task ||
            payload["from"].toString() == task) return {};
        entry.dependency = Dependency{{payload["from"].toString().toStdString()}, entry.task};
        entry.fromTitle = payload["fromTitle"].toString().toStdString();
        entry.toTitle = payload["toTitle"].toString().toStdString();
        if (entry.fromTitle.empty() || entry.toTitle.empty()) return {};
        break;
    case Fields::FollowUp:
        entry.recordedOn = readDay(payload["recordedOn"]);
        if (!entry.recordedOn || payload["text"].toString().trimmed().isEmpty()) return {};
        entry.text = payload["text"].toString().toStdString();
        break;
    case Fields::Effort: {
        const auto day = readDay(payload["date"]);
        const auto days = payload["days"].toDouble();
        if (!day || !std::isfinite(days) || days <= 0 || std::fmod(days, 0.5) != 0) return {};
        entry.effort = Effort{*day, days};
        break;
    }
    case Fields::Risk:
        if (!payload["sources"].isArray()) return {};
        for (const auto &source : payload["sources"].toArray()) {
            const auto item = source.toObject();
            HistorySource s{{{item["prerequisite"].toString().toStdString()}, {item["declaredOn"].toString().toStdString()}},
                            item["prerequisitePath"].toString().toStdString(), item["declaredOnPath"].toString().toStdString()};
            if (s.source.prerequisite.value.empty() || s.source.declaredOn.value.empty() ||
                s.prerequisitePath.empty() || s.declaredOnPath.empty()) return {};
            entry.sources.push_back(std::move(s));
        }
        if (entry.type != Event::RiskCleared && entry.sources.empty()) return {};
        [[fallthrough]];
    default:
        if (!readValue(before, def->fields, entry.before) || !readValue(after, def->fields, entry.after)) return {};
    }
    return entry;
}

}  // namespace historycodec
