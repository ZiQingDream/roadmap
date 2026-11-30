#include "theme.hpp"

#include <QLocale>
#include <QPalette>

namespace {

QString hex(const QColor &color) {
    return color.name(QColor::HexRgb);
}

}  // namespace

Theme Theme::light() {
    Theme theme;
    theme.dark = false;
    theme.canvas = QColor("#F2F6FC");
    theme.surface = QColor("#FFFFFF");
    theme.sidebar = QColor("#F7F9FD");
    theme.text = QColor("#152343");
    theme.muted = QColor("#53627B");
    theme.hairline = QColor("#DCE3EF");
    theme.outline = QColor("#6E86A8");
    theme.interactive = QColor("#234CC6");
    theme.interactiveHover = QColor("#193DA7");
    theme.soft = QColor("#EAF0FF");
    theme.onInteractive = QColor("#FFFFFF");
    theme.success = QColor("#14543F");
    theme.successSoft = QColor("#E8F5EF");
    theme.warning = QColor("#783E05");
    theme.warningSoft = QColor("#FFF1DF");
    theme.danger = QColor("#8B2936");
    theme.dangerSoft = QColor("#FCECEF");
    theme.link = QColor("#5C7090");
    theme.cross = QColor("#7058BB");
    theme.focus = QColor("#315BDD");
    theme.conflict = QColor("#B7464C");
    theme.reference = QColor("#5A4A88");
    theme.zone = QColor("#E4EDF9");
    theme.zoneAlt = QColor("#E9E4F7");
    theme.zoneText = QColor("#36568C");
    theme.zoneTextAlt = QColor("#5E4A98");
    theme.dot = QColor("#C5D2E4");
    theme.disabledBg = QColor("#EDF1F6");
    theme.disabledText = QColor("#59677D");
    return theme;
}

Theme Theme::darkTheme() {
    Theme theme;
    theme.dark = true;
    theme.canvas = QColor("#121820");
    theme.surface = QColor("#1B2433");
    theme.sidebar = QColor("#161E2C");
    theme.text = QColor("#E8EEF8");
    theme.muted = QColor("#A8B6CC");
    theme.hairline = QColor("#2C3A50");
    theme.outline = QColor("#6A7E9A");
    theme.interactive = QColor("#4C6AD4");
    theme.interactiveHover = QColor("#3E5BC4");
    theme.soft = QColor("#243456");
    theme.onInteractive = QColor("#FFFFFF");
    theme.success = QColor("#8EE0C2");
    theme.successSoft = QColor("#143028");
    theme.warning = QColor("#F0C48A");
    theme.warningSoft = QColor("#2A1C0C");
    theme.danger = QColor("#F0A8AE");
    theme.dangerSoft = QColor("#2C1218");
    theme.link = QColor("#8EA0BC");
    theme.cross = QColor("#C4B6F0");
    theme.focus = QColor("#8EAAFF");
    theme.conflict = QColor("#FF8E96");
    theme.reference = QColor("#C4B6F0");
    theme.zone = QColor("#1A2838");
    theme.zoneAlt = QColor("#241E36");
    theme.zoneText = QColor("#A8B6CC");
    theme.zoneTextAlt = QColor("#C4B6F0");
    theme.dot = QColor("#2A384C");
    theme.disabledBg = QColor("#2A3446");
    theme.disabledText = QColor("#8B9BB3");
    return theme;
}

