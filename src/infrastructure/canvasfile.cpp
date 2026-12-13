#include "canvasfile.hpp"
#include "effort.hpp"
#include "historycodec.hpp"
#include "logging.hpp"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QSaveFile>

#include <algorithm>
#include <limits>
#include <utility>

namespace {

Q_LOGGING_CATEGORY(canvasLog, "roadmap.canvas")

constexpr auto format = "roadmap-canvas";
constexpr int version = 2;

constexpr struct {
    const char *key;
    QString Project::Node::*field;
} nodeStrings[] = {
    {"id", &Project::Node::id}, {"title", &Project::Node::title}, {"planId", &Project::Node::planId},
    {"owner", &Project::Node::owner}, {"notes", &Project::Node::notes}, {"parentId", &Project::Node::parentId},
    {"status", &Project::Node::status},
};

constexpr struct {
    const char *key;
    QDate Project::Node::*field;
} nodeDates[] = {
    {"originalDue", &Project::Node::originalDue}, {"startDate", &Project::Node::startDate},
    {"endDate", &Project::Node::endDate}, {"followUp", &Project::Node::followUp},
    {"completedOn", &Project::Node::completedOn},
};

bool fail(QString *error, const QString &message) {
    if (error) *error = message;
    return false;
}

bool fileFailure(const char *operation, const char *phase, const QFileDevice &file, QString *error) {
    qCCritical(canvasLog, "operation=%s result=failed phase=%s reason=device_error qt_file_error=%d",
               operation, phase, file.error());
    return fail(error, file.errorString());
}

QJsonValue writeDate(const QDate &date) {
    return date.isValid() ? QJsonValue(date.toString(Qt::ISODate)) : QJsonValue(QJsonValue::Null);
}

bool readDate(const QJsonValue &value, QDate &date) {
    if (value.isNull()) return true;
    date = QDate::fromString(value.toString(), Qt::ISODate);
    return date.isValid() && date.year() >= 1 && date.year() <= 9999 && date.toString(Qt::ISODate) == value.toString();
}

QJsonObject writePoint(const QPointF &point) {
    return {{"x", point.x()}, {"y", point.y()}};
}

bool readPoint(const QJsonValue &value, QPointF &point) {
    const QJsonObject object = value.toObject();
    const double invalid = std::numeric_limits<double>::quiet_NaN();
    const double x = object.value("x").toDouble(invalid);
    const double y = object.value("y").toDouble(invalid);
    point = QPointF(x, y);
    return roadmap::detail::validPoint(point);
}

bool validId(const QString &id) {
    return !id.trimmed().isEmpty() && id != QLatin1String("all") && !id.contains(QLatin1Char('|')) && !id.contains(QLatin1Char('>'));
}

QJsonObject writeNode(const Project::Node &node) {
    QJsonArray history;
    for (const auto &entry : node.history) history.append(historycodec::encode(entry));
    QJsonObject object{{"milestone", node.milestone}, {"riskAccepted", node.riskAccepted}, {"archived", node.archived}, {"history", history}};
    for (const auto &field : nodeStrings) object.insert(QLatin1String(field.key), node.*field.field);
    for (const auto &field : nodeDates) object.insert(QLatin1String(field.key), writeDate(node.*field.field));
    return object;
}

// Historic links may have been removed or archived, but never leave their plan.
bool validHistoryReferences(const Project &project, const Project::Node &owner) {
    const auto samePlan = [&](const roadmap::TaskId &id) {
        const auto *node = project.node(QString::fromStdString(id.value));
        return node && node->planId == owner.planId;
    };
    for (const auto &event : owner.history) {
        if (event.dependency && !samePlan(event.dependency->from)) return false;
        for (const auto &origin : event.sources) {
            if (!samePlan(origin.source.prerequisite) || !samePlan(origin.source.declaredOn) ||
                origin.source.prerequisite == origin.source.declaredOn) return false;
        }
        for (const auto *value : {&event.before, &event.after}) {
            const auto *location = std::get_if<roadmap::Location>(value);
            if (!location) continue;
            if (QString::fromStdString(location->plan.value) != owner.planId ||
                (location->parent && (!samePlan(*location->parent) || *location->parent == event.task))) return false;
        }
    }
    return true;
}

bool readNode(const QJsonObject &object, Project::Node &node) {
    for (const auto &field : nodeStrings) {
        const auto value = object.value(QLatin1String(field.key));
        if (!value.isString()) return false;
        node.*field.field = value.toString();
    }
    for (const auto &field : nodeDates) {
        if (!readDate(object.value(QLatin1String(field.key)), node.*field.field)) return false;
    }
    if (!validId(node.id) || node.title.trimmed().isEmpty()) return false;
    if (node.startDate.isValid() && node.endDate.isValid() && node.startDate > node.endDate) return false;
    const auto milestone = object.value("milestone");
    if (!milestone.isBool() || (node.status != QLatin1String("todo") && node.status != QLatin1String("doing")
                                && node.status != QLatin1String("done"))) return false;
    node.milestone = milestone.toBool();

    const auto riskAccepted = object.value("riskAccepted");
    const auto archived = object.value("archived");
    const auto history = object.value("history");
    if (!riskAccepted.isBool() || !archived.isBool() || !history.isArray()) return false;
    node.riskAccepted = riskAccepted.toBool();
    node.archived = archived.toBool();
    const auto entries = history.toArray();
    // Keep 1% spare capacity so the first edit need not relocate a long event log.
    node.history.reserve(entries.size() + entries.size() / 100);
    for (const QJsonValue &value : entries) {
        auto event = historycodec::decode(value.toObject(), node.id);
        if (!event) return false;
        node.history.append(std::move(*event));
    }
    return true;
}

QString canvasPlan(const Project &project, const QString &canvas) {
    if (project.hasScope(canvas)) return canvas;
    const auto *parent = project.node(canvas);
    return parent && !parent->archived ? parent->planId : QString{};
}

bool foldableInPlan(const Project &project, const QString &plan, const QString &id) {
    const auto *node = project.node(id);
    return node && !node->archived && node->planId == plan && !project.analysisOf(id).leaf;
}

bool validSelection(const Project &project, const QString &canvas, const QString &id) {
    const auto *node = project.node(id);
    return node && !node->archived && project.canvasOf(id) == canvas;
}

}  // namespace

