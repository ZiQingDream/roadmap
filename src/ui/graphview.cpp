#include "graphview.hpp"

#include "compat.hpp"
#include "graphmodel.hpp"
#include "project.hpp"

#include <QtNodes/AbstractConnectionPainter>
#include <QtNodes/AbstractNodePainter>
#include <QtNodes/BasicGraphicsScene>
#include <QtNodes/internal/ConnectionGraphicsObject.hpp>
#include <QtNodes/internal/NodeGraphicsObject.hpp>

#include <QContextMenuEvent>
#include <QFontMetrics>
#include <QGraphicsPathItem>
#include <QGraphicsRectItem>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QLineF>
#include <QMenu>
#include <QPainter>
#include <QScopedValueRollback>
#include <QStyleOptionGraphicsItem>
#include <QToolTip>
#include <QUndoStack>

#include <cmath>

namespace {
using namespace QtNodes;

constexpr qreal kCardWidth = GraphModel::cardSize.width();
constexpr qreal kCardHeight = GraphModel::cardSize.height();

QPointF cardPort(PortType type) {
    return QPointF(type == PortType::Out ? kCardWidth : 0, kCardHeight / 2);
}

QRectF foldButton() {
    return QRectF(kCardWidth - 36, 8, 28, 28);
}

class CardGeometry final : public AbstractNodeGeometry {
public:
    using AbstractNodeGeometry::AbstractNodeGeometry;

    QRectF boundingRect(NodeId) const override { return QRectF(-14, -6, kCardWidth + 28, kCardHeight + 12); }
    QSize size(NodeId) const override { return GraphModel::cardSize; }
    void recomputeSize(NodeId) const override {}
    QPointF portPosition(NodeId, PortType type, PortIndex) const override { return cardPort(type); }
    PortIndex checkPortHit(NodeId, PortType, QPointF) const override { return InvalidPortIndex; }
    QPointF portTextPosition(NodeId, PortType, PortIndex) const override { return {}; }
    QPointF captionPosition(NodeId) const override { return {}; }
    QRectF captionRect(NodeId) const override { return {}; }
    QPointF labelPosition(NodeId) const override { return {}; }
    QRectF labelRect(NodeId) const override { return {}; }
    QPointF widgetPosition(NodeId) const override { return {}; }
    QRect resizeHandleRect(NodeId) const override { return {}; }
    int getPortSpacing() override { return 0; }
};

class CardPainter final : public AbstractNodePainter {
public:
    CardPainter(const GraphModel &model, const Theme &theme, const QStringList &highlight)
        : model_(model), theme_(theme), highlight_(highlight) {}

