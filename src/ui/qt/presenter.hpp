#pragma once

#include <roadmap/application.hpp>
#include "status.hpp"

#include <QDate>
#include <QHash>
#include <QObject>
#include <QPointF>
#include <QSet>
#include <QStringList>

#include <map>

// Qt's read model. Never retain pointers to these display values across a business change.
class WorkbenchPresenter final : public QObject {
    Q_OBJECT

public:
    using InitialContent = roadmap::InitialContent;
    explicit WorkbenchPresenter(InitialContent content = InitialContent::Empty);
    explicit WorkbenchPresenter(roadmap::Session session);
    struct Camera { qreal scale = 1; QPointF center; };
    using Cameras = QHash<QString, Camera>;
    using ListFolds = QHash<QString, QSet<QString>>;
    struct Selection { QString primary; QSet<QString> ids; };
    struct ListFoldState {
        QSet<QString> collapsed;
        QSet<QString> filteredCollapsed;
        quint64 filterSession = 0;
    };
    struct ListMoveState { ListFoldState before, after; };
    struct Analysis {
        QString status;
        bool risk, derivedRisk;
        QStringList blockers, riskSources, children;
        int done, total;
        bool overdue, conflict, leaf;
    };
    struct Node {
        QString id, title, planId, owner, notes, parentId;
        bool milestone;
        QDate originalDue, startDate, endDate, followUp, completedOn;
        bool riskAccepted, archived;
        Analysis analysis;
    };
    struct Edit {
        QString title, owner, notes;
        QDate originalDue, startDate, endDate, followUp;
        bool milestone = false;
        QString status;
    };
    struct Metrics {
        int completeDone, completeTotal, lateDone, lateTotal;
        double effort;
        QDate periodStart, periodEnd, weekStart, observed;
        QString scopeTitle;
    };
    struct DependencyRejection {
        QByteArray reason;
        QString message;
        explicit operator bool() const { return !reason.isEmpty(); }
    };
    struct SplitImpact {
        QString parentStatus;
        QStringList waiting, completed;
        std::string token;
    };

    enum class Decision { Cancel, Accept, Discard };
    class Editor {
    public:
        virtual ~Editor() = default;
        virtual bool hasDraft() const = 0;
        virtual Decision askAboutDraft() = 0;
        virtual bool submitDraft() = 0;
        virtual void discardDraft() = 0;
        virtual Decision askAboutProject() = 0;
        virtual bool saveCanvas(bool choosePath) = 0;
    };
    bool resolveDraft(Editor &editor) const;
    bool canClose(Editor &editor) const;
    bool openCanvas(const QString &path, Editor &editor, QString *error);

    QString filePath() const;
    void setMaxTaskDepth(int limit);
    int deepestTaskDepth() const { return session_->deepestTaskDepth(); }
    QString creationError(const QString &parent) const;
    bool dirty() const { return session_->dirty(); }
    void reset();
    static roadmap::Session open(const QString &path, QString *error);
    bool save(const QString &path, bool saveAs, const Cameras &cameras, const ListFolds &folds, QString *error);
    Cameras cameras() const;
    ListFolds listFolds() const;

    QString title() const { return title_; }
    QDate today() const { return today_; }
    QString scope() const;
    QString scopeTitle() const { return planName(scope()); }
    QString canvas() const;
    QString canvasOf(const QString &id) const;
    bool hasScope(const QString &id) const;
    void setCanvas(const QString &id);
    void setScope(const QString &id);
    QVector<QPair<QString, QString>> plans() const { return plans_; }
    QString planName(const QString &id) const;
    Selection selection() const;
    QString selectedId() const { return selection().primary; }
    QString inspectedId() const { return inspectedId_.isEmpty() ? selectedId() : inspectedId_; }
    void inspectTask(const QString &id);
    void previewTask(const QString &id);
    void setSelection(Selection selection);
    void setSelectedId(const QString &id);
    const Node *node(const QString &id) const;
    Analysis analysisOf(const QString &id) const;
    QString statusLabel(const QString &id) const;
    StatusTone tone(const QString &id) const;
    void prepareList(const QString &scope) const;
    QStringList statusBadges(const QString &id, bool compact = false) const;
    std::vector<roadmap::History> history(const QString &id) const;
    QString path(const QString &id) const;
    QVector<QString> search(const QString &text) const;
    QVector<QString> listIds(const QString &scope) const;
    QVector<QString> canvasIds(const QString &scope) const;
    QVector<QString> timelineIds(const QString &scope) const;
    QStringList explicitNeighbors(const QString &id) const;
    QStringList predecessors(const QString &id) const;
    QStringList successors(const QString &id) const;
    QVector<QPair<QString, QString>> inheritedPredecessors(const QString &id) const;
    bool edgeConflict(const QString &from, const QString &to) const;
    DependencyRejection checkDependency(const QString &from, const QString &to) const;
    std::vector<roadmap::FollowUp> followUps(const QString &plan) const;
    Metrics metrics(const QString &scope) const;
    QString focusMilestone(const QString &plan) const;

    QString createPlan(const QString &name, QString *error);
    std::optional<SplitImpact> splitImpact(const QString &parentId, const QString &movingId = {}, QString *error = nullptr) const;
    QString createNode(const QString &title, const QString &kind, const QString &plan, const QString &parent,
                       const QPointF &position, QString *error, const Edit *defaults = nullptr,
                       const std::string &confirmation = {});
    bool moveBranch(const QString &id, const QString &target, const QPointF &point, QString *error,
                    std::optional<ListMoveState> folds = {}, const std::string &confirmation = {});
    using ConfirmRisk = std::function<bool(const std::vector<roadmap::Source> &)>;
    bool editNode(const QString &id, const Edit &edit, QString *error, ConfirmRisk confirm = {}, QString *field = nullptr);
    bool setMilestone(const QString &id, bool marked, QString *error);
    bool addEdge(const QString &from, const QString &to, QString *error);
    bool removeEdge(const QString &from, const QString &to, QString *error);
    bool recordFollowUp(const QString &id, const QString &result, const QDate &next, bool clearNext,
                        const QDate &effortDate, double days, QString *error);

    QPointF position(const QString &id) const;
    std::optional<QPointF> samplePosition(const QString &id) const;
    void moveNodes(const QHash<QString, QPointF> &positions, roadmap::LayoutAction action);
    QString undoText() const;
    QString redoText() const;
    bool undo(QString *error);
    bool redo(QString *error);

signals:
    void changed();
    void selectionChanged(const QString &id);
    void undoStateChanged();
    void listMoveReplayed(const QString &planId, const ListFoldState &folds);

private:
    enum class Leave { Cancelled, Proceed, Saved };
    Leave confirmChanges(Editor &editor) const;
    void replace(roadmap::Session session);
    void bind(roadmap::Session session);
    void refreshProject();
    void onChange(const roadmap::Change &change);
    roadmap::Scope queryScope(const QString &scope) const;
    roadmap::Canvas layer(const QString &id) const;
    const roadmap::Relations &relations(const QString &id) const;
    int maxDepth_ = 0;
    roadmap::Session session_;
    std::unique_ptr<roadmap::ISubscription> subscription_;
    QString title_, inspectedId_;
    QDate today_;
    QVector<QPair<QString, QString>> plans_;
    roadmap::ViewState view_;
    mutable std::map<QString, Node> nodes_;
    mutable QSet<QString> cachedLists_;
    mutable std::map<QString, roadmap::Relations> relations_;
    QHash<quint64, ListMoveState> listMoves_;
    quint64 nextMove_ = 0;
};
