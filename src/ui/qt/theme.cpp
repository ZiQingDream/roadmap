#include "theme.hpp"

#include <QFontDatabase>
#include <QVariant>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPalette>

namespace {

QString selectedFamily;
qreal fontScale = 1;

QString hex(const QColor &color) {
    return color.name(QColor::HexRgb);
}

}  // namespace

Theme Theme::light() {
    Theme theme;
    theme.dark = false;
    theme.surface = QColor("#fdfaf2");
    theme.sidebar = QColor("#f9f5eb");
    theme.text = QColor("#302c27");
    theme.muted = QColor("#685e51");
    theme.hairline = QColor("#c9bfae");
    theme.outline = QColor("#807467");
    theme.interactive = QColor("#414d83");
    theme.interactiveHover = QColor("#323e72");
    theme.soft = QColor("#ececfa");
    theme.onInteractive = QColor("#fdfaf2");
    theme.success = QColor("#365f4e");
    theme.successSoft = QColor("#e9efe4");
    theme.warning = QColor("#775925");
    theme.warningSoft = QColor("#f6edcf");
    theme.danger = QColor("#8e4e43");
    theme.dangerSoft = QColor("#f9eae3");
    theme.link = QColor("#665b4d");
    theme.cross = QColor("#646da0");
    theme.focus = QColor("#646da0");
    theme.conflict = QColor("#8e4e43");
    theme.reference = QColor("#8e4e43");
    theme.dot = QColor("#d8cfbe");
    theme.disabledBg = QColor("#f9f5eb");
    theme.disabledText = QColor("#685e51");
    theme.shadow = theme.dark ? QColor(0, 0, 0, 100) : QColor(67, 56, 39, 36);
    return theme;
}

Theme Theme::darkTheme() {
    Theme theme;
    theme.dark = true;
    theme.surface = QColor("#332e28");
    theme.sidebar = QColor("#2c2824");
    theme.text = QColor("#f1e7d6");
    theme.muted = QColor("#c1b29f");
    theme.hairline = QColor("#655c50");
    theme.outline = QColor("#a59481");
    theme.interactive = QColor("#c7cbff");
    theme.interactiveHover = QColor("#dcdfff");
    theme.soft = QColor("#373653");
    theme.onInteractive = QColor("#27263c");
    theme.success = QColor("#b2d9bc");
    theme.successSoft = QColor("#313f34");
    theme.warning = QColor("#ebcf93");
    theme.warningSoft = QColor("#493c27");
    theme.danger = QColor("#f0b2a6");
    theme.dangerSoft = QColor("#4a302a");
    theme.link = QColor("#bdb09a");
    theme.cross = QColor("#a9b0ee");
    theme.focus = QColor("#a9b0ee");
    theme.conflict = QColor("#f0b2a6");
    theme.reference = QColor("#f0b2a6");
    theme.dot = QColor("#51483c");
    theme.disabledBg = QColor("#2c2824");
    theme.disabledText = QColor("#a59481");
    theme.shadow = theme.dark ? QColor(0, 0, 0, 100) : QColor(67, 56, 39, 36);
    return theme;
}