QJsonObject CanvasFile::encodeProject(const Project &project) {
    QJsonArray plans;
    for (const auto &plan : project.plans_) plans.append(QJsonObject{{"id", plan.first}, {"name", plan.second}});

    QJsonArray nodes;
    QHash<QString, QJsonObject> positions;
    for (const auto &node : project.nodes_) {
        nodes.append(writeNode(node));
        const auto canvas = node.containingCanvas();
        positions[canvas].insert(node.id, writePoint(project.position(canvas, node.id)));
    }
    QJsonObject layouts;
    for (auto it = positions.cbegin(); it != positions.cend(); ++it) layouts.insert(it.key(), it.value());

    QJsonArray dependencies;
    for (const auto &edge : project.edges_) dependencies.append(QJsonObject{{"from", edge.first}, {"to", edge.second}});
    QJsonArray efforts;
    for (const auto &effort : project.efforts_)
        efforts.append(QJsonObject{{"nodeId", effort.nodeId}, {"date", writeDate(effort.date)}, {"days", effort.days}});
    return {{"title", project.title_}, {"plans", plans}, {"nodes", nodes}, {"dependencies", dependencies},
            {"efforts", efforts}, {"positions", layouts}};
}

std::unique_ptr<Project> CanvasFile::decodeProject(const QJsonObject &json, QString *error) {
    const auto invalid = [error](const QString &message) -> std::unique_ptr<Project> {
        fail(error, message);
        return {};
    };
    const auto title = json.value("title").toString();
    if (title.trimmed().isEmpty()) return invalid(QStringLiteral("项目名称为空。"));
    for (const char *key : {"plans", "nodes", "dependencies", "efforts"}) {
        if (!json.value(QLatin1String(key)).isArray())
            return invalid(QStringLiteral("项目字段 %1 应为数组。").arg(QLatin1String(key)));
    }
    if (!json.value("positions").isObject()) return invalid(QStringLiteral("画布坐标格式不正确。"));

    auto project = std::make_unique<Project>();
    project->title_ = title;
    QSet<QString> planIds;
    for (const QJsonValue &value : json.value("plans").toArray()) {
        const auto object = value.toObject();
        const QString id = object.value("id").toString();
        const QString name = object.value("name").toString();
        if (!validId(id) || planIds.contains(id) || name.trimmed().isEmpty())
            return invalid(QStringLiteral("项目包含无效或重复的计划：%1。").arg(id));
        planIds.insert(id);
        project->plans_.append({id, name});
    }
    if (!project->plans_.isEmpty()) project->browsing_.activePlan = project->plans_.first().first;

    QSet<QString> nodeIds;
    const auto nodes = json.value("nodes").toArray();
    for (qsizetype index = 0; index < nodes.size(); ++index) {
        Project::Node node;
        if (!readNode(nodes.at(index).toObject(), node) || nodeIds.contains(node.id)
            || planIds.contains(node.id) || !planIds.contains(node.planId))
            return invalid(QStringLiteral("第 %1 个节点的数据有误，或节点 ID 重复。").arg(index + 1));
        nodeIds.insert(node.id);
        project->nodes_.append(std::move(node));
    }

    for (const QJsonValue &value : json.value("dependencies").toArray()) {
        const auto edge = value.toObject();
        project->edges_.append({edge.value("from").toString(), edge.value("to").toString()});
    }
    project->reindex();
    if (!project->validateRelations(error)) return {};
    for (const auto &node : std::as_const(project->nodes_))
        if (!validHistoryReferences(*project, node)) return invalid(QStringLiteral("任务历史包含无效或跨计划的引用。"));

    for (const QJsonValue &value : json.value("efforts").toArray()) {
        const auto object = value.toObject();
        Project::Effort effort;
        effort.nodeId = object.value("nodeId").toString();
        effort.days = object.value("days").toDouble();
        if (!nodeIds.contains(effort.nodeId) || !readDate(object.value("date"), effort.date) || !effort.date.isValid()
            || !roadmap::detail::validEffortDays(effort.days))
            return invalid(QStringLiteral("项目包含无效的投入记录。"));
        project->efforts_.append(std::move(effort));
    }
    QSet<QString> placed;
    const auto positions = json.value("positions").toObject();
    for (auto scope = positions.begin(); scope != positions.end(); ++scope) {
        if ((!planIds.contains(scope.key()) && !nodeIds.contains(scope.key())) || !scope.value().isObject())
            return invalid(QStringLiteral("画布 %1 的坐标格式不正确。").arg(scope.key()));
        const auto points = scope.value().toObject();
        for (auto point = points.begin(); point != points.end(); ++point) {
            const auto *node = project->node(point.key());
            QPointF position;
            if (!node || node->containingCanvas() != scope.key() || !readPoint(point.value(), position))
                return invalid(QStringLiteral("画布 %1 上节点 %2 的坐标无效。").arg(scope.key(), point.key()));
            placed.insert(node->id);
            project->layout_.place(node->id, position);
        }
    }
    if (placed != nodeIds) return invalid(QStringLiteral("缺少任务在所属画布上的坐标。"));
    project->rebuild();
    return project;
}

