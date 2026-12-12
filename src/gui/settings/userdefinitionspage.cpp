// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/settings/userdefinitionspage.h"

#include "core/settings/settings.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/editor/syntaxhighlighter.h"
#include "gui/theme/themeappearance.h"
#include "gui/theme/uiconfig.h"

#include <QFontMetrics>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTextBlock>
#include <QVBoxLayout>

#include <utility>

using ThemeAppearance::ThemeSurfaceColors;
using ThemeAppearance::generatedSurfaceColors;
using ThemeAppearance::themeSurfaceForShadeIndex;

UserDefinitionsPage::UserDefinitionsPage(QWidget* parent)
    : SettingsPageWidget(parent)
{
    setObjectName(QStringLiteral("UserDefinitionsPage"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    m_editor = new QPlainTextEdit(this);
    m_editor->setObjectName(QStringLiteral("UserDefinitionsEditor"));
    m_editor->setPlaceholderText(MainWindow::tr("Examples:\n"
                                                "my_rate=1.25\n"
                                                "f(x)=x^2+1\n"
                                                "[cm_s]=[centimetre/second]"));
    m_editor->setAccessibleName(MainWindow::tr("User Definitions"));
    m_highlighter = new SyntaxHighlighter(m_editor);

    m_lineNumbers = new QPlainTextEdit(this);
    m_lineNumbers->setObjectName(QStringLiteral("UserDefinitionsLineNumbers"));
    m_lineNumbers->setReadOnly(true);
    m_lineNumbers->setFrameStyle(QFrame::NoFrame);
    m_lineNumbers->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_lineNumbers->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_lineNumbers->setWordWrapMode(QTextOption::NoWrap);
    m_lineNumbers->setTextInteractionFlags(Qt::NoTextInteraction);
    m_lineNumbers->setFocusPolicy(Qt::NoFocus);
    m_lineNumbers->setFixedWidth(36);
    m_lineNumbers->setFont(m_editor->font());

    auto* editorRow = new QWidget(this);
    auto* editorRowLayout = new QHBoxLayout(editorRow);
    editorRowLayout->setContentsMargins(0, 0, 0, 0);
    editorRowLayout->setSpacing(0);
    editorRowLayout->addWidget(m_lineNumbers);
    editorRowLayout->addWidget(m_editor);
    layout->addWidget(editorRow, 1);

    m_info = new QLabel(
        MainWindow::tr("One definition per line. All sessions load these definitions, "
                       "and they replace session definitions with the same name."),
        this);
    m_info->setObjectName(QStringLiteral("UserDefinitionsInfo"));
    m_info->setWordWrap(true);
    m_editor->setAccessibleDescription(m_info->text());

    auto* validate = new QPushButton(MainWindow::tr("Validate"), this);
    validate->setObjectName(QStringLiteral("ValidateUserDefinitionsButton"));
    validate->setAutoDefault(false);
    validate->setToolTip(MainWindow::tr("Try the definitions without applying them."));
    auto* footer = new QHBoxLayout;
    footer->addWidget(m_info, 1);
    footer->addWidget(validate, 0, Qt::AlignTop);
    layout->addLayout(footer);

    connect(m_editor, &QPlainTextEdit::textChanged, this, [this]() {
        updateLineNumbers();
        emit pendingChangesChanged();
    });
    connect(m_editor->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int value) {
        m_lineNumbers->verticalScrollBar()->setValue(value);
    });
    connect(validate, &QPushButton::clicked, this, [this]() { showCheck(); });
    load();
    updateTheme();
}

void UserDefinitionsPage::setBindings(MainWindow* window,
                                      std::function<UserDefinitions::ImportResult(const QString&)> check,
                                      std::function<void(const QString&)> apply)
{
    m_check = std::move(check);
    m_apply = std::move(apply);
    for (const QMetaObject::Connection& connection : std::as_const(m_windowConnections))
        disconnect(connection);
    m_windowConnections = {
        connect(window, &MainWindow::colorSchemeChanged, this, [this]() { updateTheme(); }),
        connect(window, &MainWindow::syntaxHighlightingChanged, this,
                [this]() { m_highlighter->rehighlight(); })
    };
}

bool UserDefinitionsPage::hasPendingChanges() const
{
    return m_editor->toPlainText() != m_loaded;
}

bool UserDefinitionsPage::applyChanges()
{
    const QString text = m_editor->toPlainText();
    // Definitions with errors stay here, so the user can correct them.
    if (m_check) {
        const UserDefinitions::ImportResult check = m_check(text);
        if (!check.ignoredLineNumbers.isEmpty()) {
            emit showRequested();
            QMessageBox box(QMessageBox::Warning, MainWindow::tr("User Definitions"),
                            MainWindow::tr("The user definitions have errors and were not applied."),
                            QMessageBox::Ok, this);
            box.setInformativeText(
                MainWindow::tr("Correct or remove these lines: %1").arg(lineList(check.ignoredLineNumbers)));
            box.exec();
            showLine(check.ignoredLineNumbers.constFirst());
            return false;
        }
    }
    if (m_apply)
        m_apply(text);
    m_loaded = text;
    emit pendingChangesChanged();
    return true;
}

void UserDefinitionsPage::discardChanges()
{
    load();
    emit pendingChangesChanged();
}

void UserDefinitionsPage::refresh()
{
    // The dock style can change too.
    updateLineNumberColors();
    if (!hasPendingChanges() && Settings::instance()->startupUserDefinitions != m_loaded)
        load();
}

bool UserDefinitionsPage::search(const QStringList& words, const QString& context)
{
    return matchesSearch(m_info->text(), words, context);
}

void UserDefinitionsPage::focusFirstMatch()
{
    m_editor->setFocus(Qt::OtherFocusReason);
}

QString UserDefinitionsPage::lineList(const QList<int>& lines)
{
    QStringList numbers;
    for (int line : lines)
        numbers.append(QLocale().toString(line));
    return QLocale().createSeparatedList(numbers);
}

void UserDefinitionsPage::showCheck()
{
    if (!m_check)
        return;
    const UserDefinitions::ImportResult check = m_check(m_editor->toPlainText());
    QMessageBox::information(
        this, MainWindow::tr("Test Results"),
        MainWindow::tr("Imported variables: %1\nImported functions: %2\nImported units: %3\nLine numbers with errors: %4")
            .arg(check.variables)
            .arg(check.functions)
            .arg(check.units)
            .arg(check.ignoredLineNumbers.isEmpty() ? MainWindow::tr("none") : lineList(check.ignoredLineNumbers)));
    if (!check.ignoredLineNumbers.isEmpty())
        showLine(check.ignoredLineNumbers.constFirst());
}

void UserDefinitionsPage::showLine(int line)
{
    const QTextBlock block = m_editor->document()->findBlockByNumber(line - 1);
    if (!block.isValid())
        return;
    QTextCursor cursor(block);
    m_editor->setTextCursor(cursor);
    m_editor->ensureCursorVisible();
    m_editor->setFocus(Qt::OtherFocusReason);
}

void UserDefinitionsPage::load()
{
    m_loaded = Settings::instance()->startupUserDefinitions;
    m_editor->setPlainText(m_loaded);
}

void UserDefinitionsPage::updateLineNumbers()
{
    QStringList lines;
    lines.reserve(m_editor->blockCount());
    for (int line = 1; line <= m_editor->blockCount(); ++line)
        lines.append(QString::number(line));
    m_lineNumbers->setPlainText(lines.join(QLatin1Char('\n')));
    m_lineNumbers->verticalScrollBar()->setValue(m_editor->verticalScrollBar()->value());
}

void UserDefinitionsPage::updateLineNumberColors()
{
    const Settings* settings = Settings::instance();
    QColor background;
    QColor text;
    if (settings->dockAppearance == Settings::DockAppearanceSpeedCrunch) {
        // The same shade as the docks.
        const ThemeSurfaceColors dock =
            themeSurfaceForShadeIndex(generatedSurfaceColors(settings), UiConfig::DockBackgroundShade);
        background = dock.background;
        text = dock.foreground;
    } else {
        background = m_editor->palette().color(QPalette::AlternateBase);
        text = m_editor->palette().color(QPalette::Text);
    }
    // Dimmer than the definitions, but still readable.
    const QColor mixed = QColor::fromRgbF((text.redF() * 2 + background.redF()) / 3,
                                          (text.greenF() * 2 + background.greenF()) / 3,
                                          (text.blueF() * 2 + background.blueF()) / 3);
    const QColor foreground =
        legibleForegroundForBackground(background, mixed, UiConfig::HintTextMinimumContrast);
    const QString styleSheet = QStringLiteral("QPlainTextEdit { background: %1; color: %2; }")
                                   .arg(background.name(), foreground.name());
    if (m_lineNumbers->styleSheet() != styleSheet)
        m_lineNumbers->setStyleSheet(styleSheet);
}

void UserDefinitionsPage::updateTheme()
{
    m_highlighter->update();
    QPalette palette = m_editor->palette();
    for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        // The text cursor is painted with the Text color, so it must stay
        // readable on the color scheme background, like the hint.
        const QColor foreground = aaForegroundForBackground(palette.color(group, QPalette::Base));
        palette.setColor(group, QPalette::Text, foreground);
        palette.setColor(group, QPalette::PlaceholderText, foreground);
    }
    m_editor->setPalette(palette);
    m_editor->viewport()->setPalette(palette);
    updateLineNumberColors();
}