QString Theme::styleSheet() const {
    QString sheet = QStringLiteral(R"(
QMainWindow, QDialog { background-color: @sidebar; background-image: url(:/roadmap/paper-grain.png); color: @text; }
QMenuBar { background: @sidebar; color: @text; border-bottom: 1px solid @hairline; padding: 2px 16px; }
QMenuBar::item { background: transparent; padding: 5px 9px; }
QMenuBar::item:selected, QMenuBar::item:pressed { background: @soft; color: @interactive; }
QMenu { background: @surface; color: @text; border: 1px solid @outline; }
QMenu::item:selected { background: @soft; color: @interactive; }
QToolBar#workbenchToolbar { background: transparent; border: none; padding: 0; spacing: 0; }
QFrame#topBar { border-bottom: 1px solid @hairline; }
QStatusBar { background: transparent; color: @muted; }
QDockWidget { color: @text; }
QDockWidget::title { background: @sidebar; color: @text; padding: 8px 12px; text-align: left; }
QMainWindow::separator { background: @hairline; width: 1px; height: 1px; }
QFrame#dockHeading { border-bottom: 1px dashed @hairline; }
QFrame#board { background: @surface; border: 1px solid @outline; border-radius: 6px; }
QWidget#legendBar { border-top: 1px dashed @hairline; }
QFrame#blockerNote { background: @dangerSoft; border: 1px dashed @danger; border-radius: 5px; }
QFrame#planFooter { border-top: 1px dashed @hairline; }
QLabel { color: @text; }
QLabel[role="muted"] { color: @muted; }
QLabel[role="accent"] { color: @interactive; }
QLabel[role="danger"] { color: @danger; }
QLabel#formError { background: @dangerSoft; color: @danger; border-radius: 5px; padding: 8px; }
QLineEdit, QDateEdit, QComboBox, QPlainTextEdit, QDoubleSpinBox, QSpinBox {
  background: @surface; color: @text; border: 1px solid @outline; border-radius: 7px; padding: 4px 8px; min-height: 28px;
}
QLineEdit:focus, QDateEdit:focus, QComboBox:focus, QPlainTextEdit:focus, QDoubleSpinBox:focus { border: 2px solid @interactive; }
QLineEdit:disabled, QDateEdit:disabled, QComboBox:disabled, QPlainTextEdit:disabled { background: @disabled; color: @disabledText; }
QPushButton { color: @text; background: transparent; border: 1px solid transparent; border-radius: 4px; padding: 4px 9px; }
QPushButton[role="primary"] { background: @interactive; color: @on; border-color: @interactive; }
QPushButton[role="primary"]:hover { background: @hover; }
QPushButton[role="primary"]:disabled, QPushButton[role="secondary"]:disabled {
  background: @disabled; color: @disabledText; border: 1px dashed @hairline;
}
QPushButton[role="secondary"] { background: @surface; border-color: @outline; }
QPushButton[role="secondary"]:hover, QPushButton[role="quiet"]:hover, QPushButton[role="segment"]:hover,
QPushButton[role="tab"]:hover, QPushButton[role="follow"]:hover { background: @soft; color: @interactive; }
QPushButton[role="quiet"], QPushButton[role="segment"], QPushButton[role="tab"] { color: @muted; }
QPushButton[role="quiet"]:disabled { color: @disabledText; }
QPushButton[role="segment"] { min-height: 32px; }
QPushButton[role="segment"]:checked, QPushButton[role="tab"]:checked {
  color: @interactive; border-bottom: 2px solid @focus; border-bottom-left-radius: 0; border-bottom-right-radius: 0;
}
QPushButton#planButton { text-align: left; padding: 6px 8px; min-height: 28px; }
QPushButton#planButton:hover { background: @surface; }
QPushButton#planButton:checked { background: @soft; color: @interactive; border: 1px solid @focus; }
QPushButton[role="follow"] { border-bottom: 1px dotted @hairline; border-radius: 0; text-align: left; }
QPushButton[role="follow"]:checked { background: @soft; }
QPushButton:focus, QPushButton[role]:focus, QPushButton#planButton:focus {
  border: 1px solid @interactive; outline: none;
}
QPushButton[role="primary"]:focus { border: 2px solid @on; }
QPushButton::menu-indicator { image: none; width: 0; }
QPushButton[role="link"] { padding: 2px 4px; text-align: left; color: @interactive; }
QPushButton[role="link"]:hover { text-decoration: underline; }
QTableWidget { background: @surface; color: @text; gridline-color: @hairline; border: none; }
QHeaderView::section { background: @sidebar; color: @muted; border: none; border-bottom: 1px solid @hairline; padding: 8px; }
QTableWidget::item { border-bottom: 1px dotted @hairline; padding: 0 6px; }
QTableWidget::item:selected { background: @soft; color: @text; }
QAbstractScrollArea { background: @surface; border: none; }
QScrollArea#planScroll, QScrollArea#inspectorScroll { background: @sidebar; }
QScrollArea#planScroll > QWidget, QScrollArea#inspectorScroll > QWidget { background-color: transparent; }
QScrollArea#inspectorScroll QFrame#blockerNote { background: @dangerSoft; }
QTabBar#detailTabs::tab { background: transparent; color: @muted; padding: 5px 8px; border-bottom: 1px solid @hairline; }
QTabBar#detailTabs::tab:selected { color: @interactive; border-bottom: 2px solid @focus; }
QTabBar#detailTabs::tab:hover { background: @soft; }
QTabBar#detailTabs::tab:focus { border: 1px solid @focus; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 0; }
QScrollBar::handle:vertical { background: @outline; border-radius: 4px; min-height: 24px; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; }
QCheckBox { color: @text; spacing: 8px; }
QComboBox QAbstractItemView { background: @surface; color: @text; selection-background-color: @soft; selection-color: @text; }
)");
    const struct { const char *token; QColor color; } map[] = {
        {"@surface", surface}, {"@sidebar", sidebar}, {"@text", text},
        {"@muted", muted}, {"@hairline", hairline}, {"@outline", outline}, {"@interactive", interactive},
        {"@focus", focus}, {"@warningSoft", warningSoft}, {"@hover", interactiveHover}, {"@soft", soft}, {"@on", onInteractive}, {"@disabledText", disabledText},
        {"@disabled", disabledBg}, {"@dangerSoft", dangerSoft}, {"@danger", danger},
    };
    for (const auto &item : map) sheet.replace(QLatin1String(item.token), hex(item.color));
    return sheet;
}

