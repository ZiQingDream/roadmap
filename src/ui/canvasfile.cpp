#include "canvasfile.hpp"
#include "../logging.hpp"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QSaveFile>

#include <cmath>
#include <limits>
#include <utility>

namespace {

Q_LOGGING_CATEGORY(canvasLog, "roadmap.canvas")

constexpr auto format = "roadmap-canvas";
constexpr int version = 1;
const QLatin1String legacyOverview("all");

constexpr struct {
    const char *key;
    QString Project::Node::*field;
} nodeStrings[] = {
    {"id", &Project::Node::id}, {"title", &Project::Node::title}, {"planId", &Project::Node::planId},
    {"owner", &Project::Node::owner}, {"notes", &Project::Node::notes}, {"parentId", &Project::Node::parentId},
    {"milestoneId", &Project::Node::milestoneId}, {"kind", &Project::Node::kind}, {"status", &Project::Node::status},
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
    return date.isValid();
}

QJsonObject writePoint(const QPointF &point) {
    return {{"x", point.x()}, {"y", point.y()}};
}

bool readPoint(const QJsonValue &value, QPointF &point) {
    const QJsonObject object = value.toObject();
    const double invalid = std::numeric_limits<double>::quiet_NaN();
    const double x = object.value("x").toDouble(invalid);
    const double y = object.value("y").toDouble(invalid);
    // Leave room for the graph extents and zoom in QGraphicsView's integer scroll ranges.
    constexpr double limit = std::numeric_limits<int>::max() / 4.0;
    if (!(std::abs(x) <= limit && std::abs(y) <= limit)) return false;
    point = QPointF(x, y);
    return true;
}

bool validId(const QString &id) {
    return !id.trimmed().isEmpty() && id != legacyOverview && !id.contains(QLatin1Char('|')) && !id.contains(QLatin1Char('>'));
}

QJsonObject writeNode(const Project::Node &node) {
    QJsonArray history;
    for (const auto &entry : node.history)
        history.append(QJsonObject{{"message", entry.message}, {"at", entry.at.toUTC().toString(Qt::ISODateWithMs)}});
    QJsonObject object{{"riskAccepted", node.riskAccepted}, {"archived", node.archived}, {"history", history}};
    for (const auto &field : nodeStrings) object.insert(QLatin1String(field.key), node.*field.field);
    for (const auto &field : nodeDates) object.insert(QLatin1String(field.key), writeDate(node.*field.field));
    return object;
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
    const bool task = node.kind == QLatin1String("task")
        && (node.status == QLatin1String("todo") || node.status == QLatin1String("doing") || node.status == QLatin1String("done"));
    const bool milestone = node.kind == QLatin1String("milestone")
        && (node.status == QLatin1String("pending") || node.status == QLatin1String("confirmed"));
    if (!task && !milestone) return false;

    const auto riskAccepted = object.value("riskAccepted");
    const auto archived = object.value("archived");
    const auto history = object.value("history");
    if (!riskAccepted.isBool() || !archived.isBool() || !history.isArray()) return false;
    node.riskAccepted = riskAccepted.toBool();
    node.archived = archived.toBool();
    for (const QJsonValue &value : history.toArray()) {
        const auto entry = value.toObject();
        const auto message = entry.value("message");
        const auto at = QDateTime::fromString(entry.value("at").toString(), Qt::ISODateWithMs);
        if (!message.isString() || !at.isValid()) return false;
        node.history.append({message.toString(), at.toLocalTime()});
    }
    return true;
}

}  // namespace

QJsonObject Project::toJson() const {
    QJsonArray plans;
    for (const auto &plan : plans_) plans.append(QJsonObject{{"id", plan.first}, {"name", plan.second}});

    QJsonArray nodes;
    QHash<QString, QJsonObject> positions;
    for (const auto &node : nodes_) {
        nodes.append(writeNode(node));
        positions[node.planId].insert(node.id, writePoint(position(node.planId, node.id)));
    }
    QJsonObject layouts;
    for (auto it = positions.cbegin(); it != positions.cend(); ++it) layouts.insert(it.key(), it.value());

    QJsonArray dependencies;
    for (const auto &edge : edges_) dependencies.append(QJsonObject{{"from", edge.first}, {"to", edge.second}});
    QJsonArray efforts;
    for (const auto &effort : efforts_)
        efforts.append(QJsonObject{{"nodeId", effort.nodeId}, {"date", writeDate(effort.date)}, {"days", effort.days}});
    QStringList expanded = expanded_.values();
    expanded.sort(Qt::CaseSensitive);
    return {{"title", title_}, {"plans", plans}, {"nodes", nodes}, {"dependencies", dependencies},
            {"efforts", efforts}, {"positions", layouts}, {"expanded", QJsonArray::fromStringList(expanded)}};
}

