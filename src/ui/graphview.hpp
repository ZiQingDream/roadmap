#pragma once

#include "theme.hpp"

#include <QtNodes/Definitions>

#include <QGraphicsView>
#include <QHash>

#include <memory>

class GraphModel;
class Project;
class QGraphicsPathItem;

namespace QtNodes {
class BasicGraphicsScene;
class NodeGraphicsObject;
}

class GraphView : public QGraphicsView {
    Q_OBJECT

public:
    explicit GraphView(Project *project, QWidget *parent = nullptr);
    ~GraphView() override;
    void setTheme(const Theme &theme);
    void sync();
    void setSelected(const QString &id);
    void setHighlight(const QStringList &ids);
    void clearHighlight();
    void centerOnId(const QString &id);
    void fitAll();
    void zoomBy(qreal factor);
    void showReady();

signals:
    void nodeSelected(const QString &id);
    void nodeEditRequested(const QString &id);
    void dependencyAddRequested(const QString &from, const QString &to);
    void dependencyRemoveRequested(const QString &from, const QString &to);
    void zoomChanged(qreal scale);

protected:
    void drawBackground(QPainter *painter, const QRectF &rect) override;
    bool viewportEvent(QEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    QtNodes::NodeGraphicsObject *nodeAt(const QPoint &pos) const;
    const QtNodes::NodeGraphicsObject *portNodeAt(const QPoint &pos, QtNodes::PortType type) const;
    void updateConnectionDrag(const QPoint &pos);
    void cancelConnectionDrag();
    void drawPlanZones();
    void applyDefaultView();
    void centerCamera(const QPointF &position);

    Project *project_ = nullptr;
    Theme theme_;
    QString scope_;
    QString selected_;
    QStringList highlight_;
    QHash<QString, QTransform> cameras_;
    QHash<QString, QPointF> centers_;
    std::unique_ptr<GraphModel> model_;
    std::unique_ptr<QtNodes::BasicGraphicsScene> graphScene_;
    QString connectionSource_;
    QGraphicsPathItem *connectionPreview_ = nullptr;
    bool guard_ = false;
    bool ready_ = false;
    bool panning_ = false;
    QPoint panOrigin_;
};
