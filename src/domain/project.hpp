#pragma once

#include "browsing.hpp"
#include <roadmap/snapshots.hpp>

#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QPointF>
#include <QSet>
#include <QVector>

#include <functional>
#include <memory>
#include <optional>

class Project : public QObject {
    Q_OBJECT

public:
    using History = roadmap::History;
    using Event = roadmap::HistoryType;
    using Replay = roadmap::Replay;
    struct Effort {
        QString nodeId;
        QDate date;
        double days = 0;
    };
    struct Node {
        QString id;
        QString title;
        QString planId;
        QString owner;
        QString notes;
        QString parentId;
        bool milestone = false;
        QString status;
        QDate originalDue;
        QDate startDate;
        QDate endDate;
        QDate followUp;
        QDate completedOn;
        bool riskAccepted = false;
        bool archived = false;
        QVector<History> history;

        QString containingCanvas() const { return parentId.isEmpty() ? planId : parentId; }
    };
    struct Analysis {
        QString status;
        bool risk = false;
        bool derivedRisk = false;
        QStringList blockers;
        QStringList riskSources;
        QStringList children;
        int done = 0;
        int total = 0;
        bool overdue = false;
        bool conflict = false;
        bool leaf = true;
    };
    struct Metrics {
        int completeDone = 0;
        int completeTotal = 0;
        int lateDone = 0;
        int lateTotal = 0;
        double effort = 0;
        QDate periodStart;
        QDate periodEnd;
        QDate weekStart;
        QDate observed;
        QString scopeTitle;
    };
    struct Edit {
        QString title;
        QString owner;
        QString notes;
        QDate originalDue;
        QDate startDate;
        QDate endDate;
        QDate followUp;
        bool milestone = false;
        QString status;
        bool force = false;
    };

    enum class StatusResult { Ok, Blocked, Rejected };

    enum class InitialContent { Empty, Sample };
    explicit Project(InitialContent content = InitialContent::Empty, QObject *parent = nullptr);

    QString title() const { return title_; }
    QDate today() const { return today_; }
    QString scope() const { return browsing_.activePlan; }
    QString scopeTitle() const;
    QString canvas() const { return browsing_.canvas(); }
    void setCanvas(const QString &canvas);
    QString canvasOf(const QString &id) const;
    QString path(const QString &id) const;
    bool hasScope(const QString &scope) const;
    void setScope(const QString &scope);
    QVector<QPair<QString, QString>> plans() const { return plans_; }
    QString createPlan(const QString &name, QString *error);

    using Selection = roadmap::detail::Browsing::Selection;
    roadmap::detail::Browsing &browsing() { return browsing_; }
    const roadmap::detail::Browsing &browsing() const { return browsing_; }
    Selection selection() const { return browsing_.selections.value(canvas()); }
    QString selectedId() const { return selection().primary; }
    QString inspectedId() const { return inspectedId_.isEmpty() ? selectedId() : inspectedId_; }
    void inspectTask(const QString &id);
    void previewTask(const QString &id);
    void setSelection(Selection selection);
    void setSelectedId(const QString &id);

    const Node *node(const QString &id) const;
    Node *node(const QString &id);
    Analysis analysisOf(const QString &id) const;
    QString planName(const QString &planId) const;
    QString statusLabel(const QString &id) const;
    QStringList statusBadges(const QString &id) const;

    QVector<QString> canvasIds(const QString &scope) const;
    bool isExternal(const QString &scope, const QString &id) const;
    bool visibleOnCanvas(const QString &scope, const QString &id) const;
    QPointF position(const QString &scope, const QString &id) const;
    QPointF defaultPosition(const QString &scope, const QString &id) const;
    std::optional<QPointF> samplePosition(const QString &scope, const QString &id) const;
    void setPosition(const QString &scope, const QString &id, const QPointF &pos);
    QStringList explicitNeighbors(const QString &id) const;
    QStringList predecessors(const QString &id) const;
    // Pairs of prerequisite ID and the ancestor where that prerequisite was declared.
    QVector<QPair<QString, QString>> inheritedPredecessors(const QString &id) const;
    QStringList successors(const QString &id) const;
    bool edgeConflict(const QString &from, const QString &to) const;
    struct DependencyRejection {
        const char *reason = nullptr;
        QString message;
        QStringList path;
        explicit operator bool() const { return reason != nullptr; }
    };
    bool validateRelations(QString *error) const;
    DependencyRejection checkDependency(const QString &from, const QString &to) const;
    DependencyRejection checkBranchMove(const QString &id, const QString &target) const;
    QString dependencyError(const QString &from, const QString &to) const { return checkDependency(from, to).message; }
    QVector<QString> search(const QString &query, const QString &plan) const;
    struct SplitImpact {
        QString parentStatus;
        QStringList waiting;
        QStringList completed;
    };
    std::optional<SplitImpact> splitImpact(const QString &parentId, const QString &movingId = {}) const;
    using ListFolds = QHash<QString, QSet<QString>>;
    struct ListFoldState {
        QSet<QString> collapsed;
        QSet<QString> filteredCollapsed;
        quint64 filterSession = 0;
    };
    struct ListMoveState {
        ListFoldState before;
        ListFoldState after;
    };
    bool moveBranch(const QString &id, const QString &destinationCanvas, const QPointF &targetPosition,
                    QString *error, std::optional<ListMoveState> listState = std::nullopt);
    void moveNodes(const QString &scope, const QHash<QString, QPointF> &positions, const QString &label);