    void paint(QPainter *painter, NodeGraphicsObject &node) const override;

private:
    const GraphModel &model_;
    const Theme &theme_;
    const QStringList &highlight_;
};

void CardPainter::paint(QPainter *painter, NodeGraphicsObject &node) const {
    const auto &card = model_.card(node.nodeId());
    const bool highlighted = highlight_.contains(card.id);
    painter->setRenderHint(QPainter::Antialiasing);
    const qreal lod = QStyleOptionGraphicsItem::levelOfDetailFromTransform(painter->worldTransform());
    const QRectF bounds(0, 0, kCardWidth, kCardHeight);
    const QColor border = node.isSelected() ? theme_.interactive : highlighted ? theme_.focus
                           : card.external ? theme_.cross
                           : card.milestone ? theme_.focus
                                        : theme_.outline;
    painter->setPen(QPen(border, node.isSelected() || highlighted ? 2.0 : 1.0, card.external ? Qt::DashLine : Qt::SolidLine));
    painter->setBrush(theme_.surface);
    painter->drawRoundedRect(bounds.adjusted(1, 1, -1, -1), 8, 8);

    const qreal portRadius = qBound<qreal>(4.5, 3.8 / lod, 12);
    QPen portPen(theme_.interactive, 1.5);
    portPen.setCosmetic(true);
    painter->setPen(portPen);
    painter->setBrush(theme_.surface);
    painter->drawEllipse(cardPort(PortType::In), portRadius, portRadius);
    painter->setBrush(theme_.interactive);
    painter->drawEllipse(cardPort(PortType::Out), portRadius, portRadius);

    QRectF glyph(12, 12, 32, 32);
    painter->setPen(Qt::NoPen);
    painter->setBrush(card.external ? (theme_.dark ? QColor("#2E2448") : QColor("#EFE7FC"))
                      : card.milestone ? (theme_.dark ? QColor("#243456") : QColor("#E8EDFF"))
                                   : theme_.sidebar);
    painter->drawRoundedRect(glyph, 8, 8);
    painter->setPen(QPen(card.external ? theme_.reference : card.milestone ? theme_.focus : theme_.muted, 1.6));
    painter->setBrush(Qt::NoBrush);
    if (card.milestone) {
        QPolygonF diamond;
        const QPointF center = glyph.center();
        diamond << QPointF(center.x(), center.y() - 8) << QPointF(center.x() + 8, center.y())
                << QPointF(center.x(), center.y() + 8) << QPointF(center.x() - 8, center.y());
        painter->drawPolygon(diamond);
    } else {
        painter->drawRoundedRect(QRectF(glyph.center().x() - 7, glyph.center().y() - 7, 14, 14), 3, 3);
    }
    if (lod < 0.22) return;

    painter->setPen(theme_.text);
    QFont titleFont = appFont(12, QFont::Medium);
    painter->setFont(titleFont);
    const QFontMetrics titleMetrics(titleFont);
    const qreal titleWidth = kCardWidth - 52 - (card.foldable ? 28 : 12);
    painter->drawText(QRectF(52, 8, titleWidth, 20), Qt::AlignLeft | Qt::AlignVCenter,
                      titleMetrics.elidedText(card.title, Qt::ElideRight, int(titleWidth)));
    if (lod < 0.4) return;

    painter->setPen(card.external ? theme_.reference : theme_.muted);
    QFont caption = appFont(10.5);
    painter->setFont(caption);
    const QFontMetrics captionMetrics(caption);
    painter->drawText(QRectF(52, 28, titleWidth, 16), Qt::AlignLeft | Qt::AlignVCenter,
                      captionMetrics.elidedText(card.kind, Qt::ElideRight, int(titleWidth)));
    if (card.external) {
        painter->drawText(QRectF(52, 43, titleWidth, 14), Qt::AlignLeft | Qt::AlignVCenter,
                          captionMetrics.elidedText(card.originPlan, Qt::ElideRight, int(titleWidth)));
    }
    if (card.foldable) {
        painter->setPen(QPen(theme_.muted, 1.4));
        const QRectF fold = foldButton();
        const QPointF c = fold.center();
        QPolygonF chevron;
        if (card.folded) chevron << QPointF(c.x() - 5, c.y() - 3) << QPointF(c.x() + 5, c.y() - 3) << QPointF(c.x(), c.y() + 4);
        else chevron << QPointF(c.x() - 5, c.y() + 3) << QPointF(c.x() + 5, c.y() + 3) << QPointF(c.x(), c.y() - 4);
        painter->setBrush(theme_.muted);
        painter->drawPolygon(chevron);
    }
    if (lod < 0.55) return;

    qreal x = 12;
    const qreal badgeY = 58;
    for (const QString &badge : card.badges) {
        QColor ink = theme_.muted;
        QColor fill = theme_.sidebar;
        if (badge == QLatin1String("已完成") || badge == QLatin1String("已确认") || badge == QLatin1String("可开始")) {
            ink = theme_.success;
            fill = theme_.successSoft;
        } else if (badge == QLatin1String("进行中")) {
            ink = theme_.interactive;
            fill = theme_.soft;
        } else if (badge.startsWith(QStringLiteral("等待")) || badge == QLatin1String("待确认") || badge.contains(QStringLiteral("风险"))) {
            ink = theme_.warning;
            fill = theme_.warningSoft;
        } else if (badge == QLatin1String("已逾期") || badge == QLatin1String("日期冲突")) {
            ink = theme_.danger;
            fill = theme_.dangerSoft;
        }
        const int textWidth = captionMetrics.horizontalAdvance(badge);
        const qreal width = qMin<qreal>(textWidth + 14, kCardWidth - 24 - x);
        if (width < 28) break;
        painter->setPen(Qt::NoPen);
        painter->setBrush(fill);
        painter->drawRoundedRect(QRectF(x, badgeY, width, 22), 5, 5);
        painter->setPen(ink);
        painter->drawText(QRectF(x + 6, badgeY, width - 12, 22), Qt::AlignVCenter | Qt::AlignLeft,
                          captionMetrics.elidedText(badge, Qt::ElideRight, int(width - 12)));
        x += width + 4;
    }

    painter->setPen(theme_.text);
    painter->setFont(caption);
    painter->drawText(QRectF(12, 85, kCardWidth - 24, 17), Qt::AlignLeft | Qt::AlignVCenter,
                      captionMetrics.elidedText(card.dates, Qt::ElideRight, int(kCardWidth - 24)));
    painter->setPen(theme_.muted);
    const int progressWidth = captionMetrics.horizontalAdvance(card.progress);
    const int ownerWidth = int(kCardWidth - 24) - (progressWidth > 0 ? progressWidth + 8 : 0);
    painter->drawText(QRectF(12, 103, ownerWidth, 17), Qt::AlignLeft | Qt::AlignVCenter,
                      captionMetrics.elidedText(card.owner, Qt::ElideRight, ownerWidth));
    painter->drawText(QRectF(kCardWidth - 12 - progressWidth, 103, progressWidth, 17),
                      Qt::AlignRight | Qt::AlignVCenter, card.progress);
}

class EdgePainter final : public AbstractConnectionPainter {
public:
    EdgePainter(const Project &project, const GraphModel &model, const Theme &theme,
                const QStringList &highlight, const QString &selected)
        : project_(project), model_(model), theme_(theme), highlight_(highlight), selected_(selected) {}