CanvasFile CanvasFile::open(const QString &path, QString *error, std::string *reason) {
    LoggingSession::protectFile(path);
    QFile file(path);
    const auto ioFailure = [&](const char *phase) -> CanvasFile {
        if (reason) *reason = "device_error";
        fileFailure("canvas.open", phase, file, error);
        return {};
    };
    if (!file.open(QIODevice::ReadOnly)) return ioFailure("open");
    const auto data = file.readAll();
    if (file.error() != QFileDevice::NoError) return ioFailure("read");

    return decodeDocument(data, error, reason);
}

CanvasFile CanvasFile::decodeDocument(const QByteArray &data, QString *error, std::string *failure) {
    const auto invalid = [error, failure](const char *phase, const char *reason, const QString &message) -> CanvasFile {
        qCCritical(canvasLog, "operation=canvas.open result=failed phase=%s reason=%s", phase, reason);
        if (failure) *failure = reason;
        fail(error, message);
        return {};
    };
    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError)
        return invalid("parse", "invalid_json",
                       QStringLiteral("JSON 在字节 %1 处无法解析。%2").arg(parseError.offset).arg(parseError.errorString()));
    const auto root = document.object();
    if (root.value("format").toString() != QLatin1String(format))
        return invalid("validate", "unsupported_format", QStringLiteral("无法识别画布文件格式。"));
    if (root.value("version").toDouble() != version)
        return invalid("validate", "unsupported_version", QStringLiteral("此画布文件的格式版本不受支持。请打开版本 2 的画布。"));

    CanvasFile result;
    QString projectError;
    result.project = decodeProject(root.value("project").toObject(), &projectError);
    if (!result.project) return invalid("validate", "invalid_project_data", projectError);
    const auto view = root.value("view").toObject();
    const auto activeScope = view.value("activeScope");
    const auto cameras = view.value("cameras");
    const auto lastCanvas = view.value("lastCanvas").toObject();
    const auto selections = view.value("selections").toObject();
    auto &project = *result.project;
    const QString scope = activeScope.toString();
    if (!activeScope.isString() || !(project.hasScope(scope) || (scope.isEmpty() && project.plans_.isEmpty()))
        || !view.value("lastCanvas").isObject() || !view.value("selections").isObject() || !cameras.isObject())
        return invalid("validate", "invalid_view", QStringLiteral("当前计划或视图格式无效。"));
    for (auto it = lastCanvas.begin(); it != lastCanvas.end(); ++it) {
        const QString canvas = it.value().toString();
        if (!project.hasScope(it.key()) || canvasPlan(project, canvas) != it.key())
            return invalid("validate", "invalid_view", QStringLiteral("计划 %1 的当前画布无效。").arg(it.key()));
        project.browsing_.lastCanvas.insert(it.key(), canvas);
    }
    for (auto it = selections.begin(); it != selections.end(); ++it) {
        const auto stored = it.value().toObject();
        roadmap::detail::Browsing::Selection selected;
        selected.primary = stored.value("primary").toString();
        for (const auto &value : stored.value("ids").toArray()) {
            const auto id = value.toString();
            if (!validSelection(project, it.key(), id) || selected.ids.contains(id))
                return invalid("validate", "invalid_selection", QStringLiteral("画布 %1 的选中任务无效。").arg(it.key()));
            selected.ids.insert(id);
        }
        if (!selected.ids.contains(selected.primary))
            return invalid("validate", "invalid_selection", QStringLiteral("画布 %1 的主选任务无效。").arg(it.key()));
        project.browsing_.selections.insert(it.key(), selected);
    }
    if (!view.value("listFolds").isObject())
        return invalid("validate", "invalid_list_folds", QStringLiteral("任务清单折叠状态格式无效。"));
    const auto folds = view.value("listFolds").toObject();
    for (auto it = folds.begin(); it != folds.end(); ++it) {
        if (!project.hasScope(it.key()) || !it.value().isArray())
            return invalid("validate", "invalid_list_folds", QStringLiteral("计划 %1 的清单折叠状态无效。").arg(it.key()));
        auto &parents = result.listFolds[it.key()];
        for (const auto &value : it.value().toArray()) {
            const auto id = value.toString();
            if (parents.contains(id) || !foldableInPlan(project, it.key(), id))
                return invalid("validate", "invalid_list_parent",
                               QStringLiteral("计划 %1 的折叠任务 %2 无效或重复。").arg(it.key(), id));
            parents.insert(id);
        }
    }
    project.browsing_.activePlan = scope;
    const auto byScope = cameras.toObject();
    for (auto it = byScope.begin(); it != byScope.end(); ++it) {
        const auto camera = it.value().toObject();
        Camera state;
        state.scale = camera.value("scale").toDouble();
        if (canvasPlan(project, it.key()).isEmpty() || !roadmap::detail::validScale(state.scale)
            || !readPoint(camera.value("center"), state.center))
            return invalid("validate", "invalid_camera",
                           QStringLiteral("画布 %1 的缩放或平移数据无效。").arg(it.key()));
        result.cameras.insert(it.key(), state);
    }
    qCInfo(canvasLog, "operation=canvas.open result=success");
    return result;
}