    std::vector<roadmap::FollowUp> followUps(const QString &scope) const;
    Metrics metrics(const QString &scope) const;
    QVector<QString> listIds(const QString &scope) const;
    QVector<QString> timelineIds(const QString &scope) const;
    QString focusMilestone(const QString &planId) const;

    bool setMilestone(const QString &id, bool marked, QString *error);
    bool editNode(const QString &id, const Edit &edit, QString *error);
    QString createNode(const QString &title, const QString &kind, const QString &plan, const QString &parent,
                       const QString &canvas, const QPointF &position, QString *error, const Edit *defaults = nullptr);
    bool addEdge(const QString &from, const QString &to, QString *error);
    bool removeEdge(const QString &from, const QString &to, QString *error);
    StatusResult setStatus(const QString &id, const QString &status, bool force, QStringList *blockers, QString *error);
    bool recordFollowUp(const QString &id, const QString &result, const QDate &next, bool clearNext,
                        const QDate &effortDate, double effortDays, QString *error);
    void reset();
    void replaceWith(Project &&project);
    QString undoText() const;
    QString redoText() const;
    bool undo(QString *error);
    bool redo(QString *error);

signals:
    void changed();
    void selectionChanged(const QString &id);
    void undoStateChanged();
    void listMoveReplayed(const ListFoldState &folds);

private:
    friend struct CanvasFile;
    void loadSample();
    void reindex();
    void rebuild();
    void copyGraphTo(Project &preview) const;
    DependencyRejection reparent(const QString &id, const QString &target);
    struct NodeState {
        QString status;
        bool riskAccepted = false;
        QDate completedOn;
        bool operator==(const NodeState &other) const {
            return status == other.status && riskAccepted == other.riskAccepted && completedOn == other.completedOn;
        }
    };
    using StateChanges = QHash<QString, QPair<NodeState, NodeState>>;
    void normalize(const QHash<QString, NodeState> *beforeCommand = nullptr, Replay replay = Replay::None);
    void normalizeCommand(StateChanges &changes, Replay replay = Replay::None);
    void applyStatus(Node &item, const QString &status, bool risk);
    History &remember(const QString &id, Event type, Replay replay = Replay::None,
                      roadmap::HistoryValue before = {}, roadmap::HistoryValue after = {});
    void rememberEdits(const Node &before, const Node &after, Replay replay);
    roadmap::Location location(const QString &canvas) const;
    std::vector<roadmap::HistorySource> riskSources(const QString &id, const QStringList &blockers) const;
    bool introducesCycle(const QVector<QPair<QString, QString>> &edges, QStringList *path) const;
    DependencyRejection checkRelations(const QVector<QPair<QString, QString>> &edges) const;
    bool inScope(const Node &node, const QString &scope) const;
    QString layoutKey(const QString &scope, const QString &id) const;
    using CommandReplay = std::function<const char *(bool, QString *)>;
    void recordCommand(const QString &label, const char *operation, const QString &context, CommandReplay replay);
    bool replayCommand(bool undoing, QString *error);
    bool changeDependency(const QString &from, const QString &to, bool present, QString *error);

    QString title_ = QStringLiteral("未命名项目");
    QDate today_;
    roadmap::detail::Browsing browsing_;
    QString inspectedId_;
    QVector<QPair<QString, QString>> plans_;
    QVector<Node> nodes_;
    QVector<QPair<QString, QString>> edges_;
    QVector<Effort> efforts_;
    // Rows, not addresses: a vector can detach or grow between queries.
    // Append in document order so traversal never depends on hash iteration.
    struct Index {
        QHash<QString, QString> planNames;
        QHash<QString, int> rows;
        QHash<QString, QVector<QString>> children;
        QHash<QString, QStringList> predecessors;
        QHash<QString, QStringList> successors;
    } index_;
    QHash<QString, Analysis> analysis_;
    QSet<QString> conflictEdges_;
    void forgetSelection(const QString &canvas, const QString &id);
    QHash<QString, QPointF> positions_;
    struct Command {
        QString label;
        const char *operation;
        QString context;
        CommandReplay replay;
    };
    QVector<Command> commands_;
    int commandIndex_ = 0;
};