    void paint(QPainter *painter, const ConnectionGraphicsObject &edge) const override {
        const auto &id = edge.connectionId();
        const auto &source = model_.card(id.outNodeId);
        const auto &target = model_.card(id.inNodeId);
        const bool cross = source.planId != target.planId;
        const bool conflict = project_.edgeConflict(source.id, target.id);
        const bool hot = (highlight_.contains(source.id) && highlight_.contains(target.id))
                      || (selected_ == source.id && highlight_.contains(target.id))
                      || (selected_ == target.id && highlight_.contains(source.id));
        const QColor color = conflict ? theme_.conflict : cross ? theme_.cross : hot ? theme_.focus : theme_.link;
        QPen pen(color, hot ? 2.2 : 1.6, cross || conflict ? Qt::DashLine : Qt::SolidLine);
        pen.setCosmetic(true);
        const QPainterPath path = curve(edge);
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(path);

        const QPointF end = path.currentPosition();
        const QPointF delta = end - path.pointAtPercent(0.98);
        const qreal length = std::hypot(delta.x(), delta.y());
        if (length == 0) return;
        const QPointF along = delta / length;
        const QPointF across(-along.y(), along.x());
        QPolygonF arrow;
        arrow << end << end - 9 * along + 5 * across << end - 9 * along - 5 * across;
        painter->setPen(Qt::NoPen);
        painter->setBrush(color);
        painter->drawPolygon(arrow);
    }

    QPainterPath getPainterStroke(const ConnectionGraphicsObject &edge) const override {
        QPainterPathStroker stroker;
        stroker.setWidth(10);
        return stroker.createStroke(curve(edge));
    }

private:
    static QPainterPath curve(const ConnectionGraphicsObject &edge) {
        const auto [first, second] = edge.pointsC1C2();
        QPainterPath path(edge.endPoint(PortType::Out));
        path.cubicTo(first, second, edge.endPoint(PortType::In));
        return path;
    }

