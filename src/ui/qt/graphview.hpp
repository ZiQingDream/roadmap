#pragma once

#include "presenter.hpp"
#include "theme.hpp"
#include "shortcuts.hpp"

#include <QtNodes/Definitions>

#include <QGraphicsView>
#include <QHash>
#include <QSet>
#include <QTimer>

#include <functional>
#include <memory>

enum class MoveTarget { Choose, Up, Root };
Q_DECLARE_METATYPE(MoveTarget)

class GraphModel;
class QGraphicsPathItem;
class QImage;
class QRubberBand;

namespace QtNodes {
class BasicGraphicsScene;
class NodeGraphicsObject;
}

class GraphView : public QGraphicsView {
    Q_OBJECT

public:
    using Camera = WorkbenchPresenter::Camera;

    explicit GraphView(WorkbenchPresenter *project, QWidget *parent = nullptr);
    ~GraphView() override;
    std::function<bool()> allowChange;
    void setBindings(const Shortcuts::Bindings &bindings);
    void setTheme(const Theme &theme);
    void sync();
    void setSelected(const QString &id);
    void setHighlight(const QStringList &ids);
    void clearHighlight();
    void centerOnId(const QString &id);
    void fitAll();
    void zoomBy(qreal factor);
    void showReady();
    void fitSelection();
    void resetZoom();
    void restoreCamera(const QTransform &transform, const QPointF &center);
    QPointF cameraCenter() const;
    QHash<QString, Camera> cameras() const;
    void restoreCameras(QHash<QString, Camera> cameras);
    QImage renderCanvas();
    QPointF newNodePosition(const QString &parent = {}) const;
    QStringList highlightedIds() const { return highlight_; }
    void showDependencies(const QString &id, bool upstream);
    void arrangeSelection(Qt::Orientation axis, bool distribute);
    void relayout();
    bool hasSampleLayout() const;
    void restoreSampleLayout();

    int selectionCount() const { return selectedIds_.size(); }
    int movableSelectionCount() const;
    int nodeCount() const;
    int edgeCount() const;

signals:
    void nodeSelected(const QString &id);
    void nodeEditRequested(const QString &id);
    void enterRequested(const QString &id);
    void moveRequested(const QString &id, MoveTarget action);
    void milestoneRequested(const QString &id, bool marked);
    void dependencyAddRequested(const QString &from, const QString &to);
    void dependencyRemoveRequested(const QString &from, const QString &to);
    void zoomChanged(qreal scale);
    void selectionCountChanged();
    void nodeCreateRequested(const QString &kind, const QString &parent, const QPointF &point);
    void followRequested(const QString &id);
    void locateRequested(const QString &id);
    void interactionMessage(const QString &message);

protected:
    void drawBackground(QPainter *painter, const QRectF &rect) override;
    void drawForeground(QPainter *painter, const QRectF &rect) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    bool viewportEvent(QEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    Shortcuts::Bindings bindings_ = Shortcuts::resolve({});
    QtNodes::NodeGraphicsObject *nodeAt(const QPoint &pos) const;
    const QtNodes::NodeGraphicsObject *portNodeAt(const QPoint &pos, QtNodes::PortType type) const;
    enum class Gesture { Idle, RightPending, Pan, Box, Move, Connect, Enter };

    enum class Selection { Restore, Pick, Inspect };
    bool selectNodes(QSet<QString> ids, const QString &primary, Selection action = Selection::Pick);
    QString nearestNode(const QPointF &origin, const QPointF &direction = {}) const;
    QHash<QString, QPointF> selectedPositions() const;
    void showContextMenu(const QPoint &pos, bool keyboard = false);
    void updateConnectionDrag(const QPoint &pos);
    void cancelGesture();
    void applyDefaultView();
    void applyCanvasCamera();
    void centerCamera(const QPointF &position);
    void zoomAt(qreal scale, const QPoint &anchor);
    QRectF contentBounds() const;
    void fitBounds(const QRectF &bounds);

    WorkbenchPresenter *project_ = nullptr;
    Theme theme_;
    QString canvas_;
    QString selected_;
    QSet<QString> selectedIds_;
    QStringList highlight_;
    QHash<QString, Camera> cameras_;
    bool renderingImage_ = false;
    std::unique_ptr<GraphModel> model_;
    std::unique_ptr<QtNodes::BasicGraphicsScene> graphScene_;
    QString connectionCandidate_;
    WorkbenchPresenter::DependencyRejection connectionIssue_;
    QString pendingDependency_;
    QGraphicsPathItem *connectionPreview_ = nullptr;
    QRubberBand *rubberBand_ = nullptr;
    Gesture gesture_ = Gesture::Idle;
    QTimer panDelay_;
    QTimer clickDelay_;
    QString pendingClick_;
    QPoint pressPos_;
    QPointF panOrigin_;
    QString pressedNode_;
    QHash<QString, QPointF> dragPositions_;
    bool dragStarted_ = false;
    bool extendSelection_ = false;
    bool ready_ = false;
};
