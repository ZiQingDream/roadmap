#pragma once

#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QPointF>
#include <QSet>
#include <QVector>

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

    explicit Project(QObject *parent = nullptr);

    QString title() const { return title_; }
    QDate today() const { return today_; }
    QString scope() const { return scope_; }
    QString scopeTitle() const;
    void setScope(const QString &scope);
    QVector<QPair<QString, QString>> plans() const { return plans_; }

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
    void setPosition(const QString &scope, const QString &id, const QPointF &pos);
    QStringList explicitNeighbors(const QString &id) const;
    QStringList predecessors(const QString &id) const;
    QStringList successors(const QString &id) const;
    bool edgeConflict(const QString &from, const QString &to) const;

    QVector<FollowRow> followUps(const QString &scope) const;
    Metrics metrics(const QString &scope) const;
    QVector<QString> listIds(const QString &scope) const;
    QVector<QString> timelineIds(const QString &scope) const;
    QString focusMilestone(const QString &planId) const;

    bool folded(const QString &id) const { return !expanded_.contains(id); }
    void toggleFold(const QString &id);
    void reveal(const QString &id);

    bool editNode(const QString &id, const Edit &edit, QString *error);
    bool addEdge(const QString &from, const QString &to, QString *error);
    bool removeEdge(const QString &from, const QString &to, QString *error);
    StatusResult setStatus(const QString &id, const QString &status, bool force, QStringList *blockers, QString *error);
    bool confirmMilestone(const QString &id, QString *error);
    bool recordFollowUp(const QString &id, const QString &result, const QDate &next, bool clearNext,
                        const QDate &effortDate, double effortDays, QString *error);
    void reset();

signals:
    void changed();
    void selectionChanged(const QString &id);

private:
    void loadSample();
    void rebuild();
    void normalize();
    void remember(const QString &id, const QString &message);
    bool introducesCycle(const QVector<QPair<QString, QString>> &edges, QStringList *path) const;
    QVector<QPair<QString, QString>> constraintEdges(const QString &overrideId, const QString &overrideMilestone) const;
    bool inScope(const Node &node, const QString &scope) const;
    QString layoutKey(const QString &scope, const QString &id) const;

    QString title_ = QStringLiteral("产品发布");
    QDate today_;
    QString scope_ = QStringLiteral("release");
    QString selectedId_;
    QVector<QPair<QString, QString>> plans_;
    QVector<Node> nodes_;
    QVector<QPair<QString, QString>> edges_;
    QVector<Effort> efforts_;
    QHash<QString, Analysis> analysis_;
    QSet<QString> conflictEdges_;
    QSet<QString> expanded_;
    QHash<QString, QPointF> positions_;
};