    const Project &project_;
    const GraphModel &model_;
    const Theme &theme_;
    const QStringList &highlight_;
    const QString &selected_;
};

}  // namespace

GraphView::GraphView(Project *project, QWidget *parent)
    : QGraphicsView(parent), project_(project), theme_(Theme::light()), model_(std::make_unique<GraphModel>(*project)),
      graphScene_(std::make_unique<BasicGraphicsScene>(*model_)) {
    graphScene_->setNodeGeometry(std::make_unique<CardGeometry>(*model_));
    graphScene_->setNodePainter(std::make_unique<CardPainter>(*model_, theme_, highlight_));
    graphScene_->setConnectionPainter(std::make_unique<EdgePainter>(*project_, *model_, theme_, highlight_, selected_));
    graphScene_->setGroupingEnabled(false);
    setScene(graphScene_.get());
    setFrameShape(QFrame::NoFrame);
    setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    setTransformationAnchor(AnchorUnderMouse);
    setResizeAnchor(AnchorViewCenter);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(QStringLiteral("路线图画布"));
    connect(graphScene_.get(), &QGraphicsScene::selectionChanged, this, [this] {
        if (guard_) return;
        const auto selected = graphScene_->selectedNodes();
        emit nodeSelected(selected.empty() ? QString() : model_->card(selected.front()->nodeId()).id);
    });
}

GraphView::~GraphView() {
    disconnect(graphScene_.get(), nullptr, this, nullptr);
    setScene(nullptr);
}

void GraphView::setTheme(const Theme &theme) {
    theme_ = theme;
    sync();
}

void GraphView::applyDefaultView() {
    const QString focus = project_->focusMilestone(scope_ == QLatin1String("all") ? QStringLiteral("release") : scope_);
    auto *node = graphScene_->nodeGraphicsObject(model_->nodeId(focus));
    if (scope_ != QLatin1String("all") && node) {
        resetTransform();
        centerCamera(node->sceneBoundingRect().center());
    } else {
        fitAll();
    }
    cameras_.insert(scope_, transform());
    centers_.insert(scope_, mapToScene(viewport()->rect().center()));
    emit zoomChanged(transform().m11());
}

void GraphView::showReady() {
    ready_ = viewport()->width() >= 160 && viewport()->height() >= 160;
    if (!ready_) return;
    cameras_.remove(scope_);
    applyDefaultView();
}

void GraphView::sync() {
    cancelConnectionDrag();
    const QString next = project_->scope();
    const bool first = scope_.isEmpty();
    const bool switching = !first && next != scope_;
    if (ready_ && !first) {
        cameras_.insert(scope_, transform());
        centers_.insert(scope_, mapToScene(viewport()->rect().center()));
    }
    const QTransform keptTransform = transform();
    const QPointF keptCenter = mapToScene(viewport()->rect().center());
    scope_ = next;
    {
        const QScopedValueRollback<bool> updating(guard_, true);
        graphScene_->undoStack().clear();
        model_->sync(scope_);
        drawPlanZones();
        for (NodeId id : model_->allNodeIds()) {
            auto *node = graphScene_->nodeGraphicsObject(id);
            node->setCacheMode(QGraphicsItem::NoCache);
            node->setFlag(QGraphicsItem::ItemIsMovable, !model_->card(id).external);
            for (const auto &edge : model_->connections(id, PortType::Out, 0)) {
                graphScene_->connectionGraphicsObject(edge)->setAcceptedMouseButtons(Qt::NoButton);
            }
        }
        QRectF bounds = scene()->itemsBoundingRect().adjusted(-160, -120, 160, 120);
        bounds.setWidth(qMax<qreal>(800, bounds.width()));
        bounds.setHeight(qMax<qreal>(500, bounds.height()));
        scene()->setSceneRect(bounds);
        setSceneRect(bounds);
        setSelected(selected_);
    }
    if (!ready_) {
        resetTransform();
        emit zoomChanged(1);
        return;
    }
    if (switching && cameras_.contains(next)) {
        setTransform(cameras_.value(next));
        centerCamera(centers_.value(next));
    } else if (!switching && !first) {
        setTransform(keptTransform);
        centerCamera(keptCenter);
    } else {
        applyDefaultView();
    }
    emit zoomChanged(transform().m11());
}