QString Theme::styleSheet() const {
    QString sheet = QStringLiteral(R"(
QMainWindow, QDialog { background: @canvas; color: @text; }
QMenuBar { background: @surface; color: @text; }
QMenuBar::item:selected, QMenu::item:selected { background: @soft; color: @text; }
QMenu { background: @surface; color: @text; border: 1px solid @hairline; }
QToolBar { background: @surface; border: none; border-bottom: 1px solid @hairline; spacing: 8px; padding: 8px 16px; }
QStatusBar { background: @surface; color: @muted; border-top: 1px solid @hairline; }
QDockWidget { color: @text; }
QDockWidget::title { background: @sidebar; color: @text; padding: 8px 12px; border-bottom: 1px solid @hairline; text-align: left; }
QMainWindow::separator { background: @hairline; width: 1px; height: 1px; }
QLabel { color: @text; }
QLabel[role="muted"] { color: @muted; }
QLabel#formError { background: @dangerSoft; color: @danger; border-radius: 6px; padding: 8px; }
QLineEdit, QDateEdit, QComboBox, QPlainTextEdit, QDoubleSpinBox, QSpinBox {
  background: @surface; color: @text; border: 1px solid @outline; border-radius: 7px; padding: 4px 8px; min-height: 28px;
}
QLineEdit:focus, QDateEdit:focus, QComboBox:focus, QPlainTextEdit:focus, QDoubleSpinBox:focus { border: 2px solid @interactive; }
QLineEdit:disabled, QDateEdit:disabled, QComboBox:disabled, QPlainTextEdit:disabled { background: @disabled; color: @disabledText; }
QPushButton { color: @text; background: transparent; border: 1px solid transparent; border-radius: 7px; padding: 4px 12px; }
QPushButton:focus { border: 2px solid @interactive; }
QPushButton[role="primary"] { background: @interactive; color: @on; border: 1px solid @interactive; }
QPushButton[role="primary"]:hover { background: @hover; }
QPushButton[role="primary"]:disabled { background: @disabled; color: @disabledText; border-color: @hairline; }
QPushButton[role="secondary"] { background: @surface; color: @text; border: 1px solid @outline; }
QPushButton[role="secondary"]:hover { background: @soft; color: @interactive; border-color: @interactive; }
QPushButton[role="secondary"]:disabled, QPushButton[role="quiet"]:disabled { background: @disabled; color: @disabledText; border-color: @hairline; }
QPushButton[role="quiet"] { background: transparent; color: @muted; }
QPushButton[role="quiet"]:hover { background: @soft; color: @interactive; }
QPushButton[role="segment"] { background: transparent; color: @muted; min-width: 74px; min-height: 32px; border-radius: 7px; }
QPushButton[role="segment"]:hover { color: @interactive; background: @soft; }
QPushButton[role="segment"]:checked { background: @surface; color: @text; border: 1px solid @hairline; }
QFrame#switcher { background: @canvas; border-radius: 8px; }
QFrame#headerBar, QFrame#canvasBar { background: @surface; border: none; border-bottom: 1px solid @hairline; }
QFrame#legendBar { background: @surface; border: none; border-top: 1px solid @hairline; }
QPushButton#planButton { text-align: left; padding: 8px 12px; min-height: 40px; border: none; border-left: 3px solid transparent; border-radius: 8px; color: @muted; background: transparent; }
QPushButton#planButton:hover { background: @soft; color: @text; }
QPushButton#planButton:checked { background: @soft; color: @interactive; border-left: 3px solid @interactive; }
QTableWidget { background: @surface; color: @text; gridline-color: @hairline; border: none; }
QHeaderView::section { background: @sidebar; color: @muted; border: none; border-bottom: 1px solid @hairline; padding: 8px; }
QTableWidget::item:selected { background: @soft; color: @text; }
QScrollArea, QAbstractScrollArea { background: @surface; border: none; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 0; }
QScrollBar::handle:vertical { background: @outline; border-radius: 4px; min-height: 24px; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; }
QCheckBox { color: @text; spacing: 8px; }
QComboBox QAbstractItemView { background: @surface; color: @text; selection-background-color: @soft; selection-color: @text; }
)");
    const struct { const char *token; QColor color; } map[] = {
        {"@canvas", canvas}, {"@surface", surface}, {"@sidebar", sidebar}, {"@text", text},
        {"@muted", muted}, {"@hairline", hairline}, {"@outline", outline}, {"@interactive", interactive},
        {"@hover", interactiveHover}, {"@soft", soft}, {"@on", onInteractive}, {"@disabledText", disabledText},
        {"@disabled", disabledBg}, {"@dangerSoft", dangerSoft}, {"@danger", danger},
    };
    for (const auto &item : map) sheet.replace(QLatin1String(item.token), hex(item.color));
    return sheet;
}

void Theme::apply(QApplication *app) const {
    QPalette palette;
    palette.setColor(QPalette::Window, canvas);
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

QFont appFont(qreal pointSize, int weight) {
    QFont font(QStringLiteral("Noto Sans CJK SC"));
    font.setStyleHint(QFont::SansSerif);
    font.setPointSizeF(pointSize);
    if (weight >= 0) font.setWeight(static_cast<QFont::Weight>(weight));
    return font;
}

QPushButton *makeButton(const QString &text, const QString &role, QWidget *parent) {
    auto *button = new QPushButton(text, parent);
    button->setProperty("role", role);
    button->setCursor(Qt::PointingHandCursor);
    button->setMinimumHeight(role == QLatin1String("segment") ? 32 : 36);
    button->setFont(appFont(role == QLatin1String("quiet") ? 10.5 : 12, QFont::Medium));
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
