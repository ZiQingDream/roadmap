#include "graphmodel.hpp"

#include "project.hpp"
#include "theme.hpp"

#include <QRectF>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace QtNodes;

GraphModel::GraphModel(Project &project) : project_(project) {}

void GraphModel::sync(const QString &scope) {
    scope_ = scope;
    nodes_.clear();
    edgeCount_ = 0;
    const auto ids = project_.canvasIds(scope_);
    for (const QString &id : ids) {
        const Project::Node *item = project_.node(id);
        if (!item) continue;
        if (!ids_.contains(id)) ids_.insert(id, static_cast<NodeId>(ids_.size()));

        Node &node = nodes_[nodeId(id)];
        const Project::Analysis info = project_.analysisOf(id);
        Card &card = node.card;
        card.id = id;
        card.planId = item->planId;
        card.title = item->title;
        card.badges = project_.statusBadges(id);
        card.milestone = item->kind == QLatin1String("milestone");
        card.external = project_.isExternal(scope_, id);
        card.parent = !info.leaf;
        card.foldable = !card.external && card.parent && scope_ != QLatin1String("all");
        card.folded = project_.folded(id);
        card.kind = card.milestone ? QStringLiteral("里程碑")
                                   : info.leaf ? QStringLiteral("任务") : QStringLiteral("父任务");
        card.dates = dateRangeText(item->startDate, item->endDate);
        card.due = item->endDate.isValid() ? shortDateText(item->endDate) : QString();
        card.owner = item->owner.isEmpty() ? QStringLiteral("未分配") : item->owner;
        if (card.milestone || card.parent)
            card.progress = info.total ? QStringLiteral("%1/%2").arg(info.done).arg(info.total) : QStringLiteral("—");
        node.position = project_.position(scope_, id);
    }

    for (const QString &id : ids) {
        const NodeId from = nodeId(id);
        if (!nodeExists(from)) continue;
        Node &source = nodes_.at(from);
        for (const QString &successor : project_.successors(id)) {
            const NodeId to = nodeId(successor);
            if (!nodeExists(to)) continue;
            Node &target = nodes_.at(to);
            if (source.card.external && target.card.external) continue;

            const ConnectionId edge{from, 0, to, 0};
            source.edges.insert(edge);
            target.edges.insert(edge);
            ++edgeCount_;
        }
    }

    if (scope_ != QLatin1String("all")) placeExternalNodes(ids);
    emit modelReset();
}

void GraphModel::placeExternalNodes(const QVector<QString> &ids) {
    QHash<NodeId, QPointF> defaults;
    QVector<QRectF> occupied;
    for (const QString &id : ids) {
        const NodeId key = nodeId(id);
        const QPointF pos = project_.defaultPosition(scope_, id);
        defaults.insert(key, pos);
        if (!card(key).external) occupied.append(QRectF(nodes_.at(key).position, card(key).size()));
    }

    for (const QString &id : ids) {
        const NodeId key = nodeId(id);
        Node &node = nodes_.at(key);
        if (!node.card.external) continue;

        // Prefer a local successor for an external predecessor, then use the closest default position.
        bool reference = false;
        qreal nearest = std::numeric_limits<qreal>::max();
        for (const ConnectionId &edge : node.edges) {
            const bool incomingToPlan = edge.outNodeId == key;
            if (reference && !incomingToPlan) continue;
            const NodeId neighbor = incomingToPlan ? edge.inNodeId : edge.outNodeId;
            const QPointF delta = defaults.value(neighbor) - defaults.value(key);
            const qreal distance = std::hypot(delta.x(), delta.y());
            if (incomingToPlan != reference || distance < nearest ||
                (distance == nearest && card(neighbor).id < card(node.anchor).id)) {
                node.anchor = neighbor;
                nearest = distance;
                reference = incomingToPlan;
            }
        }

        node.card.kind = reference ? QStringLiteral("引用节点") : QStringLiteral("跨计划后续");
        node.card.originPlan = project_.planName(node.card.planId);
        if (node.anchor == InvalidNodeId) continue;

        const QPointF anchor = nodes_.at(node.anchor).position;
        const qreal column = milestoneSize.width() + 66;
        QPointF offset(reference ? -column : column, reference ? 10 : 50);
        const auto referencePosition = project_.samplePosition(scope_, node.card.id);
        const auto anchorPosition = project_.samplePosition(scope_, card(node.anchor).id);
        if (referencePosition && anchorPosition) {
            const QPointF sampleOffset = *referencePosition - *anchorPosition;
            if (reference ? sampleOffset.x() < 0 : sampleOffset.x() > 0) offset = sampleOffset;
        }
        QPointF pos = anchor + offset;
        while (std::any_of(occupied.cbegin(), occupied.cend(), [&](const QRectF &rect) {
            return rect.intersects(QRectF(pos, node.card.size()).adjusted(-10, -10, 10, 10));
        })) {
            pos.ry() += node.card.size().height() + 25;
        }
        occupied.append(QRectF(pos, node.card.size()));
        node.anchorOffset = pos - anchor;
        node.position = nodes_.at(node.anchor).position + node.anchorOffset;
    }
}