void GraphView::setSelected(const QString &id) {
    selected_ = id;
    const QScopedValueRollback<bool> updating(guard_, true);
    graphScene_->clearSelection();
    if (auto *node = graphScene_->nodeGraphicsObject(model_->nodeId(id))) node->setSelected(true);
    graphScene_->update();
}

void GraphView::setHighlight(const QStringList &ids) {
    highlight_ = ids;
    graphScene_->update();
}

void GraphView::clearHighlight() {
    highlight_.clear();
    graphScene_->update();
}

void GraphView::centerOnId(const QString &id) {
    if (auto *node = graphScene_->nodeGraphicsObject(model_->nodeId(id))) {
        centerCamera(node->sceneBoundingRect().center());
    }
}

void GraphView::centerCamera(const QPointF &position) {
    QRectF visible = mapToScene(viewport()->rect()).boundingRect();
    visible.moveCenter(position);
    if (!sceneRect().contains(visible)) setSceneRect(sceneRect().united(visible.adjusted(-4, -4, 4, 4)));
    centerOn(position);
}

void GraphView::zoomBy(qreal factor) {
    const qreal next = transform().m11() * factor;
    if (next < 0.2 || next > 2.4) return;
    scale(factor, factor);
    cameras_.insert(scope_, transform());
    emit zoomChanged(transform().m11());
}

void GraphView::fitAll() {
    if (!scene() || scene()->itemsBoundingRect().isEmpty()) return;
    if (viewport()->width() < 160 || viewport()->height() < 160) return;
    fitInView(scene()->itemsBoundingRect().adjusted(-48, -48, 48, 48), Qt::KeepAspectRatio);
    if (transform().m11() > 1.0) {
        const QPointF center = mapToScene(viewport()->rect().center());
        resetTransform();
        centerCamera(center);
    }
    cameras_.insert(scope_, transform());
    emit zoomChanged(transform().m11());
}

void GraphView::drawPlanZones() {
    if (scope_ != QLatin1String("all")) return;

    QHash<QString, QRectF> planBounds;
    for (const NodeId id : model_->allNodeIds()) {
        auto *node = graphScene_->nodeGraphicsObject(id);
        const QString &planId = model_->card(id).planId;
        planBounds[planId] |= QRectF(node->pos(), GraphModel::cardSize);
    }

    bool alternate = false;
    for (const auto &plan : project_->plans()) {
        const QRectF bounds = planBounds.value(plan.first);
        if (!bounds.isEmpty()) {
            const QRectF area = bounds.adjusted(-24, -48, 24, 24);
            auto *zone = graphScene_->addRect(area, QPen(theme_.outline, 1), alternate ? theme_.zoneAlt : theme_.zone);
            zone->setZValue(-3);
            auto *label = graphScene_->addSimpleText(plan.second, appFont(13.5, QFont::Medium));
            label->setBrush(alternate ? theme_.zoneTextAlt : theme_.zoneText);
            label->setPos(area.left() + 16, area.top() + 12);
            label->setZValue(-2);
        }
        alternate = !alternate;
    }
}

NodeGraphicsObject *GraphView::nodeAt(const QPoint &pos) const {
    for (auto *item : items(pos)) {
        if (auto *node = qgraphicsitem_cast<NodeGraphicsObject *>(item)) return node;
    }
    return nullptr;
}

const NodeGraphicsObject *GraphView::portNodeAt(const QPoint &pos, PortType type) const {
    constexpr int hitRadius = 9;
    const QRect search = QRect(pos, QSize(1, 1)).adjusted(-hitRadius, -hitRadius, hitRadius, hitRadius);
    const auto *top = nodeAt(pos);
    const NodeGraphicsObject *nearest = nullptr;
    qreal distance = hitRadius + 1;
    for (auto *item : items(search, Qt::IntersectsItemBoundingRect)) {
        const auto *node = qgraphicsitem_cast<NodeGraphicsObject *>(item);
        if (!node || (top && node != top)) continue;
        const QPoint point = mapFromScene(node->mapToScene(cardPort(type)));
        const qreal length = QLineF(point, pos).length();
        if (length <= hitRadius && length < distance) {
            nearest = node;
            distance = length;
        }
    }
    return nearest;
}