void Theme::apply(QApplication *app) const {
    QPalette palette;
    palette.setColor(QPalette::Window, sidebar);
    palette.setColor(QPalette::WindowText, text);
    palette.setColor(QPalette::Base, surface);
    palette.setColor(QPalette::AlternateBase, sidebar);
    palette.setColor(QPalette::Text, text);
    palette.setColor(QPalette::Button, surface);
    palette.setColor(QPalette::ButtonText, text);
    palette.setColor(QPalette::Highlight, soft);
    palette.setColor(QPalette::HighlightedText, text);
    palette.setColor(QPalette::Link, interactive);
    palette.setColor(QPalette::PlaceholderText, muted);
    palette.setColor(QPalette::ToolTipBase, surface);
    palette.setColor(QPalette::ToolTipText, text);
    palette.setColor(QPalette::Mid, hairline);
    palette.setColor(QPalette::Dark, outline);
    palette.setColor(QPalette::Light, surface);
    app->setPalette(palette);
    app->setStyleSheet(styleSheet());
}

void drawSketchIcon(QPainter &painter, SketchIcon icon, const QRectF &rect, const QColor &color) {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(rect.topLeft());
    painter.scale(rect.width() / 24, rect.height() / 24);
    painter.setPen(QPen(color, 1.65, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    const auto line = [&](std::initializer_list<QPointF> points) {
        painter.drawPolyline(QPolygonF(QVector<QPointF>(points)));
    };
    switch (icon) {
    case SketchIcon::Brand:
        line({{3,4},{9,3.7},{9.4,9},{3,9.6},{3,4}});
        line({{15,3.5},{20.5,3.4},{21,9.2},{15,9.6},{15,3.5}});
        line({{15,15},{20.8,14.6},{21.3,21},{14.6,20.7},{15,15}});
        line({{9.4,6.5},{14.8,6.3}}); line({{17.8,9.6},{17.6,14.6}});
        line({{6,11},{5.7,18.5},{12,18.3}});
        break;
    case SketchIcon::Canvas:
        line({{3.5,4.4},{20.3,4},{20.5,19.3},{3.1,19.6},{3.5,4.4}});
        line({{7,15},{11.5,9.6},{16.7,12}});
        break;
    case SketchIcon::List:
        for (int y : {6, 12, 18}) { line({{4,qreal(y)},{5,qreal(y)}}); line({{8,qreal(y)},{20,y-.3}}); }
        break;
    case SketchIcon::Gantt:
        line({{4,4},{3.7,20},{20,19.7}});
        line({{7,7},{13,6.8}}); line({{10,11},{18,11.2}}); line({{14,15.2},{20,15}});
        break;
    case SketchIcon::Search:
        painter.drawEllipse(QRectF(4.5,4,12,12)); line({{15,14.7},{20.5,20}});
        break;
    case SketchIcon::Plus:
    case SketchIcon::Minus:
        line({{5,12.2},{19,11.8}});
        if (icon == SketchIcon::Plus) line({{12,5},{11.8,19}});
        break;
    case SketchIcon::Folder:
        line({{3.2,6.4},{9.2,6},{11.6,8.4},{20.5,8},{20.2,19},{3,18.8},{3.2,6.4}});
        break;
    case SketchIcon::Page:
        line({{5,3.8},{14,3.6},{19.5,9},{19.2,20},{4.7,20.5},{5,3.8}});
        line({{14,3.8},{14.1,9},{19,8.8}}); line({{8.5,13},{16,12.8}}); line({{8.5,17},{14.5,17.1}});
        break;
    case SketchIcon::Moon: {
        QPainterPath moon(QPointF(20,14));
        moon.cubicTo(12,17,7,10,10,4); moon.cubicTo(2,6,2,15,7,19);
        moon.cubicTo(12,23,18,20,20,14);
        painter.drawPath(moon);
        break;
    }
    case SketchIcon::Sun:
        painter.drawEllipse(QRectF(8,8,8,8));
        for (int i = 0; i < 8; ++i) { line({{12,2},{12,5}}); painter.translate(12,12); painter.rotate(45); painter.translate(-12,-12); }
        break;
    case SketchIcon::Link:
        painter.save();
        painter.translate(12,12); painter.rotate(-44);
        painter.drawRoundedRect(QRectF(-10,-3.6,8,7.2),3,3);
        painter.drawRoundedRect(QRectF(2,-3.6,8,7.2),3,3);
        line({{-5,0},{5,0}});
        painter.restore();
        break;
    case SketchIcon::Align:
        line({{4.4,3.6},{4.1,20}}); line({{8,6},{19,5.8}}); line({{8,12},{15,12.1}}); line({{8,18},{20,17.8}});
        break;
    case SketchIcon::Diamond:
        line({{12.1,3.6},{20.2,12.2},{11.7,20.2},{4,11.8},{12.1,3.6}});
        break;
    case SketchIcon::Task:
        line({{4.4,4.5},{19.6,4.2},{19.9,19.7},{4.2,19.9},{4.4,4.5}});
        line({{8,12},{10.6,15},{16,9}});
        break;
    case SketchIcon::Back:
        painter.translate(24,0); painter.scale(-1,1);
        [[fallthrough]];
    case SketchIcon::Arrow:
        line({{4,12.3},{20,11.8},{14.7,7.3}}); line({{20,11.8},{15.1,16.6}});
        break;
    case SketchIcon::External:
        line({{12,5},{19,4.7},{18.8,12}}); line({{19,4.7},{11,13}});
        line({{10,5.5},{4,5.7},{4.2,20},{18.2,19.7},{18.2,14}});
        break;
    case SketchIcon::Fold:
        line({{7,9},{12,14.2},{17,9}});
        break;
    case SketchIcon::Fit:
    case SketchIcon::Focus:
        line({{9,4},{4,4.2},{4,9}}); line({{14,4},{20,3.8},{19.9,9}});
        line({{20,15},{20,20},{14,20}}); line({{9,20.2},{4,20},{4.1,15}});
        if (icon == SketchIcon::Fit) painter.drawRoundedRect(QRectF(8,8,8.2,8.1),.6,.6);
        else { line({{9,12},{15,12}}); line({{12,9},{12,15}}); }
        break;
    case SketchIcon::Edit:
        line({{4,20},{5.2,14.9},{16.4,3.6},{20.5,7.7},{9.5,18.9},{4,20}});
        line({{14.3,5.8},{18.3,9.8}}); line({{5.2,14.9},{9.5,18.9}});
        break;
    case SketchIcon::Alert:
        line({{12,3.7},{20.8,19.6},{3.3,19.9},{12,3.7}}); line({{12,9},{12,13.5}});
        painter.drawPoint(QPointF(12,16.6));
        break;
    case SketchIcon::Clock:
        painter.drawEllipse(QRectF(4,4,16,16)); line({{12,7},{12,12},{15.1,14.1}});
        break;
    case SketchIcon::Close:
        line({{6,6},{18,18}}); line({{18,6},{6,18}});
        break;
    case SketchIcon::Reset:
        painter.drawArc(QRectF(4,4,16,16), -134 * 16, 296 * 16);
        line({{4.2,4.8},{4.5,10.6},{9.9,10.2}});
        break;
    }
    painter.restore();
}

QIcon sketchIcon(SketchIcon icon, const QColor &color) {
    QPixmap pixmap(48, 48);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    drawSketchIcon(painter, icon, pixmap.rect(), color);
    painter.end();
    pixmap.setDevicePixelRatio(2);
    return QIcon(pixmap);
}

namespace {
class PencilProgress final : public QProgressBar {
public:
    explicit PencilProgress(QWidget *parent) : QProgressBar(parent) {
        setTextVisible(false);
        setFixedHeight(8);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF track = QRectF(rect()).adjusted(.5,.5,-.5,-.5);
        QPainterPath outline;
        outline.addRoundedRect(track, 3, 3);
        painter.setClipPath(outline);
        if (maximum() > minimum()) {
            const qreal fraction = qreal(value() - minimum()) / (maximum() - minimum());
            const QRectF fill(track.topLeft(), QSizeF(track.width() * fraction, track.height()));
            painter.fillRect(fill, palette().brush(QPalette::Highlight));
            painter.save();
            painter.setClipRect(fill, Qt::IntersectClip);
            painter.setPen(QPen(palette().color(QPalette::Link), .85));
            for (int x = -height(); x < fill.right(); x += 4)
                painter.drawLine(x, height(), x + height(), 0);
            painter.restore();
        }
        painter.setClipping(false);
        painter.setPen(palette().color(QPalette::Dark));
        painter.drawPath(outline);
    }
};
}  // namespace

QProgressBar *makeProgressBar(QWidget *parent) {
    return new PencilProgress(parent);
}

void setUiFont(QWidget *widget, qreal points, int weight, Face face) {
    // Always derive from the design size. Repeated changes never scale the last rounded size.
    widget->setProperty("designPoints", points);
    widget->setProperty("designWeight", weight);
    widget->setProperty("designFace", int(face));
    switch (face) {
    case Face::Body: widget->setFont(appFont(points, weight)); break;
    case Face::Number: widget->setFont(numberFont(points)); break;
    default: widget->setFont(displayFont(points, face == Face::Handwriting)); break;
    }
}

bool applyFonts(const QString &family, int scale) {
    const bool available = family.isEmpty() || QFontDatabase().families().contains(family);
    selectedFamily = available ? family : QString();
    fontScale = scale / 100.0;
    qApp->setFont(appFont(12));
    return available;
}

void refreshWidgetFonts(QWidget *root) {
    for (auto *widget : root->findChildren<QWidget *>()) {
        const auto points = widget->property("designPoints");
        if (points.isValid())
            setUiFont(widget, points.toDouble(), widget->property("designWeight").toInt(),
                      Face(widget->property("designFace").toInt()));
    }
}

QFont displayFont(qreal pointSize, bool handwritten) {
    QFont font;
    if (handwritten)
        font.setFamilies({QStringLiteral("Kaiti SC"), QStringLiteral("KaiTi"), QStringLiteral("AR PL UKai CN"),
                          QStringLiteral("Noto Serif CJK SC")});
    else
        font.setFamilies({QStringLiteral("Noto Serif CJK SC"), QStringLiteral("Songti SC"), QStringLiteral("SimSun")});
    font.setStyleHint(QFont::Serif);
    if (!selectedFamily.isEmpty()) font.setFamilies({selectedFamily});
    font.setPointSizeF(pointSize * fontScale);
    font.setBold(true);
    return font;
}

QFont numberFont(qreal pointSize) {
    QFont font = displayFont(pointSize);
    if (selectedFamily.isEmpty()) font.setFamilies({QStringLiteral("Georgia"), QStringLiteral("Noto Serif CJK SC")});
    font.setItalic(true);
    return font;
}

QColor statusInk(StatusTone tone, const Theme &theme) {
    switch (tone) {
    case StatusTone::Success: return theme.success;
    case StatusTone::Danger: return theme.danger;
    case StatusTone::Interactive: return theme.interactive;
    case StatusTone::Muted: return theme.muted;
    }
    return theme.muted;
}

QFont appFont(qreal pointSize, int weight) {
    QFont font(selectedFamily.isEmpty() ? QStringLiteral("Noto Sans CJK SC") : selectedFamily);
    font.setStyleHint(QFont::SansSerif);
    font.setPointSizeF(pointSize * fontScale);
    if (weight >= 0) font.setWeight(static_cast<QFont::Weight>(weight));
    return font;
}

QPushButton *makeButton(const QString &text, const QString &role, QWidget *parent) {
    auto *button = new QPushButton(text, parent);
    button->setProperty("role", role);
    button->setCursor(Qt::PointingHandCursor);
    button->setMinimumHeight(role == QLatin1String("segment") || role == QLatin1String("tab") ? 32 : 35);
    setUiFont(button, 10.5, QFont::Medium);
    return button;
}

QString dateText(const QDate &date) {
    if (!date.isValid()) return QStringLiteral("—");
    return QLocale().toString(date, QLocale::ShortFormat);
}

QString dateRangeText(const QDate &start, const QDate &end) {
    if (start.isValid() && end.isValid()) return QStringLiteral("%1 – %2").arg(dateText(start), dateText(end));
    if (start.isValid()) return QStringLiteral("%1 起").arg(dateText(start));
    if (end.isValid()) return QStringLiteral("截至 %1").arg(dateText(end));
    return QStringLiteral("—");
}

QString shortDateText(const QDate &date) {
    return date.isValid() ? QLocale().toString(date, QStringLiteral("M/d")) : QStringLiteral("—");
}

QString shortDateRangeText(const QDate &start, const QDate &end) {
    if (start.isValid() && end.isValid()) {
        if (start == end) return shortDateText(end);
        if (start.year() != end.year()) return dateRangeText(start, end);
        return QStringLiteral("%1 至 %2").arg(shortDateText(start), shortDateText(end));
    }
    if (start.isValid()) return QStringLiteral("%1 起").arg(shortDateText(start));
    if (end.isValid()) return QStringLiteral("截至 %1").arg(shortDateText(end));
    return QStringLiteral("—");
}
