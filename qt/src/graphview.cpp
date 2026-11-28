#include "graphview.hpp"

#include "compat.hpp"

#include <QFontMetrics>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QPainter>
#include <QSignalBlocker>
#include <QStyleOptionGraphicsItem>
#include <QtMath>

namespace {
constexpr qreal kCardWidth = 208;
constexpr qreal kCardHeight = 124;
}

NodeItem::NodeItem(const Theme &theme, QString id, QGraphicsItem *parent)
    : QGraphicsObject(parent), theme_(theme), id_(std::move(id)) {
    setFlags(ItemIsMovable | ItemIsSelectable | ItemIsFocusable | ItemSendsGeometryChanges);
    setAcceptHoverEvents(true);
    setCursor(Qt::PointingHandCursor);
}

QRectF NodeItem::boundingRect() const {
    return QRectF(-6, -6, kCardWidth + 12, kCardHeight + 12);
}

QRectF NodeItem::foldRect() const {
    return QRectF(kCardWidth - 36, 8, 28, 28);
}

void NodeItem::setCard(const Theme &theme, const QString &title, const QString &kind, const QStringList &badges,
                       const QString &footLeft, const QString &footRight, bool milestone, bool reference,
                       bool foldable, bool highlighted) {
    theme_ = theme;
    title_ = title;
    kind_ = kind;
    badges_ = badges;
    footLeft_ = footLeft;
    footRight_ = footRight;
    milestone_ = milestone;
    reference_ = reference;
    foldable_ = foldable;
    highlighted_ = highlighted;
    QStringList tip{title_, kind_, badges_.join(QStringLiteral(" · ")), footLeft_, footRight_};
    tip.removeAll(QString());
    setToolTip(tip.join(QLatin1Char('\n')));
    update();
}

void NodeItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *) {
    painter->setRenderHint(QPainter::Antialiasing);
    const qreal lod = option->levelOfDetailFromTransform(painter->worldTransform());
    QRectF card(0, 0, kCardWidth, kCardHeight);
    const QColor border = isSelected() ? theme_.interactive : highlighted_ ? theme_.focus
                           : reference_ ? theme_.cross
                           : milestone_ ? theme_.focus
                                        : theme_.outline;
    painter->setPen(QPen(border, isSelected() || highlighted_ ? 2.0 : 1.0, reference_ ? Qt::DashLine : Qt::SolidLine));
    painter->setBrush(theme_.surface);
    painter->drawRoundedRect(card.adjusted(1, 1, -1, -1), 8, 8);

    QRectF glyph(12, 12, 32, 32);
    painter->setPen(Qt::NoPen);
    painter->setBrush(reference_ ? (theme_.dark ? QColor("#2E2448") : QColor("#EFE7FC"))
                      : milestone_ ? (theme_.dark ? QColor("#243456") : QColor("#E8EDFF"))
                                   : theme_.sidebar);
    painter->drawRoundedRect(glyph, 8, 8);
    painter->setPen(QPen(reference_ ? theme_.reference : milestone_ ? theme_.focus : theme_.muted, 1.6));
    painter->setBrush(Qt::NoBrush);
    if (milestone_) {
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
    const qreal titleWidth = kCardWidth - 52 - (foldable_ ? 28 : 12);
    painter->drawText(QRectF(52, 8, titleWidth, 20), Qt::AlignLeft | Qt::AlignVCenter,
                      titleMetrics.elidedText(title_, Qt::ElideRight, int(titleWidth)));
    if (lod < 0.4) return;

    painter->setPen(reference_ ? theme_.reference : theme_.muted);
    QFont caption = appFont(10.5);
    painter->setFont(caption);
    const QFontMetrics captionMetrics(caption);
    painter->drawText(QRectF(52, 28, titleWidth, 16), Qt::AlignLeft | Qt::AlignVCenter,
                      captionMetrics.elidedText(kind_, Qt::ElideRight, int(titleWidth)));
    if (foldable_) {
        painter->setPen(QPen(theme_.muted, 1.4));
        const QRectF fold = foldRect();
        const QPointF c = fold.center();
        QPolygonF chevron;
        if (folded_) chevron << QPointF(c.x() - 5, c.y() - 3) << QPointF(c.x() + 5, c.y() - 3) << QPointF(c.x(), c.y() + 4);
        else chevron << QPointF(c.x() - 5, c.y() + 3) << QPointF(c.x() + 5, c.y() + 3) << QPointF(c.x(), c.y() - 4);
        painter->setBrush(theme_.muted);
        painter->drawPolygon(chevron);
    }
    if (lod < 0.55) return;

    qreal x = 12;
    const qreal badgeY = 58;
    for (const QString &badge : badges_) {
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
    painter->drawText(QRectF(12, 92, 110, 20), Qt::AlignLeft | Qt::AlignVCenter,
                      captionMetrics.elidedText(footLeft_, Qt::ElideRight, 110));
    painter->drawText(QRectF(122, 92, 74, 20), Qt::AlignRight | Qt::AlignVCenter,
                      captionMetrics.elidedText(footRight_, Qt::ElideRight, 74));
}

void NodeItem::mousePressEvent(QGraphicsSceneMouseEvent *event) {
    if (foldable_ && foldRect().contains(event->pos())) {
        emit foldToggled(id_);
        event->accept();
        return;
    }
    QGraphicsObject::mousePressEvent(event);
}

QVariant NodeItem::itemChange(GraphicsItemChange change, const QVariant &value) {
    if (change == ItemSceneChange && value.value<QGraphicsScene *>() == nullptr) blockSignals(true);
    if (change == ItemPositionHasChanged && !signalsBlocked()) emit moved(id_, pos());
    return QGraphicsObject::itemChange(change, value);
}

GraphView::GraphView(Project *project, QWidget *parent) : QGraphicsView(parent), project_(project), theme_(Theme::light()) {
    setScene(new QGraphicsScene(this));
    setFrameShape(QFrame::NoFrame);
    setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    setTransformationAnchor(AnchorUnderMouse);
    setResizeAnchor(AnchorViewCenter);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setBackgroundBrush(theme_.canvas);
    setFocusPolicy(Qt::StrongFocus);
    connect(scene(), &QGraphicsScene::selectionChanged, this, [this] {
        if (guard_) return;
        const auto selected = scene()->selectedItems();
        if (selected.isEmpty()) {
            emit nodeSelected(QString());
            return;
        }
        if (auto *node = qobject_cast<NodeItem *>(selected.first()->toGraphicsObject())) emit nodeSelected(node->id());
    });
}

GraphView::~GraphView() {
    guard_ = true;
    for (NodeItem *node : nodes_) node->blockSignals(true);
    nodes_.clear();
    edges_.clear();
}

void GraphView::setTheme(const Theme &theme) {
    theme_ = theme;
    setBackgroundBrush(theme_.canvas);
    viewport()->update();
    sync();
}

void GraphView::applyDefaultView() {
    const QString focus = project_->focusMilestone(scope_ == QLatin1String("all") ? QStringLiteral("release") : scope_);
    if (scope_ != QLatin1String("all") && nodes_.contains(focus)) {
        resetTransform();
        centerOn(nodes_.value(focus));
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
    rebuild();
    if (!ready_) {
        resetTransform();
        emit zoomChanged(1);
        return;
    }
    if (switching && cameras_.contains(next)) {
        setTransform(cameras_.value(next));
        centerOn(centers_.value(next));
    } else if (!switching && !first) {
        setTransform(keptTransform);
        centerOn(keptCenter);
    } else {
        applyDefaultView();
    }
    emit zoomChanged(transform().m11());
}

void GraphView::setSelected(const QString &id) {
    selected_ = id;
    guard_ = true;
    for (auto it = nodes_.cbegin(); it != nodes_.cend(); ++it) it.value()->setSelected(it.key() == id);
    guard_ = false;
}

void GraphView::setHighlight(const QStringList &ids) {
    highlight_ = ids;
    applyVisuals();
}

void GraphView::clearHighlight() {
    highlight_.clear();
    applyVisuals();
}

void GraphView::centerOnId(const QString &id) {
    if (NodeItem *item = nodes_.value(id)) centerOn(item);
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
        centerOn(center);
    }
    cameras_.insert(scope_, transform());
    emit zoomChanged(transform().m11());
}

void GraphView::rebuild() {
    guard_ = true;
    for (NodeItem *node : nodes_) node->blockSignals(true);
    scene()->clear();
    nodes_.clear();
    edges_.clear();
    const QString scope = project_->scope();
    const QVector<QString> ids = project_->canvasIds(scope);
    if (scope == QLatin1String("all")) {
        for (int index = 0; index < project_->plans().size(); ++index) {
            const auto plan = project_->plans().at(index);
            QRectF bounds;
            for (const QString &id : ids) {
                const Project::Node *item = project_->node(id);
                if (!item || item->planId != plan.first) continue;
                bounds |= QRectF(project_->position(scope, id), QSizeF(kCardWidth, kCardHeight));
            }
            if (bounds.isEmpty()) continue;
            bounds.adjust(-24, -48, 24, 24);
            auto *zone = new QGraphicsRectItem(bounds);
            zone->setPen(QPen(theme_.outline, 1));
            zone->setBrush(index % 2 ? theme_.zoneAlt : theme_.zone);
            zone->setZValue(-2);
            scene()->addItem(zone);
            auto *label = scene()->addSimpleText(plan.second, appFont(13.5, QFont::Medium));
            label->setBrush(index % 2 ? theme_.zoneTextAlt : theme_.zoneText);
            label->setPos(bounds.left() + 16, bounds.top() + 12);
            label->setZValue(-1);
        }
    }
    for (const QString &id : ids) {
        const Project::Node *item = project_->node(id);
        if (!item) continue;
        auto *node = new NodeItem(theme_, id);
        node->setPos(project_->position(scope, id));
        scene()->addItem(node);
        nodes_.insert(id, node);
        connect(node, &NodeItem::foldToggled, this, [this](const QString &nodeId) { project_->toggleFold(nodeId); });
        connect(node, &NodeItem::moved, this, [this](const QString &nodeId, const QPointF &pos) {
            if (guard_) return;
            project_->setPosition(project_->scope(), nodeId, pos);
            updateEdges();
        });
    }
    for (const QString &from : ids) {
        for (const QString &to : project_->successors(from)) {
            if (!nodes_.contains(to)) continue;
            auto *edge = new QGraphicsPathItem;
            edge->setZValue(1);
            edge->setData(0, from);
            edge->setData(1, to);
            scene()->addItem(edge);
            edges_.push_back(edge);
        }
    }
    applyVisuals();
    updateEdges();
    QRectF bounds = scene()->itemsBoundingRect().adjusted(-160, -120, 160, 120);
    if (bounds.width() < 800) bounds.setWidth(800);
    if (bounds.height() < 500) bounds.setHeight(500);
    scene()->setSceneRect(bounds);
    guard_ = false;
}

void GraphView::applyVisuals() {
    for (auto it = nodes_.cbegin(); it != nodes_.cend(); ++it) {
        const QString id = it.key();
        const Project::Node *item = project_->node(id);
        const Project::Analysis info = project_->analysisOf(id);
        if (!item) continue;
        const bool reference = project_->isReference(scope_, id);
        QString kind = item->kind == QLatin1String("milestone") ? QStringLiteral("里程碑")
                      : info.leaf ? QStringLiteral("任务")
                                  : QStringLiteral("父任务");
        if (reference) kind = project_->planName(item->planId) + QStringLiteral(" · 引用");
        QString footLeft;
        QString footRight;
        if (!info.leaf && item->kind != QLatin1String("milestone")) {
            footLeft = item->owner;
            footRight = QStringLiteral("子任务 %1/%2").arg(info.done).arg(info.total);
        } else if (item->kind == QLatin1String("milestone")) {
            footLeft = dateText(item->due);
            footRight = info.total == 0 ? QStringLiteral("暂无归属任务") : QStringLiteral("%1/%2").arg(info.done).arg(info.total);
        } else {
            footLeft = dateText(item->due);
            footRight = item->owner;
        }
        it.value()->setFolded(project_->folded(id));
        it.value()->setCard(theme_, item->title, kind, project_->statusBadges(id), footLeft, footRight,
                            item->kind == QLatin1String("milestone"), reference, !info.leaf && scope_ != QLatin1String("all"),
                            highlight_.contains(id));
        guard_ = true;
        it.value()->setSelected(id == selected_);
        guard_ = false;
    }
}

void GraphView::updateEdges() {
    for (QGraphicsPathItem *edge : edges_) {
        const QString from = edge->data(0).toString();
        const QString to = edge->data(1).toString();
        NodeItem *source = nodes_.value(from);
        NodeItem *target = nodes_.value(to);
        if (!source || !target) continue;
        const QPointF start(source->pos().x() + kCardWidth, source->pos().y() + kCardHeight / 2);
        const QPointF end(target->pos().x(), target->pos().y() + kCardHeight / 2);
        QPainterPath path(start);
        if (end.x() > start.x() + 24) {
            const qreal bend = qMax<qreal>(48, (end.x() - start.x()) * 0.45);
            path.cubicTo(QPointF(start.x() + bend, start.y()), QPointF(end.x() - bend, end.y()), QPointF(end.x() - 8, end.y()));
        } else {
            const qreal lift = qMax<qreal>(64, qAbs(end.y() - start.y()) * 0.35);
            path.cubicTo(QPointF(start.x() + 36, start.y() - lift), QPointF(end.x() - 36, end.y() - lift), QPointF(end.x() - 8, end.y()));
        }
        edge->setPath(path);
        const bool cross = project_->isReference(scope_, from) || project_->isReference(scope_, to) ||
                           (project_->node(from) && project_->node(to) && project_->node(from)->planId != project_->node(to)->planId);
        const bool hot = highlight_.contains(from) && highlight_.contains(to) ||
                         (selected_ == from && highlight_.contains(to)) || (selected_ == to && highlight_.contains(from));
        QColor color = project_->edgeConflict(from, to) ? theme_.conflict : cross ? theme_.cross : hot ? theme_.focus : theme_.link;
        QPen pen(color, hot ? 2.2 : 1.6, cross || project_->edgeConflict(from, to) ? Qt::DashLine : Qt::SolidLine);
        pen.setCosmetic(true);
        edge->setPen(pen);
        edge->setBrush(Qt::NoBrush);
        qDeleteAll(edge->childItems());
        QPolygonF head;
        head << end << QPointF(end.x() - 9, end.y() - 5) << QPointF(end.x() - 9, end.y() + 5);
        auto *arrow = new QGraphicsPolygonItem(head, edge);
        arrow->setPen(Qt::NoPen);
        arrow->setBrush(color);
    }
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

void GraphView::wheelEvent(QWheelEvent *event) {
    const qreal factor = event->angleDelta().y() > 0 ? 1.12 : 1.0 / 1.12;
    const qreal next = transform().m11() * factor;
    if (next < 0.2 || next > 2.4) return;
    scale(factor, factor);
    cameras_.insert(scope_, transform());
    emit zoomChanged(transform().m11());
}

void GraphView::mousePressEvent(QMouseEvent *event) {
    if (!itemAt(eventPos(event))) {
        panning_ = true;
        panOrigin_ = eventPos(event);
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    QGraphicsView::mousePressEvent(event);
}

void GraphView::mouseMoveEvent(QMouseEvent *event) {
    if (panning_) {
        const QPoint delta = eventPos(event) - panOrigin_;
        panOrigin_ = eventPos(event);
        translate(delta.x(), delta.y());
        cameras_.insert(scope_, transform());
        return;
    }
    QGraphicsView::mouseMoveEvent(event);
}

void GraphView::mouseReleaseEvent(QMouseEvent *event) {
    if (panning_) {
        panning_ = false;
        setCursor(Qt::ArrowCursor);
        return;
    }
    QGraphicsView::mouseReleaseEvent(event);
}