void GraphView::updateConnectionDrag(const QPoint &pos) {
    const auto *source = graphScene_->nodeGraphicsObject(model_->nodeId(connectionSource_));
    const auto *target = portNodeAt(pos, PortType::In);
    const QPointF start = source->mapToScene(cardPort(PortType::Out));
    const QPointF end = target ? target->mapToScene(cardPort(PortType::In)) : mapToScene(pos);
    const qreal offset = qBound<qreal>(28, std::abs(end.x() - start.x()) / 2, 140);
    QPainterPath path(start);
    path.cubicTo(start + QPointF(offset, 0), end - QPointF(offset, 0), end);
    QPen pen(theme_.interactive, 2, target ? Qt::SolidLine : Qt::DashLine);
    pen.setCosmetic(true);
    connectionPreview_->setPen(pen);
    connectionPreview_->setPath(path);
}

void GraphView::cancelConnectionDrag() {
    if (!connectionPreview_) return;
    delete connectionPreview_;
    connectionPreview_ = nullptr;
    connectionSource_.clear();
    unsetCursor();
}

void GraphView::drawBackground(QPainter *painter, const QRectF &rect) {
    painter->fillRect(rect, theme_.canvas);
    if (transform().m11() < 0.45) return;
    painter->setPen(Qt::NoPen);
    painter->setBrush(theme_.dot);
    const int step = 20;
    const int left = int(std::floor(rect.left() / step) * step);
    const int top = int(std::floor(rect.top() / step) * step);
    for (int y = top; y < rect.bottom(); y += step) {
        for (int x = left; x < rect.right(); x += step) painter->drawEllipse(QPointF(x, y), 1.1, 1.1);
    }
}

bool GraphView::viewportEvent(QEvent *event) {
    if (event->type() == QEvent::UngrabMouse || event->type() == QEvent::Hide) cancelConnectionDrag();
    if (event->type() == QEvent::ToolTip) {
        const auto *help = static_cast<QHelpEvent *>(event);
        if (portNodeAt(help->pos(), PortType::Out)) {
            QToolTip::showText(help->globalPos(), QStringLiteral("拖到后续节点的左侧连接点"), viewport());
            return true;
        }
        if (portNodeAt(help->pos(), PortType::In)) {
            QToolTip::showText(help->globalPos(), QStringLiteral("接收前置节点的连线"), viewport());
            return true;
        }
        if (const auto *node = nodeAt(help->pos())) {
            const auto &card = model_->card(node->nodeId());
            QStringList lines{card.title, card.kind, card.originPlan, card.badges.join(QStringLiteral(" · ")),
                              card.dates, card.owner, card.progress, QStringLiteral("双击编辑节点，选中后也可按 F2")};
            lines.removeAll(QString());
            QToolTip::showText(help->globalPos(), lines.join(QLatin1Char('\n')), viewport());
            return true;
        }
    }
    return QGraphicsView::viewportEvent(event);
}

void GraphView::contextMenuEvent(QContextMenuEvent *event) {
    if (event->reason() != QContextMenuEvent::Mouse || nodeAt(event->pos())) {
        QGraphicsView::contextMenuEvent(event);
        return;
    }
    const QRect search = QRect(event->pos(), QSize(1, 1)).adjusted(-3, -3, 3, 3);
    QMenu menu(this);
    QHash<QAction *, QPair<QString, QString>> choices;
    for (auto *item : items(search)) {
        const auto *edge = qgraphicsitem_cast<ConnectionGraphicsObject *>(item);
        if (!edge) continue;
        const auto id = edge->connectionId();
        const auto &from = model_->card(id.outNodeId);
        const auto &to = model_->card(id.inNodeId);
        auto *remove = menu.addAction(QStringLiteral("删除 %1 → %2").arg(from.title, to.title));
        choices.insert(remove, qMakePair(from.id, to.id));
    }
    if (choices.isEmpty()) {
        QGraphicsView::contextMenuEvent(event);
        return;
    }
    if (auto *action = menu.exec(event->globalPos())) {
        const auto edge = choices.value(action);
        emit dependencyRemoveRequested(edge.first, edge.second);
    }
    event->accept();
}

