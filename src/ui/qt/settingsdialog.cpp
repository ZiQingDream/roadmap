#include "settingsdialog.hpp"
#include "theme.hpp"
#include "shortcuteditor.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QFontDatabase>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QTabWidget>
#include <QVBoxLayout>

bool editPreferences(QWidget *parent, const PreferenceStore &store, Preferences base,
                     int deepest, Preferences &saved, bool showShortcuts) {
    QDialog dialog(parent);
    dialog.setObjectName("workbenchSettings");
    dialog.setWindowTitle("设置");
    dialog.resize(740, 560);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(22, 18, 22, 18);
    layout->setSpacing(14);
    auto *tabs = new QTabWidget(&dialog);
    layout->addWidget(tabs, 1);
    const auto page = [&](const QString &title) {
        auto *body = new QWidget(tabs);
        tabs->addTab(body, title);
        auto *form = new QFormLayout(body);
        form->setContentsMargins(20, 22, 20, 20);
        form->setSpacing(16);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        return form;
    };
    auto *general = page("常规");
    auto *window = new QCheckBox("记住窗口大小和位置");
    auto *docks = new QCheckBox("记住各视图停靠布局");
    window->setObjectName("rememberWindow");
    docks->setObjectName("rememberDocks");
    window->setChecked(base.rememberWindow);
    docks->setChecked(base.rememberDocks);
    general->addRow(window);
    general->addRow(docks);
    auto *note = new QLabel("关闭记忆后，确定时会清除对应的已保存布局。当前窗口保持原样。");
    note->setWordWrap(true);
    general->addRow(note);

    auto *tasks = page("任务与层级");
    auto *unlimited = new QCheckBox("不限制");
    unlimited->setObjectName("unlimited");
    auto *depth = new QLineEdit;
    depth->setObjectName("maxTaskDepth");
    depth->setPlaceholderText("输入正整数，顶层任务为第 1 层");
    auto *impact = new QLabel;
    impact->setObjectName("depthImpact");
    impact->setWordWrap(true);
    tasks->addRow("最大任务层级", unlimited);
    tasks->addRow("层级上限", depth);
    tasks->addRow(new QLabel(QStringLiteral("当前项目最深层级为 %1 层，包含所有计划的未归档任务。").arg(deepest)));
    tasks->addRow(impact);
    const auto limit = [&] {
        if (unlimited->isChecked()) return 0;
        const int value = depth->text().trimmed().toInt();
        return value > 0 ? value : -1;
    };
    const auto updateDepth = [&] {
        depth->setEnabled(!unlimited->isChecked());
        impact->setText(limit() < 0 ? "请输入大于 0 的整数。" :
            limit() && limit() < deepest ? "已有超限任务会完整保留，可继续编辑或逐层上移。新建和移动不得加深超限分支。" :
            "仅限制新建和移动。任务进度、依赖、浏览和撤销不受限制。");
    };
    QObject::connect(unlimited, &QCheckBox::toggled, &dialog, updateDepth);
    QObject::connect(depth, &QLineEdit::textChanged, &dialog, updateDepth);
    unlimited->setChecked(!base.maxDepth);
    if (base.maxDepth) depth->setText(QString::number(base.maxDepth));
    updateDepth();

    auto *appearance = page("外观");
    auto *theme = new QComboBox;
    theme->setObjectName("theme");
    theme->addItems({"浅色", "深色"});
    theme->setCurrentIndex(base.dark);
    auto *font = new QComboBox;
    font->setObjectName("fontFamily");
    font->setMaxVisibleItems(14);
    font->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    font->addItem("工作台默认", QString());
    const auto families = QFontDatabase().families();
    for (const auto &family : families) font->addItem(family, family);
    if (!base.font.isEmpty() && !families.contains(base.font))
        font->addItem(base.font + "（未安装，暂用工作台默认）", base.font);
    font->setCurrentIndex(font->findData(base.font));
    auto *scale = new QComboBox;
    scale->setObjectName("fontScale");
    for (int ratio : {90, 100, 110, 125}) scale->addItem(QString::number(ratio) + "%", ratio);
    scale->setCurrentIndex(scale->findData(base.scale));
    auto *preview = new QLabel("项目路线图  ·  Roadmap\n发布计划   2026-12-14    8 / 12");
    preview->setObjectName("fontPreview");
    preview->setWordWrap(true);
    preview->setMargin(18);
    appearance->addRow("主题", theme);
    appearance->addRow("界面字体", font);
    appearance->addRow("文字大小", scale);
    appearance->addRow(preview);
    const auto refresh = [&] {
        const auto colors = theme->currentIndex() ? Theme::darkTheme() : Theme::light();
        const auto family = font->currentData().toString();
        QFont sample(families.contains(family) ? family : QStringLiteral("Noto Sans CJK SC"));
        sample.setPointSizeF(12.0 * scale->currentData().toInt() / 100);
        preview->setFont(sample);
        preview->setStyleSheet(QStringLiteral("background:%1; color:%2; border:1px solid %3; border-radius:6px;")
            .arg(colors.surface.name(), colors.text.name(), colors.outline.name()));
    };
    for (auto *combo : {theme, font, scale})
        QObject::connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, refresh);
    refresh();

    auto *editor = new ShortcutEditor(base.shortcuts, tabs);
    tabs->addTab(editor, "快捷键");
    if (showShortcuts) tabs->setCurrentWidget(editor);
    auto *error = new QLabel;
    error->setObjectName("settingsError");
    error->setWordWrap(true);
    error->setTextFormat(Qt::PlainText);
    error->hide();
    layout->addWidget(error);
    auto *buttons = new QHBoxLayout;
    auto *reset = makeButton("恢复本页默认", "secondary", &dialog);
    auto *cancel = makeButton("取消", "quiet", &dialog);
    auto *ok = makeButton("确定", "primary", &dialog);
    ok->setObjectName("saveSettings");
    ok->setDefault(true);
    buttons->addWidget(reset);
    buttons->addStretch();
    buttons->addWidget(cancel);
    buttons->addWidget(ok);
    layout->addLayout(buttons);
    QObject::connect(reset, &QPushButton::clicked, &dialog, [&] {
        switch (tabs->currentIndex()) {
        case 0: window->setChecked(true); docks->setChecked(true); break;
        case 1: unlimited->setChecked(true); depth->clear(); break;
        case 2: theme->setCurrentIndex(0); font->setCurrentIndex(0); scale->setCurrentIndex(1); break;
        case 3: editor->reset(); break;
        }
        error->hide();
    });
    QObject::connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    QObject::connect(ok, &QPushButton::clicked, &dialog, [&] {
        if (limit() < 0) {
            tabs->setCurrentIndex(1);
            depth->setFocus();
            return;
        }
        auto draft = base;
        draft.rememberWindow = window->isChecked();
        draft.rememberDocks = docks->isChecked();
        draft.maxDepth = limit();
        draft.dark = theme->currentIndex() == 1;
        draft.font = font->currentData().toString();
        draft.scale = scale->currentData().toInt();
        draft.shortcuts = editor->value();
        auto problem = store.save(base, draft, saved, [&](const QJsonObject &keys, const QJsonObject &latest) {
            const auto conflicts = Shortcuts::resolve(keys).conflicts;
            if (conflicts.isEmpty()) return QString();
            base.shortcuts = latest;
            editor->rebase(keys);
            tabs->setCurrentWidget(editor);
            return QStringLiteral("快捷键有冲突。请重新选择按键，或选中目标命令并转移按键后再确定。");
        });
        if (!problem.isEmpty()) {
            error->setText(problem);
            error->show();
            return;
        }
        dialog.accept();
    });
    return dialog.exec() == QDialog::Accepted;
}
