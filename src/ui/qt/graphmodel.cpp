#include "graphmodel.hpp"

#include "presenter.hpp"
#include "theme.hpp"

using namespace QtNodes;

GraphModel::GraphModel(WorkbenchPresenter &project) : project_(project) {}

void GraphModel::sync(const QString &canvas) {
    canvas_ = canvas;
    nodes_.clear();
    edgeCount_ = 0;
    const auto ids = project_.canvasIds(canvas_);
    for (const QString &id : ids) {
        const WorkbenchPresenter::Node *item = project_.node(id);
        if (!item) continue;
        if (!ids_.contains(id)) ids_.insert(id, static_cast<NodeId>(ids_.size()));

        Node &node = nodes_[nodeId(id)];
        const WorkbenchPresenter::Analysis info = project_.analysisOf(id);
        Card &card = node.card;
        card.id = id;
        card.title = item->title;
        card.tone = project_.tone(id);
        card.badges = project_.statusBadges(id);
        card.compactBadges = project_.statusBadges(id, true);
        card.milestone = item->milestone;
        card.childCount = info.children.size();
        card.kind = card.milestone ? QStringLiteral("里程碑")
                                   : info.leaf ? QStringLiteral("任务") : QStringLiteral("父任务");
        card.dates = dateRangeText(item->startDate, item->endDate);
        card.due = item->endDate.isValid() ? shortDateText(item->endDate) : QString();
        card.owner = item->owner.isEmpty() ? QStringLiteral("未分配") : item->owner;
        if (card.childCount)
            card.progress = info.total ? QStringLiteral("%1/%2").arg(info.done).arg(info.total) : QStringLiteral("—");
        node.position = project_.position(canvas_, id);
    }

    for (const QString &id : ids) {
        const NodeId from = nodeId(id);
        if (!nodeExists(from)) continue;
        Node &source = nodes_.at(from);
        for (const QString &before : project_.predecessors(id))
            if (!nodeExists(nodeId(before))) ++source.card.crossPredecessors;
        for (const QString &successor : project_.successors(id)) {
            const NodeId to = nodeId(successor);
            if (!nodeExists(to)) {
                ++source.card.crossSuccessors;
                continue;
            }
            Node &target = nodes_.at(to);

            const ConnectionId edge{from, 0, to, 0};
            source.edges.insert(edge);
            target.edges.insert(edge);
            ++edgeCount_;
        }
    }

    emit modelReset();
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
    if (it == nodes_.end() || role != NodeRole::Position || !value.canConvert<QPointF>()) return false;
    const QPointF pos = value.toPointF();
    previewPosition(id, pos);
    return true;
}

void GraphModel::previewPosition(NodeId id, const QPointF &pos) {
    Node &moved = nodes_.at(id);
    moved.position = pos;
    emit nodePositionUpdated(id);
}