bool CanvasFile::save(const QString &path, const Project &project,
                      const QHash<QString, Camera> &cameras, QString *error, SaveMode mode,
                      const roadmap::detail::ListFolds &listFolds) {
    LoggingSession::protectFile(path);
    const char *operation = mode == SaveMode::SaveAs ? "canvas.save_as" : "canvas.save";
    const auto json = encodeDocument(project, cameras, listFolds);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return fileFailure(operation, "open", file, error);
    if (file.write(json) != json.size()) return fileFailure(operation, "write", file, error);
    if (!file.commit()) return fileFailure(operation, "commit", file, error);
    qCInfo(canvasLog, "operation=%s result=success", operation);
    return true;
}

QByteArray CanvasFile::encodeDocument(const Project &project, const QHash<QString, Camera> &cameras,
                                      const roadmap::detail::ListFolds &listFolds) {
    QJsonObject byScope;
    for (auto it = cameras.cbegin(); it != cameras.cend(); ++it) {
        if (!canvasPlan(project, it.key()).isEmpty())
            byScope.insert(it.key(), QJsonObject{{"scale", it->scale}, {"center", writePoint(it->center)}});
    }
    QJsonObject lastCanvas, selections, folds;
    for (const auto &plan : project.plans_) {
        const QString canvas = project.browsing_.lastCanvas.value(plan.first, plan.first);
        lastCanvas.insert(plan.first, canvasPlan(project, canvas) == plan.first ? canvas : plan.first);
        QStringList parents;
        for (const auto &id : listFolds.value(plan.first))
            if (foldableInPlan(project, plan.first, id)) parents.append(id);
        if (!parents.isEmpty()) {
            std::sort(parents.begin(), parents.end());
            folds.insert(plan.first, QJsonArray::fromStringList(parents));
        }
    }
    for (auto it = project.browsing_.selections.cbegin(); it != project.browsing_.selections.cend(); ++it) {
        auto ids = it->ids.values();
        std::sort(ids.begin(), ids.end());
        selections.insert(it.key(), QJsonObject{{"primary", it->primary}, {"ids", QJsonArray::fromStringList(ids)}});
    }
    const QJsonObject view{{"activeScope", project.browsing_.activePlan}, {"lastCanvas", lastCanvas},
                           {"selections", selections}, {"cameras", byScope}, {"listFolds", folds}};
    const QJsonObject root{{"format", QLatin1String(format)}, {"version", version},
                           {"project", encodeProject(project)}, {"view", view}};
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}
