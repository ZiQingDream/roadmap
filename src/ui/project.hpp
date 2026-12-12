#pragma once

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

class QJsonObject;

class Project : public QObject {
    Q_OBJECT

public:
    struct History {
        QString message;
        QDateTime at;
    };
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
        QString milestoneId;
        QString kind;
        QString status;
        QDate originalDue;
        QDate startDate;
        QDate endDate;
        QDate followUp;
        QDate completedOn;
        bool riskAccepted = false;
        bool archived = false;
        QVector<History> history;
    };
    struct Analysis {
        QString status;
        bool risk = false;
        bool derivedRisk = false;
        QStringList blockers;
        QStringList riskSources;
        QStringList children;
        QStringList members;
        int done = 0;
        int total = 0;
        bool canConfirm = false;
        bool overdue = false;
        bool conflict = false;
        bool leaf = true;
    };
    struct FollowRow {
        QString id;
        QString group;
        QStringList reasons;
        QDate date;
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
        QString milestoneId;
        bool milestoneEditable = false;
    };

    enum class StatusResult { Ok, Blocked, Rejected };

    enum class InitialContent { Empty, Sample };
    explicit Project(InitialContent content = InitialContent::Empty, QObject *parent = nullptr);

    QString title() const { return title_; }
    QDate today() const { return today_; }
    QString scope() const { return scope_; }
    QString scopeTitle() const;
    bool hasScope(const QString &scope) const;
    void setScope(const QString &scope);
    QVector<QPair<QString, QString>> plans() const { return plans_; }
    QString createPlan(const QString &name, QString *error);

    QString selectedId() const { return selectedId_; }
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
    QStringList successors(const QString &id) const;
    bool edgeConflict(const QString &from, const QString &to) const;
    struct DependencyRejection {
        const char *reason = nullptr;
        QString message;
        explicit operator bool() const { return reason != nullptr; }
    };
    DependencyRejection checkDependency(const QString &from, const QString &to) const;
    QString dependencyError(const QString &from, const QString &to) const { return checkDependency(from, to).message; }
    QVector<QString> search(const QString &query) const;
    void moveNodes(const QString &scope, const QHash<QString, QPointF> &positions, const QString &label);

    QVector<FollowRow> followUps(const QString &scope) const;
    Metrics metrics(const QString &scope) const;
    QVector<QString> listIds(const QString &scope) const;
    QVector<QString> timelineIds(const QString &scope) const;
    QString focusMilestone(const QString &planId) const;

    bool folded(const QString &id) const { return !expanded_.contains(id); }
    void toggleFold(const QString &id);
    void reveal(const QString &id);

    bool editNode(const QString &id, const Edit &edit, QString *error);
    QString createNode(const QString &title, const QString &kind, const QString &plan, const QString &parent,
                       const QString &canvas, const QPointF &position, QString *error);
    bool addEdge(const QString &from, const QString &to, QString *error);
    bool removeEdge(const QString &from, const QString &to, QString *error);
    StatusResult setStatus(const QString &id, const QString &status, bool force, QStringList *blockers, QString *error);
    bool confirmMilestone(const QString &id, QString *error);
    bool recordFollowUp(const QString &id, const QString &result, const QDate &next, bool clearNext,
                        const QDate &effortDate, double effortDays, QString *error);
    void reset();
    QJsonObject toJson() const;
    static std::unique_ptr<Project> fromJson(const QJsonObject &json, QString *error);
    void replaceWith(Project &&project);
    QString undoText() const;
    QString redoText() const;
    bool undo(QString *error);
    bool redo(QString *error);

signals:
    void changed();
    void selectionChanged(const QString &id);
    void undoStateChanged();

private:
    void loadSample();
    void rebuild();
    using NodeState = QPair<QString, bool>;
    using StateChanges = QHash<QString, QPair<NodeState, NodeState>>;
    void normalize(const QHash<QString, NodeState> *beforeCommand = nullptr);
    void normalizeCommand(StateChanges &changes, const QString &historyPrefix = {});
    void remember(const QString &id, const QString &message);
    bool introducesCycle(const QVector<QPair<QString, QString>> &edges, QStringList *path) const;
    QVector<QPair<QString, QString>> constraintEdges(const QString &overrideId, const QString &overrideMilestone) const;
    bool inScope(const Node &node, const QString &scope) const;
    QString layoutKey(const QString &scope, const QString &id) const;
    using CommandReplay = std::function<const char *(bool, QString *)>;
    void recordCommand(const QString &label, const char *operation, const QString &context, CommandReplay replay);
    bool replayCommand(bool undoing, QString *error);
    bool changeDependency(const QString &from, const QString &to, bool present, QString *error);
    QPointF freePosition(const QString &scope, const QString &plan, const QPointF &start) const;

    QString title_ = QStringLiteral("未命名项目");
    QDate today_;
    QString scope_;
    QString selectedId_;
    QVector<QPair<QString, QString>> plans_;
    QVector<Node> nodes_;
    QVector<QPair<QString, QString>> edges_;
    QVector<Effort> efforts_;
    QHash<QString, Analysis> analysis_;
    QSet<QString> conflictEdges_;
    QSet<QString> expanded_;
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
