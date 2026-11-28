#pragma once

#include "project.hpp"
#include "theme.hpp"

#include <QGraphicsObject>
#include <QGraphicsPathItem>
#include <QGraphicsView>

class NodeItem : public QGraphicsObject {
    Q_OBJECT

public:
    NodeItem(const Theme &theme, QString id, QGraphicsItem *parent = nullptr);
    QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;
    QString id() const { return id_; }
    void setCard(const Theme &theme, const QString &title, const QString &kind, const QStringList &badges,
                 const QString &footLeft, const QString &footRight, bool milestone, bool reference,
                 bool foldable, bool highlighted);
    void setFolded(bool folded) { folded_ = folded; update(); }

signals:
    void foldToggled(const QString &id);
    void moved(const QString &id, const QPointF &pos);

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;

private:
    QRectF foldRect() const;
    Theme theme_;
    QString id_;
    QString title_;
    QString kind_;
    QStringList badges_;
    QString footLeft_;
    QString footRight_;
    bool milestone_ = false;
    bool reference_ = false;
    bool foldable_ = false;
    bool folded_ = true;
    bool highlighted_ = false;
};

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
    void zoomChanged(qreal scale);

protected:
    void drawBackground(QPainter *painter, const QRectF &rect) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    void rebuild();
    void updateEdges();
    void applyVisuals();
    void applyDefaultView();

    Project *project_ = nullptr;
    Theme theme_;
    QString scope_;
    QString selected_;
    QStringList highlight_;
    QHash<QString, QTransform> cameras_;
    QHash<QString, QPointF> centers_;
    QHash<QString, NodeItem *> nodes_;
    QVector<QGraphicsPathItem *> edges_;
    bool guard_ = false;
    bool ready_ = false;
    bool panning_ = false;
    QPoint panOrigin_;
};