NodeId GraphModel::nodeId(const QString &id) const {
    return ids_.value(id, InvalidNodeId);
}

const GraphModel::Card &GraphModel::card(NodeId id) const {
    return nodes_.at(id).card;
}

std::unordered_set<NodeId> GraphModel::allNodeIds() const {
    std::unordered_set<NodeId> ids;
    ids.reserve(nodes_.size());
    for (const auto &entry : nodes_) ids.insert(entry.first);
    return ids;
}

std::unordered_set<ConnectionId> GraphModel::allConnectionIds(NodeId id) const {
    const auto node = nodes_.find(id);
    return node == nodes_.end() ? std::unordered_set<ConnectionId>{} : node->second.edges;
}

std::unordered_set<ConnectionId> GraphModel::connections(NodeId id, PortType type, PortIndex index) const {
    std::unordered_set<ConnectionId> edges;
    const auto node = nodes_.find(id);
    if (node == nodes_.end() || index != 0 || type == PortType::None) return edges;
    for (const ConnectionId &edge : node->second.edges) {
        if ((type == PortType::Out ? edge.outNodeId : edge.inNodeId) == id) edges.insert(edge);
    }
    return edges;
}

bool GraphModel::connectionExists(ConnectionId id) const {
    const auto node = nodes_.find(id.outNodeId);
    return node != nodes_.end() && node->second.edges.count(id) != 0;
}

bool GraphModel::nodeExists(NodeId id) const {
    return nodes_.count(id) != 0;
}

QVariant GraphModel::nodeData(NodeId id, NodeRole role) const {
    const auto it = nodes_.find(id);
    if (it == nodes_.end()) return {};
    switch (role) {
    case NodeRole::Position: return it->second.position;
    case NodeRole::Size: return it->second.card.size();
    case NodeRole::Caption: return it->second.card.title;
    case NodeRole::InPortCount:
    case NodeRole::OutPortCount: return 1u;
    case NodeRole::Style:
        return QJsonObject{{QStringLiteral("NodeStyle"),
                            QJsonObject{{QStringLiteral("Opacity"), 1.0}, {QStringLiteral("ShadowEnabled"), false}}}};
    default: return {};
    }
}

bool GraphModel::setNodeData(NodeId id, NodeRole role, QVariant value) {
    const auto it = nodes_.find(id);
    if (it == nodes_.end() || role != NodeRole::Position || it->second.card.external || !value.canConvert<QPointF>()) return false;
    const QPointF pos = value.toPointF();
    project_.setPosition(scope_, it->second.card.id, pos);
    previewPosition(id, pos);
    return true;
}

void GraphModel::previewPosition(NodeId id, const QPointF &pos) {
    Node &moved = nodes_.at(id);
    moved.position = pos;
    emit nodePositionUpdated(id);
    for (const ConnectionId &edge : moved.edges) {
        const NodeId other = edge.outNodeId == id ? edge.inNodeId : edge.outNodeId;
        Node &node = nodes_.at(other);
        if (node.anchor != id) continue;
        node.position = pos + node.anchorOffset;
        emit nodePositionUpdated(other);
    }
}
