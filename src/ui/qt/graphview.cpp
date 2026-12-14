#include "graphview.hpp"

#include "compat.hpp"
#include "graphmodel.hpp"
#include "presenter.hpp"

#include <QtNodes/AbstractConnectionPainter>
#include <QtNodes/AbstractNodePainter>
#include <QtNodes/BasicGraphicsScene>
#include <QtNodes/internal/ConnectionGraphicsObject.hpp>
#include <QtNodes/internal/NodeGraphicsObject.hpp>

#include <QContextMenuEvent>
#include <QFontMetrics>
#include <QGraphicsPathItem>
#include <QHelpEvent>
#include <QImage>
#include <QKeyEvent>
#include <QLineF>
#include <QLoggingCategory>
#include <QMenu>
#include <QPainter>
#include <QRubberBand>
#include <QScopedValueRollback>
#include <QStyleOptionGraphicsItem>
#include <QToolTip>
#include <QUndoStack>

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

Q_LOGGING_CATEGORY(graphLog, "roadmap.graph")
using namespace QtNodes;

constexpr qreal kCardWidth = GraphModel::milestoneSize.width();
constexpr qreal kCardHeight = GraphModel::milestoneSize.height();

QPointF cardPort(const QSize &size, PortType type) {
    return QPointF(type == PortType::Out ? size.width() : 0, size.height() / 2.0);
}

QRectF enterButton(const QSize &size) {
    return QRectF(size.width() - 31, 3, 28, 28);
}

class CardGeometry final : public AbstractNodeGeometry {
public:
    explicit CardGeometry(GraphModel &model) : AbstractNodeGeometry(model), model_(model) {}

    QRectF boundingRect(NodeId id) const override { return QRectF(QPointF(), size(id)).adjusted(-12, -12, 14, 8); }
    QSize size(NodeId id) const override { return model_.card(id).size(); }
    void recomputeSize(NodeId) const override {}
    QPointF portPosition(NodeId id, PortType type, PortIndex) const override { return cardPort(size(id), type); }
    PortIndex checkPortHit(NodeId, PortType, QPointF) const override { return InvalidPortIndex; }
    QPointF portTextPosition(NodeId, PortType, PortIndex) const override { return {}; }
    QPointF captionPosition(NodeId) const override { return {}; }
    QRectF captionRect(NodeId) const override { return {}; }
    QPointF labelPosition(NodeId) const override { return {}; }
    QRectF labelRect(NodeId) const override { return {}; }
    QPointF widgetPosition(NodeId) const override { return {}; }
    QRect resizeHandleRect(NodeId) const override { return {}; }
    int getPortSpacing() override { return 0; }

private:
    GraphModel &model_;
};

class CardPainter final : public AbstractNodePainter {
public:
    CardPainter(const GraphModel &model, const Theme &theme, const QStringList &highlight,
                const QString &pendingDependency, const bool &renderingImage)
        : model_(model), theme_(theme), highlight_(highlight), pendingDependency_(pendingDependency),
          renderingImage_(renderingImage) {}

    void paint(QPainter *painter, NodeGraphicsObject &node) const override;

private:
    const GraphModel &model_;
    const Theme &theme_;
    const QStringList &highlight_;
    const QString &pendingDependency_;
    const bool &renderingImage_;
};

