#pragma once

#include <QtNodes/AbstractGraphModel>

#include <QHash>
#include <QPointF>
#include <QSize>
#include <QStringList>

#include <unordered_map>

class Project;

class GraphModel final : public QtNodes::AbstractGraphModel {
public:
    static constexpr QSize taskSize{174, 105};
    static constexpr QSize milestoneSize{188, 112};

    struct Card {
        QString id;
        QString planId;
        QString title;
        QString kind;
        QString originPlan;
        QStringList badges;
        QString dates;
        QString due;
        QString owner;
        QString progress;
        bool milestone = false;
        bool external = false;
        bool parent = false;
        bool foldable = false;
        bool folded = false;

        QSize size() const { return milestone ? milestoneSize : taskSize; }
    };

    explicit GraphModel(Project &project);
    void sync(const QString &scope);
    QtNodes::NodeId nodeId(const QString &id) const;
    const Card &card(QtNodes::NodeId id) const;
    int nodeCount() const { return int(nodes_.size()); }
    int edgeCount() const { return edgeCount_; }
    void previewPosition(QtNodes::NodeId id, const QPointF &position);

    std::unordered_set<QtNodes::NodeId> allNodeIds() const override;
    std::unordered_set<QtNodes::ConnectionId> allConnectionIds(QtNodes::NodeId id) const override;
    std::unordered_set<QtNodes::ConnectionId> connections(QtNodes::NodeId id, QtNodes::PortType type,
                                                        QtNodes::PortIndex index) const override;
    bool connectionExists(QtNodes::ConnectionId id) const override;
    bool nodeExists(QtNodes::NodeId id) const override;
    QVariant nodeData(QtNodes::NodeId id, QtNodes::NodeRole role) const override;
    bool setNodeData(QtNodes::NodeId id, QtNodes::NodeRole role, QVariant value) override;

    // Structural edits are submitted through the project UI.
    QtNodes::NodeId newNodeId() override { return QtNodes::InvalidNodeId; }
    QtNodes::NodeId addNode(QString) override { return QtNodes::InvalidNodeId; }
    bool connectionPossible(QtNodes::ConnectionId) const override { return false; }
    bool detachPossible(QtNodes::ConnectionId) const override { return false; }
    void addConnection(QtNodes::ConnectionId) override {}
    bool deleteConnection(QtNodes::ConnectionId) override { return false; }
    bool deleteNode(QtNodes::NodeId) override { return false; }
    QVariant portData(QtNodes::NodeId, QtNodes::PortType, QtNodes::PortIndex, QtNodes::PortRole) const override { return {}; }
    bool setPortData(QtNodes::NodeId, QtNodes::PortType, QtNodes::PortIndex, const QVariant &,
                     QtNodes::PortRole) override { return false; }

private:
    struct Node {
        Card card;
        QPointF position;
        QtNodes::NodeId anchor = QtNodes::InvalidNodeId;
        QPointF anchorOffset;
        std::unordered_set<QtNodes::ConnectionId> edges;
    };

    void placeExternalNodes(const QVector<QString> &ids);

    Project &project_;
    QString scope_;
    QHash<QString, QtNodes::NodeId> ids_;
    std::unordered_map<QtNodes::NodeId, Node> nodes_;
    int edgeCount_ = 0;
};