void GraphView::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Escape && connectionPreview_) {
        cancelConnectionDrag();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_F2 && model_->nodeExists(model_->nodeId(selected_))) {
        const QString id = selected_;
        emit nodeEditRequested(id);
        event->accept();
        return;
    }
    QGraphicsView::keyPressEvent(event);
}

void GraphView::wheelEvent(QWheelEvent *event) {
    if (event->angleDelta().y() != 0) zoomBy(event->angleDelta().y() > 0 ? 1.12 : 1.0 / 1.12);
    event->accept();
}

void GraphView::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        const QPoint pos = eventPos(event);
        if (const auto *source = portNodeAt(pos, PortType::Out)) {
            setFocus(Qt::MouseFocusReason);
            connectionSource_ = model_->card(source->nodeId()).id;
            connectionPreview_ = graphScene_->addPath(QPainterPath());
            connectionPreview_->setZValue(2);
            connectionPreview_->setAcceptedMouseButtons(Qt::NoButton);
            setCursor(Qt::CrossCursor);
            updateConnectionDrag(pos);
            event->accept();
            return;
        }
        auto *node = nodeAt(pos);
        if (!node) {
            panning_ = true;
            panOrigin_ = pos;
            setCursor(Qt::ClosedHandCursor);
            event->accept();
            return;
        }

        const auto &card = model_->card(node->nodeId());
        if (transform().m11() >= 0.4 && card.foldable && foldButton().contains(node->mapFromScene(mapToScene(pos)))) {
            const QString id = card.id;
            project_->toggleFold(id);
            event->accept();
            return;
        }
    }
    QGraphicsView::mousePressEvent(event);
}

void GraphView::mouseDoubleClickEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        const QPoint pos = eventPos(event);
        if (const auto *node = nodeAt(pos)) {
            const auto &card = model_->card(node->nodeId());
            const bool onFold = transform().m11() >= 0.4 && card.foldable
                && foldButton().contains(node->mapFromScene(mapToScene(pos)));
            const QString id = card.id;
            if (!onFold && !portNodeAt(pos, PortType::In) && !portNodeAt(pos, PortType::Out)) emit nodeEditRequested(id);
            event->accept();
            return;
        }
    }
    QGraphicsView::mouseDoubleClickEvent(event);
}

void GraphView::mouseMoveEvent(QMouseEvent *event) {
    if (connectionPreview_) {
        updateConnectionDrag(eventPos(event));
        event->accept();
        return;
    }
    if (panning_) {
        const QPoint delta = eventPos(event) - panOrigin_;
        panOrigin_ = eventPos(event);
        centerCamera(mapToScene(viewport()->rect().center() - delta));
        event->accept();
        return;
    }
    QGraphicsView::mouseMoveEvent(event);
}

void GraphView::mouseReleaseEvent(QMouseEvent *event) {
    if (connectionPreview_ && event->button() == Qt::LeftButton) {
        const QString from = connectionSource_;
        const auto *target = portNodeAt(eventPos(event), PortType::In);
        const QString to = target ? model_->card(target->nodeId()).id : QString();
        cancelConnectionDrag();
        if (!to.isEmpty()) emit dependencyAddRequested(from, to);
        event->accept();
        return;
    }
    if (panning_ && event->button() == Qt::LeftButton) {
        panning_ = false;
        unsetCursor();
        event->accept();
        return;
    }
    QGraphicsView::mouseReleaseEvent(event);
    graphScene_->undoStack().clear();
}