void CardPainter::paint(QPainter *painter, NodeGraphicsObject &node) const {
    const auto &card = model_.card(node.nodeId());
    const bool selected = !renderingImage_ && node.isSelected();
    const bool highlighted = !renderingImage_ && highlight_.contains(card.id);
    const qreal lod = renderingImage_ ? 1 : QStyleOptionGraphicsItem::levelOfDetailFromTransform(painter->worldTransform());
    const QSize size = card.size();
    const int width = size.width();
    const int height = size.height();
    const QRectF bounds(0, 0, width, height);
    const QColor baseEdge = card.milestone ? theme_.warning : theme_.outline;
    const QColor edge = selected ? theme_.interactive : highlighted ? theme_.focus : baseEdge;
    const QColor fill = selected ? theme_.soft : card.milestone ? theme_.warningSoft
                        : card.childCount ? theme_.sidebar : theme_.surface;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->translate(bounds.center());
    painter->rotate(node.nodeId() % 2 ? .45 : -.35);
    painter->translate(-bounds.center());

    QPainterPath paper;
    paper.moveTo(1, 6);
    paper.quadTo(1, 1, 6, 1);
    paper.lineTo(width - 7, .7);
    paper.quadTo(width - 1, .7, width - 1, 6);
    paper.lineTo(width - .7, height - 7);
    paper.quadTo(width - .7, height - 1, width - 6, height - 1);
    paper.lineTo(7, height - .5);
    paper.quadTo(1, height - .5, 1, height - 6);
    paper.closeSubpath();
    painter->fillPath(paper.translated(2.5, 3.5), theme_.shadow);
    painter->setPen(QPen(edge, selected ? 2.7 : highlighted ? 2 : 1.25));
    painter->setBrush(fill);
    painter->drawPath(paper);

    if (selected && card.milestone && lod >= .55) {
        painter->save();
        painter->translate(22, 1);
        painter->rotate(-7);
        QPolygonF tape(QVector<QPointF>{{0,-5}, {45,-6}, {47,5}, {2,6}, {3,1}});
        painter->setPen(Qt::NoPen);
        painter->setBrush(theme_.soft);
        painter->drawPolygon(tape);
        QPainterPath clip;
        clip.addPolygon(tape);
        painter->setClipPath(clip);
        painter->setPen(QPen(theme_.shadow, .65));
        for (int x = 3; x < 49; x += 4) painter->drawLine(x, -6, x, 7);
        painter->restore();
    }

    const int inset = 11;
    const SketchIcon icon = card.milestone ? SketchIcon::Diamond
                            : card.childCount ? SketchIcon::Folder : SketchIcon::Task;
    const int titleWidth = width - 2 * inset;
    const QFont titleFont = displayFont(card.milestone ? 15.5 : 14);
    if (lod < .53) {
        drawSketchIcon(*painter, icon, QRectF(inset, 12, 22, 22), edge);
        const QFont statusFont = appFont(qMin<qreal>(16, 6 / lod));
        const QString status = card.badges.value(0);
        painter->setFont(statusFont);
        painter->setPen(statusInk(card.tone, theme_));
        painter->drawText(QRectF(inset + 29, 6, width - 73, 34), Qt::AlignVCenter,
                          QFontMetrics(statusFont).elidedText(status, Qt::ElideRight, width - 73));
        QFont compact = titleFont;
        compact.setPointSizeF(qMin<qreal>(24, titleFont.pointSizeF() / qMax<qreal>(lod * 2, .5)));
        painter->setFont(compact);
        painter->setPen(theme_.text);
        painter->drawText(QRectF(inset, 42, titleWidth, 46), Qt::AlignVCenter,
                          QFontMetrics(compact).elidedText(card.title, Qt::ElideRight, titleWidth));
    } else {
        const auto fit = [](QFont font, int height, const QString &text = {}, int width = 0) {
            while (font.pointSizeF() > 6) {
                const QFontMetrics metrics(font);
                if (metrics.height() <= height && (text.isEmpty() || metrics.horizontalAdvance(text) <= width)) break;
                font.setPointSizeF(font.pointSizeF() - .5);
            }
            return font;
        };
        const auto primary = card.compactBadges.value(0);
        const QFont caption = fit(appFont(8.5), 20, primary, titleWidth - 14);
        const QFontMetrics captionMetrics(caption);
        const auto draw = [&](const QRectF &rect, const QString &text, const QFont &font, const QColor &color,
                              Qt::Alignment alignment = Qt::AlignLeft) {
            if (rect.width() <= 0) return;
            painter->setFont(font);
            painter->setPen(color);
            painter->drawText(rect, alignment | Qt::AlignVCenter,
                              QFontMetrics(font).elidedText(text, Qt::ElideRight, qMax(0, int(rect.width()))));
        };
        drawSketchIcon(*painter, icon, QRectF(inset, 11, 15, 15), baseEdge);
        const QString heading = card.childCount ? QStringLiteral("%1 · %2").arg(card.kind, card.owner) : card.kind;
        draw(QRectF(inset + 19, 8, width - 62, 20), heading, caption, theme_.muted);
        draw(QRectF(inset, 30, titleWidth, 27), card.title, fit(titleFont, 27), theme_.text);

        QStringList counts;
        if (card.crossPredecessors) counts << QStringLiteral("前置 %1").arg(card.crossPredecessors);
        if (card.crossSuccessors) counts << QStringLiteral("后续 %1").arg(card.crossSuccessors);
        const QString cross = counts.join(QStringLiteral(" · "));
        const int remaining = titleWidth - captionMetrics.horizontalAdvance(primary) - 16;
        const int crossWidth = qBound(0, captionMetrics.horizontalAdvance(cross) + 2, qMax(0, remaining));
        if (!cross.isEmpty())
            draw(QRectF(width - inset - crossWidth, 57, crossWidth, 20), cross, caption, theme_.cross, Qt::AlignRight);
        const int statusEnd = width - inset - (cross.isEmpty() ? 0 : crossWidth + 3);
        qreal x = inset;
        for (int i = 0; i < qMin<int>(2, card.badges.size()); ++i) {
            const QString label = card.compactBadges.at(i);
            const int labelWidth = captionMetrics.horizontalAdvance(label) + 2;
            if (i && x + 10 + labelWidth > statusEnd) break;
            const QColor ink = statusInk(i == 0 ? card.tone : StatusTone::Danger, theme_);
            painter->setPen(QPen(ink, 1));
            painter->setBrush(i == 0 && ink == theme_.success ? QBrush(ink) : Qt::NoBrush);
            painter->drawEllipse(QPointF(x + 3, 67), i == 0 ? 2.8 : 1.4, i == 0 ? 2.8 : 1.4);
            x += 10;
            const int available = qMin(labelWidth, int(statusEnd - x));
            draw(QRectF(x, 57, available, 20), label, caption, ink);
            x += available + 3;
        }
        painter->setPen(QPen(theme_.hairline, .8, Qt::DashLine));
        painter->drawLine(QPointF(inset, height - 27), QPointF(width - inset, height - 27));

        const bool showProgress = card.childCount > 0;
        const QString left = showProgress ? QStringLiteral("直接子任务 %1").arg(card.childCount) : card.owner;
        const QString right = showProgress ? card.progress
                                : card.due.isEmpty() ? QStringLiteral("未安排日期") : QStringLiteral("截至 %1").arg(card.due);
        const QFont rightFont = fit(showProgress ? numberFont(10) : caption, 23, right, titleWidth - 2);
        const int rightWidth = QFontMetrics(rightFont).horizontalAdvance(right) + 2;
        const int rightEdge = width - inset;
        draw(QRectF(inset, height - 25, rightEdge - inset - rightWidth - 5, 23), left, caption, theme_.muted);
        draw(QRectF(rightEdge - rightWidth, height - 25, rightWidth, 23), right, rightFont,
             showProgress ? theme_.text : theme_.muted, Qt::AlignRight);
    }

    if (!renderingImage_) {
        painter->translate(enterButton(size).center());
        painter->setPen(QPen(theme_.interactive, 2.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->drawPolyline(QPolygonF(QVector<QPointF>{{-3, -6}, {3, 0}, {-3, 6}}));
    }
    painter->restore();
    const qreal radius = qBound<qreal>(3.2, 3 / lod, 7.5);
    QPen portPen(edge, 1.1);
    portPen.setCosmetic(true);
    painter->setPen(portPen);
    painter->setBrush(fill);
    painter->drawEllipse(cardPort(size, PortType::In), radius, radius);
    if (!renderingImage_ && pendingDependency_ == card.id) painter->setBrush(theme_.interactive);
    painter->drawEllipse(cardPort(size, PortType::Out), radius, radius);
}

class EdgePainter final : public AbstractConnectionPainter {
public:
    EdgePainter(const WorkbenchPresenter &project, const GraphModel &model, const Theme &theme,
                const QStringList &highlight, const QString &selected, const bool &renderingImage)
        : project_(project), model_(model), theme_(theme), highlight_(highlight), selected_(selected),
          renderingImage_(renderingImage) {}

    void paint(QPainter *painter, const ConnectionGraphicsObject &edge) const override {
        const auto &id = edge.connectionId();
        const auto &source = model_.card(id.outNodeId);
        const auto &target = model_.card(id.inNodeId);
        const bool conflict = project_.edgeConflict(source.id, target.id);
        const bool hot = !renderingImage_ && ((selected_ == source.id && highlight_.contains(target.id))
                                           || (selected_ == target.id && highlight_.contains(source.id))
                                           || (highlight_.contains(source.id) && highlight_.contains(target.id)));
        const QColor color = conflict ? theme_.conflict : hot ? theme_.focus : theme_.link;
        QPen pen(color, hot ? 2 : 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        pen.setCosmetic(true);
        const QPainterPath path = curve(edge);
        painter->setBrush(Qt::NoBrush);
        QPen echo = pen;
        QColor faint = color;
        faint.setAlpha(60);
        echo.setColor(faint);
        echo.setWidthF(.8);
        painter->setPen(echo);
        painter->drawPath(path.translated(.8, 1.5));
        painter->setPen(pen);
        painter->drawPath(path);

        const QPointF end = path.currentPosition();
        const QPointF delta = end - path.pointAtPercent(0.98);
        const qreal length = std::hypot(delta.x(), delta.y());
        if (length == 0) return;
        const QPointF along = delta / length;
        const QPointF across(-along.y(), along.x());
        QPolygonF arrow;
        arrow << end - 8 * along + 4.4 * across << end << end - 8 * along - 4.4 * across;
        pen.setStyle(Qt::SolidLine);
        painter->setPen(pen);
        painter->drawPolyline(arrow);
    }

    QPainterPath getPainterStroke(const ConnectionGraphicsObject &edge) const override {
        QPainterPathStroker stroker;
        stroker.setWidth(10);
        return stroker.createStroke(curve(edge));
    }

private:
    static QPainterPath curve(const ConnectionGraphicsObject &edge) {
        const QPointF out = edge.endPoint(PortType::Out);
        const QPointF in = edge.endPoint(PortType::In);
        QPainterPath path(out);
        if (in.x() - out.x() < -34 && std::abs(in.y() - out.y()) > 116) {
            const qreal middle = (out.y() + in.y()) / 2;
            const qreal direction = in.y() > out.y() ? 1 : -1;
            const qreal right = out.x() + 27;
            const qreal left = in.x() - 29;
            path.cubicTo(right, out.y() + 2 * direction, right, middle - 10 * direction, out.x() + 5, middle - 2);
            path.lineTo(in.x() - 8, middle + 1);
            path.cubicTo(left, middle + 10 * direction, left, in.y() - 2 * direction, in.x(), in.y());
        } else {
            const auto [first, second] = edge.pointsC1C2();
            path.cubicTo(first + QPointF(0, -2), second + QPointF(0, 2), in);
        }
        return path;
    }

    const WorkbenchPresenter &project_;
    const GraphModel &model_;
    const Theme &theme_;
    const QStringList &highlight_;
    const QString &selected_;
    const bool &renderingImage_;
};

}  // namespace

GraphView::GraphView(WorkbenchPresenter *project, QWidget *parent)
    : QGraphicsView(parent), project_(project), theme_(Theme::light()), model_(std::make_unique<GraphModel>(*project)),
      graphScene_(std::make_unique<BasicGraphicsScene>(*model_)) {
    graphScene_->setNodeGeometry(std::make_unique<CardGeometry>(*model_));
    graphScene_->setNodePainter(std::make_unique<CardPainter>(*model_, theme_, highlight_, pendingDependency_, renderingImage_));
    graphScene_->setConnectionPainter(std::make_unique<EdgePainter>(*project_, *model_, theme_, highlight_,
                                                                   selected_, renderingImage_));
    graphScene_->setGroupingEnabled(false);
    setScene(graphScene_.get());
    setFrameShape(QFrame::NoFrame);
    setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    setTransformationAnchor(NoAnchor);
    setResizeAnchor(AnchorViewCenter);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(QStringLiteral("路线图画布"));
    rubberBand_ = new QRubberBand(QRubberBand::Rectangle, viewport());
    // A double click also delivers the first release. Wait before opening the inspector.
    clickDelay_.setSingleShot(true);
    clickDelay_.setTimerType(Qt::PreciseTimer);
    connect(&clickDelay_, &QTimer::timeout, this, [this] {
        const QString id = pendingClick_;
        selectNodes({id}, id, Selection::Inspect);
    });
    setBindings(bindings_);
    panDelay_.setSingleShot(true);
    panDelay_.setInterval(280);
    connect(&panDelay_, &QTimer::timeout, this, [this] {
        if (gesture_ != Gesture::RightPending) return;
        gesture_ = Gesture::Pan;
        panOrigin_ = cameraCenter();
        viewport()->setCursor(Qt::ClosedHandCursor);
    });
}

GraphView::~GraphView() {
    disconnect(graphScene_.get(), nullptr, this, nullptr);
    setScene(nullptr);
}

void GraphView::setBindings(const Shortcuts::Bindings &bindings) {
    bindings_ = bindings;
    setAccessibleDescription(QStringLiteral("拖动空白平移，Ctrl+拖动框选，方向键选节点，%1，Shift+F10 打开操作菜单。")
        .arg(bindings_.hint("edit", "编辑")));
}

void GraphView::setTheme(const Theme &theme) {
    theme_ = theme;
    sync();
}

void GraphView::applyDefaultView() {
    resetTransform();
    const QString focus = project_->focusMilestone(canvas_);
    auto *node = graphScene_->nodeGraphicsObject(model_->nodeId(focus));
    const auto bounds = contentBounds();
    if (node && (bounds.width() * .68 > viewport()->width() || bounds.height() * .68 > viewport()->height()))
        centerCamera(node->sceneBoundingRect().center());
    else
        fitAll();
    emit zoomChanged(transform().m11());
}

void GraphView::applyCanvasCamera() {
    const auto saved = cameras_.constFind(canvas_);
    if (saved == cameras_.cend()) applyDefaultView();
    else restoreCamera(QTransform::fromScale(saved->scale, saved->scale), saved->center);
}

void GraphView::showReady() {
    if (ready_) return;
    ready_ = viewport()->width() >= 160 && viewport()->height() >= 160;
    if (!ready_) return;
    applyCanvasCamera();
}

void GraphView::sync() {
    clickDelay_.stop();
    cancelGesture();
    pendingDependency_.clear();
    const QString next = project_->canvas();
    const bool first = canvas_.isEmpty();
    const bool switching = !first && next != canvas_;
    if (ready_ && !first) cameras_.insert(canvas_, {transform().m11(), cameraCenter()});
    const QTransform keptTransform = transform();
    const QPointF keptCenter = cameraCenter();
    canvas_ = next;
    graphScene_->undoStack().clear();
    model_->sync(canvas_);
    for (NodeId id : model_->allNodeIds()) {
        auto *node = graphScene_->nodeGraphicsObject(id);
        node->setCacheMode(QGraphicsItem::NoCache);
        node->setFlag(QGraphicsItem::ItemIsMovable, false);
        for (const auto &edge : model_->connections(id, PortType::Out, 0))
            graphScene_->connectionGraphicsObject(edge)->setAcceptedMouseButtons(Qt::NoButton);
    }
    const QRectF bounds = contentBounds().adjusted(-160, -120, 160, 120);
    scene()->setSceneRect(bounds);
    setSceneRect(bounds);
    const auto selection = project_->selection();
    selectNodes(selection.ids, selection.primary, Selection::Restore);
    if (!ready_) {
        resetTransform();
        emit zoomChanged(1);
        return;
    }
    if (switching || first) applyCanvasCamera();
    else restoreCamera(keptTransform, keptCenter);
}

void GraphView::setSelected(const QString &id) {
    const auto ids = project_->selection().ids;
    if (selected_ == id && selectedIds_ == ids) return;
    clickDelay_.stop();
    selectNodes(ids, id, Selection::Restore);
    clearHighlight();
}

bool GraphView::selectNodes(QSet<QString> ids, const QString &primary, Selection action) {
    for (auto it = ids.begin(); it != ids.end();) {
        if (!model_->nodeExists(model_->nodeId(*it))) it = ids.erase(it);
        else ++it;
    }
    QString next = primary;
    if (!ids.contains(next)) {
        next.clear();
        if (!ids.isEmpty()) next = *std::min_element(ids.cbegin(), ids.cend());
    }
    // The guard can save a draft and rebuild the scene. Keep only stable ids across it.
    if (action != Selection::Restore && (next.isEmpty() || next != project_->inspectedId())
        && allowChange && !allowChange()) return false;
    selected_ = next;
    selectedIds_ = std::move(ids);
    graphScene_->clearSelection();
    for (const QString &id : selectedIds_) graphScene_->nodeGraphicsObject(model_->nodeId(id))->setSelected(true);
    if (action != Selection::Restore) {
        clearHighlight();
        if (action == Selection::Inspect) emit nodeSelected(next);
        else project_->setSelection({next, selectedIds_});
    }
    graphScene_->update();
    emit selectionCountChanged();
    return true;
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

QPointF GraphView::cameraCenter() const {
    // Match QGraphicsView::centerOn; QRect::center is one pixel left/up for even dimensions.
    return mapToScene(QPoint(viewport()->width() / 2, viewport()->height() / 2));
}

void GraphView::restoreCamera(const QTransform &transform, const QPointF &center) {
    setTransform(transform);
    centerCamera(center);
    emit zoomChanged(this->transform().m11());
}

QHash<QString, GraphView::Camera> GraphView::cameras() const {
    auto result = cameras_;
    if (ready_ && !canvas_.isEmpty()) result.insert(canvas_, {transform().m11(), cameraCenter()});
    return result;
}

void GraphView::restoreCameras(QHash<QString, Camera> cameras) {
    cameras_ = std::move(cameras);
    selectNodes(project_->selection().ids, project_->selectedId(), Selection::Restore);
    clearHighlight();
    if (!ready_) return;
    setSceneRect(graphScene_->sceneRect());
    applyCanvasCamera();
}

QRectF GraphView::contentBounds() const {
    QRectF content;
    for (const QGraphicsItem *item : graphScene_->items()) {
        if (!item->isVisible()) continue;
        const auto *edge = qgraphicsitem_cast<const ConnectionGraphicsObject *>(item);
        content |= edge ? edge->mapRectToScene(edge->shape().boundingRect()) : item->sceneBoundingRect();
    }
    return content;
}

QImage GraphView::renderCanvas() {
    cancelGesture();
    const QRectF content = contentBounds();
    const QRectF bounds = content.isEmpty() ? QRectF(0, 0, 320, 180) : content.adjusted(-32, -32, 32, 32);
    constexpr int maxDimension = 8192;
    constexpr qreal maxPixels = 32 * 1024 * 1024;
    const qreal scale = std::min({qreal(2), maxDimension / qMax(bounds.width(), bounds.height()),
                                 std::sqrt(maxPixels / (bounds.width() * bounds.height()))});
    const QSize size(qBound(1, int(std::ceil(bounds.width() * scale)), maxDimension),
                     qBound(1, int(std::ceil(bounds.height() * scale)), maxDimension));
    QImage image(size, QImage::Format_RGB32);
    if (image.isNull()) return {};
    image.fill(theme_.surface);

    QScopedValueRollback<bool> rendering(renderingImage_, true);
    QPainter painter(&image);
    painter.setRenderHints(renderHints());
    graphScene_->render(&painter, QRectF(QPointF(), size), bounds, Qt::KeepAspectRatio);
    painter.end();
    return image;
}

void GraphView::zoomAt(qreal scale, const QPoint &anchor) {
    const qreal next = qBound(qMin<qreal>(0.2, transform().m11()), scale, 2.4);
    if (qFuzzyCompare(next, transform().m11())) return;
    const QPointF before = mapToScene(anchor);
    setTransform(QTransform::fromScale(next, next));
    centerCamera(cameraCenter() + before - mapToScene(anchor));
    emit zoomChanged(transform().m11());
}

void GraphView::zoomBy(qreal factor) {
    zoomAt(transform().m11() * factor, viewport()->rect().center());
}

void GraphView::resetZoom() {
    zoomAt(1, viewport()->rect().center());
}

void GraphView::fitBounds(const QRectF &bounds) {
    if (bounds.isEmpty() || viewport()->width() < 100 || viewport()->height() < 100) return;
    const qreal scale = qMin((viewport()->width() - 34) / bounds.width(), (viewport()->height() - 34) / bounds.height());
    const qreal next = qMin<qreal>(1.25, scale);
    restoreCamera(QTransform::fromScale(next, next), bounds.center());
}

void GraphView::fitAll() {
    fitBounds(contentBounds());
}

void GraphView::fitSelection() {
    QRectF bounds;
    for (const QString &id : selectedIds_)
        bounds |= graphScene_->nodeGraphicsObject(model_->nodeId(id))->sceneBoundingRect();
    fitBounds(bounds);
}

QPointF GraphView::newNodePosition(const QString &parent) const {
    const QString target = parent.isEmpty() ? canvas_ : parent;
    const Camera camera = target == canvas_ ? Camera{transform().m11(), cameraCenter()} : cameras_.value(target);
    QPointF point = camera.center - QPointF(kCardWidth, kCardHeight) / 2;
    QVector<QRectF> occupied;
    for (const QString &id : project_->canvasIds(target)) {
        const auto rect = QRectF(project_->position(id), GraphModel::milestoneSize);
        occupied.append(rect.adjusted(-24, -20, 24, 20));
    }
    auto overlaps = [&](const QPointF &position) {
        const QRectF candidate(position, GraphModel::milestoneSize);
        return std::any_of(occupied.cbegin(), occupied.cend(), [&](const QRectF &rect) {
            return rect.intersects(candidate);
        });
    };
    if (overlaps(point)) {
        QRectF visible(QPointF(), QSizeF(viewport()->size()) / camera.scale);
        visible.moveCenter(camera.center);
        for (const QPointF &delta : {QPointF(0, kCardHeight + 32), QPointF(0, -kCardHeight - 32),
                                     QPointF(kCardWidth + 32, 0), QPointF(-kCardWidth - 32, 0)}) {
            const QPointF candidate = point + delta;
            if (visible.contains(QRectF(candidate, GraphModel::milestoneSize)) && !overlaps(candidate)) return candidate;
        }
    }
    while (overlaps(point)) point.ry() += kCardHeight + 32;
    return point;
}

void GraphView::showDependencies(const QString &id, bool upstream) {
    if (!selectNodes({id}, id)) return;
    setHighlight(upstream ? project_->predecessors(id) : project_->successors(id));
    if (highlight_.isEmpty())
        emit interactionMessage(upstream ? QStringLiteral("此节点没有前置依赖") : QStringLiteral("此节点没有后续依赖"));
}

QHash<QString, QPointF> GraphView::selectedPositions() const {
    QHash<QString, QPointF> positions;
    for (const QString &id : selectedIds_) {
        const NodeId node = model_->nodeId(id);
        positions.insert(id, graphScene_->nodeGraphicsObject(node)->pos());
    }
    return positions;
}

int GraphView::movableSelectionCount() const {
    return selectedPositions().size();
}

void GraphView::arrangeSelection(Qt::Orientation axis, bool distribute) {
    auto positions = selectedPositions();
    if (positions.size() < (distribute ? 3 : 2)) return;
    auto coordinate = [axis](const QPointF &point) { return axis == Qt::Horizontal ? point.x() : point.y(); };
    auto ids = positions.keys();
    std::sort(ids.begin(), ids.end(), [&](const QString &a, const QString &b) {
        const qreal left = coordinate(positions.value(a));
        const qreal right = coordinate(positions.value(b));
        return left == right ? a < b : left < right;
    });
    const qreal first = coordinate(positions.value(ids.first()));
    const qreal last = coordinate(positions.value(ids.last()));
    const qreal step = distribute ? (last - first) / (ids.size() - 1) : 0;
    for (int i = 0; i < ids.size(); ++i) {
        QPointF &point = positions[ids.at(i)];
        if (axis == Qt::Horizontal) point.setX(first + step * i);
        else point.setY(first + step * i);
    }
    project_->moveNodes(positions, distribute ? roadmap::LayoutAction::Distribute : roadmap::LayoutAction::Align);
}

void GraphView::relayout() {
    const auto ids = project_->canvasIds(canvas_);
    const QSet<QString> local(ids.cbegin(), ids.cend());
    QHash<QString, int> depths;
    std::function<int(const QString &)> depth = [&](const QString &id) {
        if (depths.contains(id)) return depths.value(id);
        int column = 0;
        for (const QString &before : project_->predecessors(id))
            if (local.contains(before)) column = qMax(column, depth(before) + 1);
        depths.insert(id, column);
        return column;
    };
    QHash<int, int> rows;
    QHash<QString, QPointF> positions;
    for (const QString &id : ids) {
        const int column = depth(id);
        const int row = rows[column]++;
        positions.insert(id, {48 + column * (kCardWidth + 72), 72 + row * (kCardHeight + 32)});
    }
    project_->moveNodes(positions, roadmap::LayoutAction::Reflow);
}

bool GraphView::hasSampleLayout() const {
    const auto ids = project_->canvasIds(canvas_);
    return std::any_of(ids.cbegin(), ids.cend(), [this](const QString &id) {
        return project_->samplePosition(id).has_value();
    });
}

void GraphView::restoreSampleLayout() {
    QHash<QString, QPointF> positions;
    QVector<QRectF> occupied;
    QVector<QString> custom;
    const auto sizeOf = [this](const QString &id) {
        return project_->node(id)->milestone ? GraphModel::milestoneSize : GraphModel::taskSize;
    };
    for (const QString &id : project_->canvasIds(canvas_)) {
        if (const auto point = project_->samplePosition(id)) {
            positions.insert(id, *point);
            occupied.append(QRectF(*point, sizeOf(id)));
        } else {
            custom.append(id);
        }
    }
    for (const QString &id : custom) {
        QPointF point = project_->position(id);
        const QSize size = sizeOf(id);
        while (std::any_of(occupied.cbegin(), occupied.cend(), [&](const QRectF &r) { return r.intersects(QRectF(point, size)); }))
            point.ry() += size.height() + 24;
        occupied.append(QRectF(point, size));
        positions.insert(id, point);
    }
    project_->moveNodes(positions, roadmap::LayoutAction::RestoreSample);
    fitAll();
}

int GraphView::nodeCount() const {
    return model_->nodeCount();
}

int GraphView::edgeCount() const {
    return model_->edgeCount();
}

NodeGraphicsObject *GraphView::nodeAt(const QPoint &pos) const {
    for (auto *item : items(pos)) {
        if (auto *node = qgraphicsitem_cast<NodeGraphicsObject *>(item)) {
            const auto &card = model_->card(node->nodeId());
            if (QRectF(QPointF(), card.size()).contains(node->mapFromScene(mapToScene(pos)))) return node;
        }
    }
    return nullptr;
}

const NodeGraphicsObject *GraphView::portNodeAt(const QPoint &pos, PortType type) const {
    constexpr int hitRadius = 13;
    const QRect search = QRect(pos, QSize(1, 1)).adjusted(-hitRadius, -hitRadius, hitRadius, hitRadius);
    const auto *top = nodeAt(pos);
    const NodeGraphicsObject *nearest = nullptr;
    qreal distance = hitRadius + 1;
    for (auto *item : items(search, Qt::IntersectsItemBoundingRect)) {
        const auto *node = qgraphicsitem_cast<NodeGraphicsObject *>(item);
        if (!node || (top && node != top)) continue;
        const QPoint point = mapFromScene(node->mapToScene(cardPort(model_->card(node->nodeId()).size(), type)));
        const qreal length = QLineF(point, pos).length();
        if (length <= hitRadius && length < distance) {
            nearest = node;
            distance = length;
        }
    }
    return nearest;
}

void GraphView::updateConnectionDrag(const QPoint &pos) {
    const auto *source = graphScene_->nodeGraphicsObject(model_->nodeId(pressedNode_));
    const auto *target = portNodeAt(pos, PortType::In);
    const QString candidate = target ? model_->card(target->nodeId()).id : QString();
    if (candidate != connectionCandidate_) {
        connectionCandidate_ = candidate;
        connectionIssue_ = target ? project_->checkDependency(pressedNode_, candidate) : WorkbenchPresenter::DependencyRejection{};
        if (target) {
            const QString direction = QStringLiteral("%1 → %2").arg(model_->card(source->nodeId()).title,
                                                                   model_->card(target->nodeId()).title);
            emit interactionMessage(connectionIssue_ ? connectionIssue_.message : direction);
        } else {
            emit interactionMessage(QStringLiteral("拖到后续节点的左侧连接点"));
        }
    }
    const QPointF start = source->mapToScene(cardPort(model_->card(source->nodeId()).size(), PortType::Out));
    const QPointF end = target ? target->mapToScene(cardPort(model_->card(target->nodeId()).size(), PortType::In)) : mapToScene(pos);
    const qreal offset = qBound<qreal>(28, std::abs(end.x() - start.x()) / 2, 140);
    QPainterPath path(start);
    path.cubicTo(start + QPointF(offset, 0), end - QPointF(offset, 0), end);
    const bool valid = target && !connectionIssue_;
    if (target) {
        const qreal radius = 8 / transform().m11();
        path.addEllipse(end, radius, radius);
    }
    QPen pen(connectionIssue_ ? theme_.danger : theme_.interactive, 2, valid ? Qt::SolidLine : Qt::DashLine);
    pen.setCosmetic(true);
    connectionPreview_->setPen(pen);
    connectionPreview_->setPath(path);
}

void GraphView::cancelGesture() {
    panDelay_.stop();
    if (gesture_ == Gesture::Move) {
        for (auto it = dragPositions_.cbegin(); it != dragPositions_.cend(); ++it)
            model_->previewPosition(model_->nodeId(it.key()), it.value());
    }
    delete connectionPreview_;
    connectionPreview_ = nullptr;
    connectionCandidate_.clear();
    connectionIssue_ = {};
    pressedNode_.clear();
    dragPositions_.clear();
    dragStarted_ = false;
    gesture_ = Gesture::Idle;
    if (rubberBand_) rubberBand_->hide();
    viewport()->unsetCursor();
}

void GraphView::drawBackground(QPainter *painter, const QRectF &rect) {
    painter->fillRect(rect, theme_.surface);
    if (!renderingImage_ && transform().m11() < 0.45) return;
    painter->setPen(Qt::NoPen);
    painter->setBrush(theme_.dot);
    const int step = 18;
    const int left = int(std::floor(rect.left() / step) * step);
    const int top = int(std::floor(rect.top() / step) * step);
    for (int y = top; y < rect.bottom(); y += step) {
        for (int x = left; x < rect.right(); x += step) painter->drawEllipse(QPointF(x, y), 1.1, 1.1);
    }
}

bool GraphView::viewportEvent(QEvent *event) {
    if (event->type() == QEvent::UngrabMouse || event->type() == QEvent::Hide) cancelGesture();
    if (event->type() == QEvent::ToolTip) {
        const auto *help = static_cast<QHelpEvent *>(event);
        if (const auto *node = nodeAt(help->pos());
            node && enterButton(model_->card(node->nodeId()).size()).contains(node->mapFromScene(mapToScene(help->pos())))) {
            QToolTip::showText(help->globalPos(), QStringLiteral("进入子任务"), viewport());
            return true;
        }
        if (portNodeAt(help->pos(), PortType::Out)) {
            QToolTip::showText(help->globalPos(), QStringLiteral("拖动或点击连接后续节点"), viewport());
            return true;
        }
        if (portNodeAt(help->pos(), PortType::In)) {
            QToolTip::showText(help->globalPos(), QStringLiteral("接收前置节点的连线"), viewport());
            return true;
        }
        if (const auto *node = nodeAt(help->pos())) {
            const auto &card = model_->card(node->nodeId());
            QStringList lines{card.title, card.kind, card.badges.join(QStringLiteral(" · ")), card.dates, card.owner};
            if (card.childCount)
                lines << QStringLiteral("直接子任务 %1 · 叶子进度 %2").arg(card.childCount).arg(card.progress);
            if (card.crossPredecessors) lines << QStringLiteral("跨画布前置 %1").arg(card.crossPredecessors);
            if (card.crossSuccessors) lines << QStringLiteral("跨画布后续 %1").arg(card.crossSuccessors);
            lines << bindings_.hint("edit", "编辑") + "，双击进入子任务";
            lines.removeAll(QString());
            QToolTip::showText(help->globalPos(), lines.join(QLatin1Char('\n')), viewport());
            return true;
        }
    }
    return QGraphicsView::viewportEvent(event);
}

void GraphView::drawForeground(QPainter *painter, const QRectF &) {
    if (renderingImage_ || !hasFocus()) return;
    QPen pen(theme_.interactive, 2);
    pen.setCosmetic(true);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(mapToScene(viewport()->rect().adjusted(1, 1, -1, -1)).boundingRect());
}

void GraphView::focusInEvent(QFocusEvent *event) {
    QGraphicsView::focusInEvent(event);
    viewport()->update();
}

void GraphView::focusOutEvent(QFocusEvent *event) {
    QGraphicsView::focusOutEvent(event);
    clickDelay_.stop();
    cancelGesture();
    viewport()->update();
}

void GraphView::showContextMenu(const QPoint &pos, bool keyboard) {
    auto *menu = new QMenu(this);
    connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
    // A modal dialog can process the deferred deletion while the menu is still handling its action.
    const auto addDialogAction = [this](QMenu *target, const QString &label, auto openDialog) {
        auto *action = target->addAction(label);
        connect(action, &QAction::triggered, this, openDialog, Qt::QueuedConnection);
        return action;
    };
    const auto *node = keyboard ? graphScene_->nodeGraphicsObject(model_->nodeId(selected_)) : nodeAt(pos);
    if (node) {
        const auto card = model_->card(node->nodeId());
        if (selected_ != card.id &&
            !selectNodes(selectedIds_.contains(card.id) ? selectedIds_ : QSet<QString>{card.id}, card.id)) {
            menu->deleteLater();
            return;
        }
        addDialogAction(menu, bindings_.hint("edit", "编辑"), [this, id = card.id] { emit nodeEditRequested(id); });
        addDialogAction(menu, QStringLiteral("进入子任务"), [this, id = card.id] { emit enterRequested(id); });
        auto *create = addDialogAction(menu, QStringLiteral("新建子任务…"), [this, id = card.id] {
            emit nodeCreateRequested(QStringLiteral("task"), id, newNodePosition(id));
        });
        const auto reason = project_->creationError(card.id);
        create->setEnabled(reason.isEmpty());
        create->setToolTip(reason);
        menu->setToolTipsVisible(true);
        addDialogAction(menu, card.milestone ? QStringLiteral("取消里程碑标记") : QStringLiteral("标记为里程碑"),
                        [this, id = card.id, marked = !card.milestone] { emit milestoneRequested(id, marked); });
        addDialogAction(menu, QStringLiteral("记录跟进…"), [this, id = card.id] { emit followRequested(id); });
        menu->addSeparator();
        addDialogAction(menu, QStringLiteral("移动到…"), [this, id = card.id] {
            emit moveRequested(id, MoveTarget::Choose);
        });
        const bool nested = canvas_ != project_->scope();
        addDialogAction(menu, QStringLiteral("提升到上一级"), [this, id = card.id] {
            emit moveRequested(id, MoveTarget::Up);
        })->setEnabled(nested);
        addDialogAction(menu, QStringLiteral("移动到计划顶层"), [this, id = card.id] {
            emit moveRequested(id, MoveTarget::Root);
        })->setEnabled(nested);
        menu->addSeparator();
        menu->addAction(QStringLiteral("在图中定位"), this, [this, id = card.id] { emit locateRequested(id); });
        menu->addAction(QStringLiteral("查看前置"), this, [this, id = card.id] { showDependencies(id, true); });
        menu->addAction(QStringLiteral("查看后续"), this, [this, id = card.id] { showDependencies(id, false); });
    } else if (!keyboard) {
        const QRect search = QRect(pos, QSize(1, 1)).adjusted(-6, -6, 6, 6);
        for (auto *item : items(search)) {
            const auto *edge = qgraphicsitem_cast<ConnectionGraphicsObject *>(item);
            if (!edge) continue;
            const auto id = edge->connectionId();
            const auto &from = model_->card(id.outNodeId);
            const auto &to = model_->card(id.inNodeId);
            auto *actions = menu->addMenu(QStringLiteral("%1 → %2").arg(from.title, to.title));
            actions->addAction(QStringLiteral("定位前置：%1").arg(from.title), this,
                               [this, id = from.id] { emit locateRequested(id); });
            actions->addAction(QStringLiteral("定位后续：%1").arg(to.title), this,
                               [this, id = to.id] { emit locateRequested(id); });
            addDialogAction(actions, QStringLiteral("删除依赖…"),
                            [this, from = from.id, to = to.id] { emit dependencyRemoveRequested(from, to); });
        }
    }

    if (menu->isEmpty()) {
        const QPointF point = keyboard ? newNodePosition() : mapToScene(pos);
        const QString parent = canvas_ == project_->scope() ? QString() : canvas_;
        auto *create = addDialogAction(menu, parent.isEmpty() ? QStringLiteral("新建任务…") : QStringLiteral("新建子任务…"),
                        [this, point, parent] { emit nodeCreateRequested(QStringLiteral("task"), parent, point); });
        const auto reason = project_->creationError(parent);
        create->setEnabled(reason.isEmpty());
        create->setToolTip(reason);
        menu->setToolTipsVisible(true);
        menu->addSeparator();
        menu->addAction(bindings_.hint("fit", "适配全部"), this, &GraphView::fitAll);
    }
    menu->popup(viewport()->mapToGlobal(pos));
}

void GraphView::contextMenuEvent(QContextMenuEvent *event) {
    // Handle mouse menus on release on all platforms, so a long press can pan.
    if (event->reason() == QContextMenuEvent::Keyboard)
        showContextMenu(viewport()->rect().center(), true);
    event->accept();
}

QString GraphView::nearestNode(const QPointF &origin, const QPointF &direction) const {
    QString closest;
    qreal best = std::numeric_limits<qreal>::max();
    for (const NodeId node : model_->allNodeIds()) {
        const QPointF offset = graphScene_->nodeGraphicsObject(node)->sceneBoundingRect().center() - origin;
        const QString &id = model_->card(node).id;
        if (!direction.isNull() && (id == selected_ || QPointF::dotProduct(offset, direction) <= 0)) continue;
        const qreal across = offset.x() * direction.y() - offset.y() * direction.x();
        const qreal score = QPointF::dotProduct(offset, offset) + 2 * across * across;
        if (score > best || (score == best && id >= closest)) continue;
        best = score;
        closest = id;
    }
    return closest;
}

void GraphView::keyPressEvent(QKeyEvent *event) {
    // Modifier presses precede a modified edit shortcut. Keep the single-click target pending.
    if (event->key() >= Qt::Key_Shift && event->key() <= Qt::Key_Alt) {
        event->ignore();
        return;
    }
    const auto key = Shortcuts::portable(QKeySequence(event->key() | int(event->modifiers())));
    const auto keys = bindings_.keys.value("edit");
    const bool editing = !key.isEmpty() && (keys[0] == key || keys[1] == key);
    if (clickDelay_.isActive()) {
        clickDelay_.stop();
        if (editing && !selectNodes({pendingClick_}, pendingClick_)) return;
    }
    if (editing) {
        if (!selected_.isEmpty()) emit nodeEditRequested(selected_);
        return;
    }
    const QString id = selected_;
    switch (event->key()) {
    case Qt::Key_Escape:
        if (gesture_ == Gesture::Connect || !pendingDependency_.isEmpty()) {
            cancelGesture();
            pendingDependency_.clear();
            viewport()->update();
            emit interactionMessage(QStringLiteral("已取消连线"));
        } else if (gesture_ != Gesture::Idle) cancelGesture();
        else selectNodes({}, {}, Selection::Inspect);
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (!id.isEmpty()) emit locateRequested(id);
        break;
    case Qt::Key_Menu:
        showContextMenu(viewport()->rect().center(), true);
        break;
    case Qt::Key_F10:
        if (!event->modifiers().testFlag(Qt::ShiftModifier)) {
            QGraphicsView::keyPressEvent(event);
            return;
        }
        showContextMenu(viewport()->rect().center(), true);
        break;
    case Qt::Key_Left:
    case Qt::Key_Right:
    case Qt::Key_Up:
    case Qt::Key_Down: {
        const QPointF direction(event->key() == Qt::Key_Left ? -1 : event->key() == Qt::Key_Right ? 1 : 0,
                                event->key() == Qt::Key_Up ? -1 : event->key() == Qt::Key_Down ? 1 : 0);
        const auto *node = graphScene_->nodeGraphicsObject(model_->nodeId(id));
        const QString next = node ? nearestNode(node->sceneBoundingRect().center(), direction) : nearestNode(cameraCenter());
        if (!next.isEmpty() && selectNodes({next}, next)) {
            ensureVisible(graphScene_->nodeGraphicsObject(model_->nodeId(next)), 24, 24);
        }
        break;
    }
    default:
        QGraphicsView::keyPressEvent(event);
        return;
    }
    event->accept();
}

void GraphView::wheelEvent(QWheelEvent *event) {
    if (gesture_ != Gesture::Idle) {
        event->accept();
        return;
    }
    if (event->angleDelta().y() != 0) {
        const qreal factor = std::pow(1.12, event->angleDelta().y() / 120.0);
        zoomAt(transform().m11() * factor, eventPos(event));
    }
    event->accept();
}

void GraphView::mousePressEvent(QMouseEvent *event) {
    clickDelay_.stop();
    const auto button = event->button();
    if (gesture_ != Gesture::Idle || (button != Qt::LeftButton && button != Qt::RightButton)) {
        event->accept();
        return;
    }
    setFocus(Qt::MouseFocusReason);
    pressPos_ = eventPos(event);
    panOrigin_ = cameraCenter();
    dragStarted_ = false;
    if (button == Qt::RightButton) {
        gesture_ = Gesture::RightPending;
        panDelay_.start();
    } else if (const auto *node = nodeAt(pressPos_);
               node && enterButton(model_->card(node->nodeId()).size()).contains(node->mapFromScene(mapToScene(pressPos_)))) {
        pressedNode_ = model_->card(node->nodeId()).id;
        gesture_ = Gesture::Enter;
    } else if (const auto *source = portNodeAt(pressPos_, PortType::Out)) {
        gesture_ = Gesture::Connect;
        pressedNode_ = model_->card(source->nodeId()).id;
        connectionPreview_ = graphScene_->addPath(QPainterPath());
        connectionPreview_->setZValue(2);
        connectionPreview_->setAcceptedMouseButtons(Qt::NoButton);
        viewport()->setCursor(Qt::CrossCursor);
        emit interactionMessage(QStringLiteral("拖到后续节点的左侧连接点，Esc 取消"));
        updateConnectionDrag(pressPos_);
    } else if (const auto *target = portNodeAt(pressPos_, PortType::In)) {
        if (!pendingDependency_.isEmpty()) {
            const QString from = pendingDependency_;
            const QString to = model_->card(target->nodeId()).id;
            pendingDependency_.clear();
            viewport()->update();
            emit dependencyAddRequested(from, to);
        }
    } else if (const auto *node = nodeAt(pressPos_)) {
        const QString id = model_->card(node->nodeId()).id;
        auto ids = selectedIds_;
        if (event->modifiers().testFlag(Qt::ControlModifier)) {
            if (ids.contains(id)) ids.remove(id);
            else ids.insert(id);
            selectNodes(ids, ids.contains(id) ? id : selected_);
        } else {
            gesture_ = Gesture::Move;
            pressedNode_ = id;
            if (ids.contains(id)) dragPositions_ = selectedPositions();
            else dragPositions_.insert(id, node->pos());
        }
    } else {
        extendSelection_ = event->modifiers().testFlag(Qt::ControlModifier);
        gesture_ = extendSelection_ ? Gesture::Box : Gesture::Pan;
    }
    event->accept();
}

void GraphView::mouseDoubleClickEvent(QMouseEvent *event) {
    clickDelay_.stop();
    if (event->button() == Qt::RightButton) {
        mousePressEvent(event);
        return;
    }
    const QPoint pos = eventPos(event);
    if (event->button() == Qt::LeftButton) {
        if (const auto *node = nodeAt(pos)) {
            const auto &card = model_->card(node->nodeId());
            const bool onEnter = enterButton(card.size()).contains(node->mapFromScene(mapToScene(pos)));
            const QString id = card.id;
            if (!onEnter && !event->modifiers().testFlag(Qt::ControlModifier)
                && !portNodeAt(pos, PortType::In) && !portNodeAt(pos, PortType::Out)) {
                cancelGesture();
                emit enterRequested(id);
            }
            event->accept();
            return;
        }
    }
    QGraphicsView::mouseDoubleClickEvent(event);
}

void GraphView::mouseMoveEvent(QMouseEvent *event) {
    const QPoint pos = eventPos(event);
    if (gesture_ == Gesture::Idle) {
        QGraphicsView::mouseMoveEvent(event);
        return;
    }
    if ((pos - pressPos_).manhattanLength() >= QApplication::startDragDistance()) dragStarted_ = true;
    switch (gesture_) {
    case Gesture::Connect:
        updateConnectionDrag(pos);
        break;
    case Gesture::Pan:
        if (dragStarted_) {
            viewport()->setCursor(Qt::ClosedHandCursor);
            centerCamera(panOrigin_ - QPointF(pos - pressPos_) / transform().m11());
        }
        break;
    case Gesture::Box:
        if (dragStarted_) {
            rubberBand_->setGeometry(QRect(pressPos_, pos).normalized());
            rubberBand_->show();
        }
        break;
    case Gesture::Move:
        if (dragStarted_) {
            const QPointF delta = mapToScene(pos) - mapToScene(pressPos_);
            for (auto it = dragPositions_.cbegin(); it != dragPositions_.cend(); ++it)
                model_->previewPosition(model_->nodeId(it.key()), it.value() + delta);
        }
        break;
    default:
        break;
    }
    event->accept();
}

void GraphView::mouseReleaseEvent(QMouseEvent *event) {
    const QPoint pos = eventPos(event);
    if (event->button() == Qt::RightButton && (gesture_ == Gesture::RightPending || gesture_ == Gesture::Pan)) {
        const bool menu = gesture_ == Gesture::RightPending &&
                          (pos - pressPos_).manhattanLength() < QApplication::startDragDistance() && !dragStarted_;
        if (gesture_ == Gesture::Pan)
            centerCamera(panOrigin_ - QPointF(pos - pressPos_) / transform().m11());
        cancelGesture();
        if (menu) showContextMenu(pos);
    }
    if (event->button() == Qt::LeftButton) {
        if ((pos - pressPos_).manhattanLength() >= QApplication::startDragDistance()) dragStarted_ = true;
        if (gesture_ == Gesture::Enter) {
            const bool click = !dragStarted_;
            const QString id = pressedNode_;
            cancelGesture();
            if (click) emit enterRequested(id);
        } else if (gesture_ == Gesture::Connect) {
            updateConnectionDrag(pos);
            const QString from = pressedNode_;
            const QString to = connectionCandidate_;
            auto issue = connectionIssue_;
            const bool dragged = dragStarted_;
            cancelGesture();
            if (!dragged) {
                pendingDependency_ = pendingDependency_ == from ? QString() : from;
                emit interactionMessage(pendingDependency_.isEmpty() ? QStringLiteral("已取消连线")
                    : QStringLiteral("请选择后续节点左侧的接收点，Esc 取消"));
            } else {
                pendingDependency_.clear();
                if (to.isEmpty()) {
                    issue = {"missing_target", QStringLiteral("未连接：请将连线放到后续节点的左侧连接点")};
                }
                if (issue) {
                    qCWarning(graphLog).noquote()
                        << QStringLiteral("operation=dependency.add result=rejected from_id=%1 to_id=%2 reason=%3")
                               .arg(from, to, QLatin1String(issue.reason.constData()));
                    emit interactionMessage(issue.message);
                } else {
                    emit dependencyAddRequested(from, to);
                }
            }
            viewport()->update();
        } else if (gesture_ == Gesture::Pan) {
            const bool moved = dragStarted_;
            if (moved) centerCamera(panOrigin_ - QPointF(pos - pressPos_) / transform().m11());
            cancelGesture();
            if (!moved) selectNodes({}, {}, Selection::Inspect);
        } else if (gesture_ == Gesture::Box) {
            const QRect area = QRect(pressPos_, pos).normalized();
            auto ids = extendSelection_ ? selectedIds_ : QSet<QString>{};
            if (dragStarted_) {
                for (const auto *item : items(area)) {
                    if (const auto *node = qgraphicsitem_cast<const NodeGraphicsObject *>(item))
                        ids.insert(model_->card(node->nodeId()).id);
                }
            }
            cancelGesture();
            selectNodes(ids, selected_);
        } else if (gesture_ == Gesture::Move) {
            const QString id = pressedNode_;
            auto positions = dragPositions_;
            const QPointF delta = mapToScene(pos) - mapToScene(pressPos_);
            const bool moved = dragStarted_;
            cancelGesture();
            if (moved) {
                for (QPointF &point : positions) point += delta;
                project_->moveNodes(positions, roadmap::LayoutAction::Move);
            } else {
                pendingClick_ = id;
                clickDelay_.start(QApplication::doubleClickInterval());
            }
        }
    }
    event->accept();
}