std::unique_ptr<Project> Project::fromJson(const QJsonObject &json, QString *error) {
    const auto invalid = [error](const QString &message) -> std::unique_ptr<Project> {
        fail(error, message);
        return {};
    };
    const auto title = json.value("title").toString();
    if (title.trimmed().isEmpty()) return invalid(QStringLiteral("项目名称为空。"));
    for (const char *key : {"plans", "nodes", "dependencies", "efforts", "expanded"}) {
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
    if (!project->plans_.isEmpty()) project->scope_ = project->plans_.first().first;

    QSet<QString> nodeIds;
    const auto nodes = json.value("nodes").toArray();
    for (qsizetype index = 0; index < nodes.size(); ++index) {
        Node node;
        if (!readNode(nodes.at(index).toObject(), node) || nodeIds.contains(node.id)
            || project->hasScope(node.id) || !planIds.contains(node.planId))
            return invalid(QStringLiteral("第 %1 个节点的数据有误，或节点 ID 重复。").arg(index + 1));
        nodeIds.insert(node.id);
        project->nodes_.append(std::move(node));
    }

    QHash<QString, const Node *> byId;
    for (const Node &node : std::as_const(project->nodes_)) byId.insert(node.id, &node);
    for (const Node &node : std::as_const(project->nodes_)) {
        if (!node.parentId.isEmpty()) {
            const Node *parent = byId.value(node.parentId);
            if (!parent || parent->kind != QLatin1String("task") || node.kind != QLatin1String("task")
                || parent->planId != node.planId || (!node.archived && parent->archived))
                return invalid(QStringLiteral("节点 %1 的父任务无效。").arg(node.id));
        }
        if (!node.milestoneId.isEmpty()) {
            const Node *milestone = byId.value(node.milestoneId);
            if (!milestone || milestone->kind != QLatin1String("milestone") || node.kind != QLatin1String("task")
                || (!node.archived && milestone->archived))
                return invalid(QStringLiteral("节点 %1 的所属里程碑无效。").arg(node.id));
        }
    }

    for (const QJsonValue &value : json.value("dependencies").toArray()) {
        const auto object = value.toObject();
        const auto from = byId.value(object.value("from").toString());
        const auto to = byId.value(object.value("to").toString());
        if (!from || !to || from->archived || to->archived || project->edges_.contains({from->id, to->id}))
            return invalid(QStringLiteral("项目包含无效或重复的显式依赖。"));
        project->edges_.append({from->id, to->id});
    }
    auto constraints = project->constraintEdges({}, {});
    for (const Node &node : std::as_const(project->nodes_)) {
        if (node.archived && !node.parentId.isEmpty()) constraints.append({node.id, node.parentId});
    }
    QStringList cycle;
    if (project->introducesCycle(constraints, &cycle))
        return invalid(QStringLiteral("项目包含循环关系：%1。").arg(cycle.join(QStringLiteral(" → "))));

    for (const QJsonValue &value : json.value("efforts").toArray()) {
        const auto object = value.toObject();
        Effort effort;
        effort.nodeId = object.value("nodeId").toString();
        effort.days = object.value("days").toDouble();
        if (!byId.contains(effort.nodeId) || !readDate(object.value("date"), effort.date) || !effort.date.isValid()
            || !std::isfinite(effort.days) || effort.days <= 0)
            return invalid(QStringLiteral("项目包含无效的投入记录。"));
        project->efforts_.append(std::move(effort));
    }
    for (const QJsonValue &value : json.value("expanded").toArray()) {
        const QString id = value.toString();
        if (!byId.contains(id)) return invalid(QStringLiteral("折叠状态引用了未知节点：%1。").arg(id));
        project->expanded_.insert(id);
    }
    const auto positions = json.value("positions").toObject();
    for (auto scope = positions.begin(); scope != positions.end(); ++scope) {
        if (scope.key() == legacyOverview) continue;
        if (!project->hasScope(scope.key()) || !scope.value().isObject())
            return invalid(QStringLiteral("画布 %1 的坐标格式不正确。").arg(scope.key()));
        const auto points = scope.value().toObject();
        for (auto point = points.begin(); point != points.end(); ++point) {
            const Node *node = byId.value(point.key());
            QPointF position;
            if (!node || project->isExternal(scope.key(), node->id) || !readPoint(point.value(), position))
                return invalid(QStringLiteral("画布 %1 上节点 %2 的坐标无效。").arg(scope.key(), point.key()));
            project->setPosition(scope.key(), node->id, position);
        }
    }
    project->rebuild();
    return project;
}

CanvasFile CanvasFile::open(const QString &path, QString *error) {
    LoggingSession::protectFile(path);
    const auto invalid = [error](const char *phase, const char *reason, const QString &message) -> CanvasFile {
        qCCritical(canvasLog, "operation=canvas.open result=failed phase=%s reason=%s", phase, reason);
        fail(error, message);
        return {};
    };
    QFile file(path);
    const auto ioFailure = [&](const char *phase) -> CanvasFile {
        fileFailure("canvas.open", phase, file, error);
        return {};
    };
    if (!file.open(QIODevice::ReadOnly)) return ioFailure("open");
    const auto data = file.readAll();
    if (file.error() != QFileDevice::NoError) return ioFailure("read");

    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError)
        return invalid("parse", "invalid_json",
                       QStringLiteral("JSON 在字节 %1 处无法解析。%2").arg(parseError.offset).arg(parseError.errorString()));
    const auto root = document.object();
    if (root.value("format").toString() != QLatin1String(format))
        return invalid("validate", "unsupported_format", QStringLiteral("无法识别画布文件格式。"));
    if (root.value("version").toDouble() != version)
        return invalid("validate", "unsupported_version", QStringLiteral("此画布文件的格式版本不受支持。"));

    CanvasFile result;
    QString projectError;
    result.project = Project::fromJson(root.value("project").toObject(), &projectError);
    if (!result.project) return invalid("validate", "invalid_project_data", projectError);
    const auto view = root.value("view").toObject();
    const auto activeScope = view.value("activeScope");
    const auto selectedId = view.value("selectedId");
    const auto cameras = view.value("cameras");
    QString scope = activeScope.toString();
    const bool validScope = activeScope.isString() && (scope == legacyOverview
        || result.project->hasScope(scope) || (scope.isEmpty() && result.project->scope().isEmpty()));
    if (!validScope || !selectedId.isString() || !cameras.isObject())
        return invalid("validate", "invalid_view", QStringLiteral("当前画布或视角数据无效。"));
    const Project::Node *selected = nullptr;
    if (!selectedId.toString().isEmpty()) {
        selected = result.project->node(selectedId.toString());
        if (!selected || selected->archived)
            return invalid("validate", "invalid_selection", QStringLiteral("当前选中的节点无效。"));
    }
    if (scope == legacyOverview) scope = selected ? selected->planId : result.project->scope();
    result.project->setScope(scope);
    result.project->setSelectedId(selectedId.toString());
    const auto byScope = cameras.toObject();
    for (auto it = byScope.begin(); it != byScope.end(); ++it) {
        if (it.key() == legacyOverview) continue;
        const auto camera = it.value().toObject();
        GraphView::Camera state;
        state.scale = camera.value("scale").toDouble();
        constexpr qreal minimumScale = 1.0 / std::numeric_limits<int>::max();
        if (!result.project->hasScope(it.key()) || !(state.scale >= minimumScale && state.scale <= 2.4)
            || !readPoint(camera.value("center"), state.center))
            return invalid("validate", "invalid_camera",
                           QStringLiteral("画布 %1 的缩放或平移数据无效。").arg(it.key()));
        result.cameras.insert(it.key(), state);
    }
    qCInfo(canvasLog, "operation=canvas.open result=success");
    return result;
}

bool CanvasFile::save(const QString &path, const Project &project,
                      const QHash<QString, GraphView::Camera> &cameras, QString *error, SaveMode mode) {
    LoggingSession::protectFile(path);
    const char *operation = mode == SaveMode::SaveAs ? "canvas.save_as" : "canvas.save";
    QJsonObject byScope;
    for (auto it = cameras.cbegin(); it != cameras.cend(); ++it) {
        if (project.hasScope(it.key()))
            byScope.insert(it.key(), QJsonObject{{"scale", it->scale}, {"center", writePoint(it->center)}});
    }
    const QJsonObject view{{"activeScope", project.scope()}, {"selectedId", project.selectedId()}, {"cameras", byScope}};
    const QJsonObject root{{"format", QLatin1String(format)}, {"version", version},
                           {"project", project.toJson()}, {"view", view}};
    const QByteArray json = QJsonDocument(root).toJson(QJsonDocument::Indented);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return fileFailure(operation, "open", file, error);
    if (file.write(json) != json.size()) return fileFailure(operation, "write", file, error);
    if (!file.commit()) return fileFailure(operation, "commit", file, error);
    qCInfo(canvasLog, "operation=%s result=success", operation);
    return true;
}
