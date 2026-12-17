// SPDX-FileCopyrightText: 2007-2020, 2022, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "base/applicationlogging.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/mainwindow/mainwindowcontrols.h"
#include "gui/mainwindow/mainwindowdocklayout.h"
#include "gui/mainwindow/mainwindowworkspace.h"
#include "gui/help/diagnosticsdialog.h"
#include "base/startupdiagnostics.h"
#include "gui/theme/startupappearance.h"
#include "gui/theme/menustyleutils.h"
#include "gui/mainwindow/mainwindowregistry.h"

#include "base/complexform.h"
#include "core/evaluator/constants.h"
#include "core/evaluator/evaluator.h"
#include "core/evaluator/functions.h"
#include "core/format/factoredformformat.h"
#include "gui/mainwindow/longtaskrunner.h"
#include "core/format/numberformatter.h"
#include "math/algebra/factoredform.h"
#include "base/multiplicationsign.h"
#include "base/regexpatterns.h"
#include "core/settings/settings.h"
#include "core/session/session.h"
#include "core/session/sessionjsonkeys.h"
#include "core/session/sessionstore.h"
#include "core/session/userdefinitions.h"
#include "base/unicodechars.h"
#include "core/evaluator/variable.h"
#include "core/session/sessionhistory.h"
#include "core/evaluator/userfunction.h"
#include "gui/help/aboutbox.h"
#include "gui/docks/bitfieldwidget.h"
#include "gui/docks/bookdock.h"
#include "gui/docks/genericdock.h"
#include "gui/docks/constantswidget.h"
#include "gui/docks/dockappearance.h"
#include "gui/docks/dockchrome.h"
#include "gui/docks/dockcomboboxchevron.h"
#include "gui/docks/dockliststyle.h"
#include "gui/editor/editorutils.h"
#include "gui/docks/functionswidget.h"
#include "gui/docks/unitswidget.h"
#include "gui/docks/historywidget.h"
#include "gui/docks/userfunctionlistwidget.h"
#include "gui/docks/userunitlistwidget.h"
#include "gui/docks/variablelistwidget.h"
#ifdef SPEEDCRUNCH_ENABLE_UPDATE_CHECKS
#include "gui/help/versioncheck.h"
#endif
#include "gui/editor/editor.h"
#include "gui/docks/expressionpreviewdock.h"
#include "gui/docks/historywidget.h"
#include "gui/help/manualwindow.h"
#include "gui/display/mathpreviewlayout.h"
#include "gui/plots/plotswidget.h"
#include "gui/settings/notationandprecisiondialog.h"
#include "gui/theme/oklchutils.h"
#include "gui/export/pdfsessionexport.h"
#include "gui/mainwindow/windowplatform.h"
#include "gui/docks/splittertreeutils.h"
#include "core/help/manualserver.h"
#include "gui/display/resultdisplay.h"
#include "gui/docks/sessionpanewidgets.h"
#include "gui/settings/settingsdialog.h"
#include "gui/display/resultlineformatutils.h"
#include "gui/editor/syntaxhighlighter.h"
#include "gui/theme/themedlineedit.h"
#include "gui/theme/themeappearance.h"
#include "gui/theme/lineeditstyleutils.h"
#include "gui/theme/maclineeditstyle.h"
#include "gui/theme/tooltipstyleutils.h"
#include "gui/theme/uiconfig.h"
#include "gui/text/fontsmoothing.h"
#include "gui/text/uilanguagefont.h"
#include "math/cmath.h"
#include "math/floatnum/floatconfig.h"
#include "base/mathdsl.h"
#include "math/units/units.h"

#include <QLatin1String>
#include <QLocale>
#include <QTextStream>
#include <QTimer>
#include <QTranslator>
#include <QUrl>
#include <QAction>
#include <QActionGroup>
#include <QAbstractScrollArea>
#include <QApplication>
#include <QStyleHints>
#include <QClipboard>
#include <QCloseEvent>
#include <QCheckBox>
#include <QCoreApplication>
#include <QCursor>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFont>
#include <QFrame>
#include <QHelpEvent>
#include <QHeaderView>
#include <QImage>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMetaObject>
#include <QMessageBox>
#include <QMouseEvent>
#include <QMimeData>
#include <QOperatingSystemVersion>
#include <QPlainTextEdit>
#include <QPixmap>
#include <QRadioButton>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QGuiApplication>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSplitter>
#include <QSplitterHandle>
#include <QStandardPaths>
#include <QScrollBar>
#include <QTextBrowser>
#include <QSaveFile>
#include <QScopedValueRollback>
#include <QSet>
#include <QStatusBar>
#include <QStyle>
#include <QStyleOptionComboBox>
#include <QStyleOption>
#include <QTabBar>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QTextOption>
#include <QToolButton>
#include <QToolTip>
#include <QWindow>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <QtMath>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUuid>

#include <algorithm>
#include <functional>
#include <limits>
#include <memory>
#include <utility>
#include <vector>
#ifdef Q_OS_WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#endif // Q_OS_WIN32

namespace MainWindowRegistry {

QList<QPointer<MainWindow>>& allMainWindows()
{
    static QList<QPointer<MainWindow>> windows;
    return windows;
}

QPointer<MainWindow>& lastActiveMainWindow()
{
    static QPointer<MainWindow> window;
    return window;
}

} // namespace MainWindowRegistry

namespace {
using MainWindowRegistry::activeMainWindowForMenuAction;
using MainWindowRegistry::allMainWindows;
using MainWindowRegistry::lastActiveMainWindow;
using WorkspaceFocus::windowFocus;
using SessionPaneWidgets::deletePaneAfterSessionTabDrag;
using SessionPaneWidgets::paneWidgetForDisplay;
using ThemeAppearance::GeneratedThemeSurfaces;
using ThemeAppearance::applyEditorCompletionAppearance;
using ThemeAppearance::applyThemeBackgroundRoleToWidget;
using ThemeAppearance::ThemeScrollBarColors;
using ThemeAppearance::ThemeSurfaceColors;
using ThemeAppearance::activeColorScheme;
using ThemeAppearance::generatedSurfaceColors;
using ThemeAppearance::paletteForThemeSurface;
using ThemeAppearance::popupToolTipTheme;
using ThemeAppearance::resultToolTipTheme;
using ThemeAppearance::scrollBarStyleSheet;
using ThemeAppearance::scrollBarColorsForSurfaceIndex;
using ThemeAppearance::setStyleSheetIfChanged;
using ThemeAppearance::themeSurfaceForShadeIndex;

constexpr const char* kFeedbackUrl = "https://www.speedcrunch.org/issues.html";
constexpr const char* kCommunityUrl = "https://speedcrunch.org/community.html";
constexpr const char* kSourceUrl = "https://www.speedcrunch.org/source.html";
constexpr const char* kDonateUrl = "https://www.speedcrunch.org/donate.html";

bool g_restoringExtraWindows = false;
bool g_multiWindowSpawnDone = false;

void queueSessionSave(const Session& session, const QString& filePath)
{
    if (session.isPrivate())
        return;
    SessionStore::ensureSessionsPath();

    QJsonObject json;
    session.serialize(json);
    SessionStore::saveSessionAsync(std::move(json), filePath);
}

QJsonObject persistentSessionLayout(QJsonObject node, const QSet<QString>& privateNames)
{
    if (node.contains(QStringLiteral("tabs"))) {
        QJsonArray tabs;
        for (const QJsonValue& value : node.value(QStringLiteral("tabs")).toArray()) {
            const QString name = value.toObject().value(QStringLiteral("name")).toString();
            if (!privateNames.contains(name))
                tabs.append(value);
        }
        node.insert(QStringLiteral("tabs"), tabs);
        if (privateNames.contains(node.value(QStringLiteral("active")).toString()))
            node.insert(QStringLiteral("active"), tabs.isEmpty()
                ? QString() : tabs.first().toObject().value(QStringLiteral("name")).toString());
        if (tabs.isEmpty())
            return QJsonObject();
    }
    if (node.contains(QStringLiteral("children"))) {
        QJsonArray children;
        QJsonArray sizes;
        const QJsonArray oldChildren = node.value(QStringLiteral("children")).toArray();
        const QJsonArray oldSizes = node.value(QStringLiteral("sizes")).toArray();
        for (int i = 0; i < oldChildren.size(); ++i) {
            const QJsonObject child = persistentSessionLayout(oldChildren.at(i).toObject(), privateNames);
            if (!child.isEmpty()) {
                children.append(child);
                sizes.append(i < oldSizes.size() ? oldSizes.at(i) : QJsonValue(1));
            }
        }
        if (children.isEmpty())
            return QJsonObject();
        node.insert(QStringLiteral("children"), children);
        node.insert(QStringLiteral("sizes"), sizes);
    }
    return node;
}

bool isReusableUntitledSession(const Session* session)
{
    if (session == nullptr || session->isPrivate() || !session->historyIsEmpty())
        return false;

    const Evaluator* evaluator = session->evaluator();
    const QList<Variable> variables = session->variablesToList();
    for (const Variable& variable : variables) {
        if (variable.type() != Variable::BuiltIn
            && !(evaluator && evaluator->isGlobalUserVariable(variable.identifier())))
            return false;
    }

    const QList<UserFunction> functions = session->UserFunctionsToList();
    for (const UserFunction& function : functions) {
        if (!(evaluator && evaluator->isGlobalUserFunction(function.name())))
            return false;
    }

    const QList<UserUnit> units = session->userUnitsToList();
    for (const UserUnit& unit : units) {
        if (!(evaluator && evaluator->isGlobalUserUnit(unit.name())))
            return false;
    }

    return true;
}

bool sessionHasPersistableContent(const Session* session)
{
    if (session == nullptr)
        return false;
    if (session->isPlot() || !session->historyIsEmpty())
        return true;

    const Evaluator* evaluator = session->evaluator();
    const QList<Variable> variables = session->variablesToList();
    for (const Variable& variable : variables) {
        if (variable.type() != Variable::BuiltIn
            && !(evaluator && evaluator->isGlobalUserVariable(variable.identifier()))) {
            return true;
        }
    }

    const QList<UserFunction> functions = session->UserFunctionsToList();
    for (const UserFunction& function : functions) {
        if (!(evaluator && evaluator->isGlobalUserFunction(function.name())))
            return true;
    }

    const QList<UserUnit> units = session->userUnitsToList();
    for (const UserUnit& unit : units) {
        if (!(evaluator && evaluator->isGlobalUserUnit(unit.name())))
            return true;
    }

    return false;
}

bool shouldDeleteSessionFileOnClose(const QString& sessionName, const Session* session)
{
    return SessionStore::untitledSessionNumber(sessionName) > 0 && isReusableUntitledSession(session);
}

QJsonObject editorState(Editor* editor)
{
    QJsonObject state;
    if (editor == nullptr)
        return state;

    state.insert(QStringLiteral("text"), editor->text());
    state.insert(QStringLiteral("cursor"), editor->cursorPosition());
    return state;
}

void restoreEditorState(Editor* editor, const QJsonObject& state, const QString& fallbackText)
{
    if (editor == nullptr)
        return;

    const QString text = state.value(QStringLiteral("text")).toString(fallbackText);
    const int cursor = state.contains(QStringLiteral("cursor"))
        ? state.value(QStringLiteral("cursor")).toInt(text.size())
        : text.size();
    {
        const QSignalBlocker blocker(editor);
        editor->setText(text);
        editor->setCursorPosition(qBound(0, cursor, text.size()));
    }
    if (!text.trimmed().isEmpty())
        editor->refreshAutoCalc();
}

QJsonObject sessionLayoutEntry(const QString& name,
                               const QPair<int, int>& viewportAnchor,
                               int scrollValue,
                               const QJsonObject& editor,
                               bool includeEditor)
{
    QJsonObject entry;
    entry.insert(QStringLiteral("name"), name);
    entry.insert(QStringLiteral("file"), SessionStore::sessionFileName(SessionKey::name(name)));
    if (SessionKey::isPlot(name))
        return entry;
    if (viewportAnchor.first >= 0 || scrollValue >= 0) {
        QJsonObject scroll;
        if (viewportAnchor.first >= 0) {
            scroll.insert(QStringLiteral("block"), viewportAnchor.first);
            scroll.insert(QStringLiteral("offset"), viewportAnchor.second);
        }
        if (scrollValue >= 0)
            scroll.insert(QStringLiteral("value"), scrollValue);
        entry.insert(QStringLiteral("scroll"), scroll);
    }
    if (includeEditor)
        entry.insert(QStringLiteral("editor"), editor);
    return entry;
}

void renderHistoryEntry(HistoryEntry& entry, const Evaluator& evaluator)
{
    QStringList lines;
    lines.append(ResultLineFormatUtils::formattedExpressionLineForDisplay(
        entry.expr(),
        entry.interpretedExpr(),
        &evaluator));
    const QString adjustedExpression = evaluator.interpretedExpressionWithInfinityBounds();
    if (!adjustedExpression.isEmpty()) {
        entry.setAdjustedExpressionLine(ResultLineFormatUtils::formattedExpressionLineForDisplay(
            entry.expr(), adjustedExpression, &evaluator));
    }
    if (!entry.result().isNan()) {
        lines.append(ResultLineFormatUtils::formatResultLinesForDisplay(
            entry.expr(),
            entry.interpretedExpr(),
            entry.result(),
            false,
            true,
            &evaluator));
    }

    entry.setRenderedLines(lines);
}
}

QTranslator* MainWindow::createTranslator(const QString& langCode)
{
    QTranslator* translator = new QTranslator;
    QLocale locale(langCode == "C" ? QLocale().name() : langCode);

    if(!translator->load(locale, QString(":/locale/"))) {
        // There are regional Portuguese translations only for Brazil and Portugal.
        // Unsupported Portuguese variants (e.g. pt_AO) should fall back to pt_PT.
        if (locale.language() == QLocale::Portuguese) {
            const QLocale::Territory territory = locale.territory();
            if (territory != QLocale::Brazil && territory != QLocale::Portugal) {
                if (translator->load(QLocale(QLocale::Portuguese, QLocale::Portugal), QString(":/locale/")))
                    return translator;
            }
        }

        // Strip the country and try to find a generic translation for this language
        locale = QLocale(locale.language());
        if (!translator->load(locale, QString(":/locale/"))) {
            // Handle the case where the translation file cannot be loaded
            // For example, log an error, use a default language, etc.
        }
    }

    return translator;
}

static bool isVisibleKeypadMode(Settings::KeypadMode mode)
{
    return mode == Settings::KeypadModeBasicWide
        || mode == Settings::KeypadModeScientificWide
        || mode == Settings::KeypadModeScientificNarrow
        || mode == Settings::KeypadModeCustom;
}

// Returns whether the startup window can create its hidden native window
// before building the interface, while the font list loads on a worker.
static bool canCreateNativeWindowDuringFontLoading()
{
    // The native menu bar on macOS creates the window early already.
    if (QGuiApplication::platformName() == QLatin1String("cocoa") || isWaylandPlatform())
        return false;
    // The saved geometry can move the window to another screen. With equal
    // scaling on every screen, that move cannot change the window's DPI and
    // make Qt lay out the finished interface again.
    const QList<QScreen*> screens = QGuiApplication::screens();
    for (const QScreen* screen : screens) {
        if (screen->devicePixelRatio() != screens.first()->devicePixelRatio()
            || screen->logicalDotsPerInch() != screens.first()->logicalDotsPerInch()) {
            return false;
        }
    }
    return !screens.isEmpty();
}


QString splitterStyleSheet(const QColor& normal, const QColor& active)
{
    return QStringLiteral(
        "QSplitter::handle { background-color: %1; }"
        "QSplitter::handle:hover, QSplitter::handle:pressed { background-color: %2; }")
        .arg(normal.name(), active.name());
}

QString splitterHandleStyleSheet(const QColor& normal, const QColor& active)
{
    return QStringLiteral(
        "QSplitterHandle { background-color: %1; }"
        "QSplitterHandle:hover, QSplitterHandle:pressed { background-color: %2; }")
        .arg(normal.name(), active.name());
}

void applyWindowThemeBackground(QWidget* window, const ThemeSurfaceColors& surface)
{
    StartupDiagnostics::AppearanceScope timing("Apply window background", window);
    StartupDiagnostics::setAppearancePalette(window, paletteForThemeSurface(window->palette(), surface));
    window->setAutoFillBackground(true);
    window->setAttribute(Qt::WA_StyledBackground, true);
    // The palette fills the window. A window stylesheet would route every
    // descendant through the stylesheet style for polish, metrics and paint.
    setStyleSheetIfChanged(window, QString());
}

QString oklchThemeReportPath()
{
    return QDir(QDir::tempPath()).absoluteFilePath(
        QStringLiteral("speedcrunch-oklch-theme-report.html"));
}

// Theme application can run multiple times while startup restores widgets, but
// later user theme changes still need a fresh diagnostics report. Keying by the
// generated colors suppresses duplicate writes without turning the report into a
// process-wide one-shot.
QString oklchThemeReportKey(const GeneratedThemeSurfaces& surfaces)
{
    QStringList colors;
    colors.reserve(surfaces.backgrounds.size() + surfaces.foregrounds.size() + 2);
    colors.append(surfaces.base.name(QColor::HexArgb));
    colors.append(QString::number(static_cast<int>(surfaces.polarity)));
    for (const QColor& color : surfaces.backgrounds)
        colors.append(color.name(QColor::HexArgb));
    for (const QColor& color : surfaces.foregrounds)
        colors.append(color.name(QColor::HexArgb));
    return colors.join(QLatin1Char('|'));
}

QString& lastOklchThemeReportKey()
{
    static QString key;
    return key;
}

QString debugColorName(const QColor& color)
{
    return color.isValid()
        ? color.name(QColor::HexRgb).toUpper()
        : QStringLiteral("(invalid)");
}

QString paletteColorName(const QWidget* widget, QPalette::ColorRole role)
{
    return widget ? debugColorName(widget->palette().color(role)) : QStringLiteral("(missing)");
}

QString grabbedCenterColorName(QWidget* widget)
{
    if (widget == nullptr || widget->size().isEmpty() || !widget->isVisible())
        return QStringLiteral("(unavailable)");

    const QPixmap pixmap = widget->grab();
    const QImage image = pixmap.toImage();
    if (image.isNull() || image.width() <= 0 || image.height() <= 0)
        return QStringLiteral("(unavailable)");

    return debugColorName(image.pixelColor(image.width() / 2, image.height() / 2));
}

QString htmlTableCell(const QString& value)
{
    return QStringLiteral("<td><code>%1</code></td>").arg(value.toHtmlEscaped());
}

void appendDiagnosticRow(QTextStream& out,
                         const QString& widget,
                         const QString& expected,
                         const QString& palette,
                         const QString& viewportPalette,
                         const QString& grab,
                         const QString& styleSheet)
{
    out << "<tr><th scope=\"row\">" << widget.toHtmlEscaped() << "</th>"
        << htmlTableCell(expected)
        << htmlTableCell(palette)
        << htmlTableCell(viewportPalette)
        << htmlTableCell(grab)
        << htmlTableCell(styleSheet)
        << "</tr>\n";
}

QString shortStyleSheet(const QWidget* widget)
{
    if (widget == nullptr)
        return QStringLiteral("(missing)");

    QString styleSheet = widget->styleSheet().simplified();
    constexpr int kMaximumStyleSheetLength = 120;
    if (styleSheet.size() > kMaximumStyleSheetLength)
        styleSheet = styleSheet.left(kMaximumStyleSheetLength) + QStringLiteral("...");
    return styleSheet.isEmpty() ? QStringLiteral("(empty)") : styleSheet;
}

static void typeTextThroughEditorInputRules(QWidget* editor, const QString& text)
{
    if (!editor || text.isEmpty())
        return;

    const auto keyForChar = [](QChar ch) -> int {
        switch (ch.unicode()) {
        case MathDsl::DotSep.unicode(): return Qt::Key_Period;
        case MathDsl::CommaSep.unicode(): return Qt::Key_Comma;
        case MathDsl::AddOp.unicode(): return Qt::Key_Plus;
        case MathDsl::SubOpAl1.unicode(): return Qt::Key_Minus;
        case MathDsl::DivOp.unicode(): return Qt::Key_Slash;
        case MathDsl::MulOpAl1.unicode(): return Qt::Key_Asterisk;
        case MathDsl::PowOp.unicode(): return Qt::Key_AsciiCircum;
        case MathDsl::GroupStart.unicode(): return Qt::Key_ParenLeft;
        case MathDsl::GroupEnd.unicode(): return Qt::Key_ParenRight;
        case MathDsl::PercentOp.unicode(): return Qt::Key_Percent;
        case MathDsl::FactorOp.unicode(): return Qt::Key_Exclam;
        default: break;
        }
        if (ch.isDigit())
            return Qt::Key_0 + (ch.unicode() - MathDsl::Dig0.unicode());
        return Qt::Key_unknown;
    };

    for (const QChar ch : text) {
        const int key = keyForChar(ch);
        QKeyEvent keyEvent(QEvent::KeyPress, key, Qt::NoModifier, QString(ch));
        QApplication::sendEvent(editor, &keyEvent);
    }
}

namespace {

QPointer<MainWindow>& primaryMainWindow()
{
    static QPointer<MainWindow> window;
    return window;
}

// closeEvent() removes a window from allMainWindows(). So every other window
// in the list is still open.
bool otherMainWindowIsOpen(const MainWindow* window)
{
    for (const QPointer<MainWindow>& other : allMainWindows()) {
        if (other != nullptr && other != window)
            return true;
    }
    return false;
}

QHash<QString, QPointer<MainWindow>>& windowIds()
{
    static QHash<QString, QPointer<MainWindow>> ids;
    return ids;
}

bool& appShutdownInProgress()
{
    static bool shuttingDown = false;
    return shuttingDown;
}

bool applicationShutdownInProgress()
{
    // MainWindow close events can be triggered by more than one shutdown path:
    // the primary window, QApplication::quit(), and the single-instance startup
    // handshake in main.cpp. Keep this helper in sync with main.cpp's dynamic
    // property so child windows can tell a real app shutdown from an ordinary
    // child-window close.
    return appShutdownInProgress()
        || (qApp && qApp->property("speedcrunchShutdownInProgress").toBool());
}


QString normalizedDisplaySelectionForEvaluation(QString selected)
{
    selected.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));

    const QStringList rawLines = selected.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QStringList candidateLines;
    candidateLines.reserve(rawLines.size());
    for (const QString& rawLine : rawLines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty())
            continue;
        if (line.startsWith(QLatin1String("=")))
            continue;
        candidateLines.append(line);
    }

    if (!candidateLines.isEmpty())
        return candidateLines.join(QLatin1Char(' '));

    for (const QString& rawLine : rawLines) {
        QString line = rawLine.trimmed();
        if (line.startsWith(QLatin1String("=")))
            line = line.mid(1).trimmed();
        if (!line.isEmpty())
            return line;
    }

    return selected.trimmed();
}

} // namespace

MainWindow* MainWindowRegistry::activeMainWindowForMenuAction(MainWindow* fallback)
{
    const auto windowForWidget = [](QWidget* widget) -> MainWindow* {
        if (widget == nullptr)
            return nullptr;
        if (auto* window = qobject_cast<MainWindow*>(widget->window()))
            return window;
        // The Settings dialog acts for the window whose settings it shows.
        if (auto* settings = qobject_cast<SettingsDialog*>(widget->window()))
            return qobject_cast<MainWindow*>(settings->target());
        // Floating docks are windows too, but retain their MainWindow parent.
        for (QWidget* ancestor = widget; ancestor != nullptr; ancestor = ancestor->parentWidget()) {
            if (auto* dock = qobject_cast<QDockWidget*>(ancestor)) {
                for (QWidget* owner = dock->parentWidget(); owner != nullptr; owner = owner->parentWidget()) {
                    if (auto* window = qobject_cast<MainWindow*>(owner))
                        return window;
                }
            }
        }
        return nullptr;
    };
    MainWindow* targetWindow = windowForWidget(QApplication::activeWindow());
    if (targetWindow == nullptr)
        targetWindow = windowForWidget(QApplication::focusWidget());
    if (targetWindow == nullptr)
        targetWindow = windowForWidget(windowFocus().lastFocusInActiveWindow);
    return targetWindow != nullptr ? targetWindow : fallback;
}


void MainWindow::queueNewTabFromMenu()
{
    // On macOS the native menu bar can dispatch a menu action owned by a
    // window that is no longer frontmost. The target has to come from the
    // current Qt active window first, not from this QAction's owner.
    MainWindow* targetWindow = qobject_cast<MainWindow*>(QApplication::activeWindow());
    if (targetWindow == nullptr) {
        if (QWidget* focusWidget = QApplication::focusWidget())
            targetWindow = qobject_cast<MainWindow*>(focusWidget->window());
    }
    // Focus bookkeeping can lag behind title-bar activation. These fallbacks
    // keep keyboard/menu activation working while avoiding stale global
    // editor state until every foreground-window source has been tried.
    if (targetWindow == nullptr) {
        if (QWidget* focusWidget = windowFocus().lastFocusInActiveWindow)
            targetWindow = qobject_cast<MainWindow*>(focusWidget->window());
    }
    if (targetWindow == nullptr) {
        if (QWidget* focusWidget = windowFocus().pendingActivationFocus)
            targetWindow = qobject_cast<MainWindow*>(focusWidget->window());
    }
    if (targetWindow == nullptr) {
        if (Editor* activeEditor = windowFocus().pendingActivationEditor)
            targetWindow = qobject_cast<MainWindow*>(activeEditor->window());
    }
    if (targetWindow == nullptr) {
        if (Editor* activeEditor = windowFocus().activeEditor)
            targetWindow = qobject_cast<MainWindow*>(activeEditor->window());
    }
    if (targetWindow == nullptr) {
        if (ResultDisplay* activeDisplay = windowFocus().activeDisplay)
            targetWindow = qobject_cast<MainWindow*>(activeDisplay->window());
    }
    if (targetWindow == nullptr)
        targetWindow = this;

    QPointer<MainWindow> guardedWindow(targetWindow);
    QTimer::singleShot(0, targetWindow, [guardedWindow]() {
        if (guardedWindow != nullptr)
            guardedWindow->showNewSessionDialog();
    });
}


void MainWindow::createUi()
{
    m_controls->createActions();
    m_controls->createActionGroups();
    createActionShortcuts();
    createMenus();
    createFixedWidgets();
    createFixedConnections();

    setWindowTitle("SpeedCrunch");
    setWindowIcon(QPixmap(":/speedcrunch.png"));

    m_workspace->copyWidget = m_workspace->activeEditor;
    syncEditMenuActionState();
    syncSessionMenuActionState();
}

namespace {
void applySystemColorMode(Settings::SystemColorMode mode)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    Qt::ColorScheme scheme = Qt::ColorScheme::Unknown;
    if (mode == Settings::SystemColorModeLight)
        scheme = Qt::ColorScheme::Light;
    else if (mode == Settings::SystemColorModeDark)
        scheme = Qt::ColorScheme::Dark;
    // Unknown removes the override, even when the effective colors are unchanged.
    QGuiApplication::styleHints()->setColorScheme(scheme);
#else
    Q_UNUSED(mode);
#endif
}

// Qt sets each title bar's dark mode attribute when the color mode changes,
// but Windows 10 keeps the old colors until the window is activated or
// deactivated. Windows 11, and a change to the Windows theme, repaint the
// title bars themselves. Redraw them in the other activation state and back.
void redrawNativeTitleBars()
{
#ifdef Q_OS_WIN32
    if (QOperatingSystemVersion::current() >= QOperatingSystemVersion::Windows11)
        return;
    const QWidgetList windows = QApplication::topLevelWidgets();
    for (QWidget* window : windows) {
        const Qt::WindowType type = window->windowType();
        if (!window->isVisible() || !window->testAttribute(Qt::WA_WState_Created)
            || window->windowFlags().testFlag(Qt::FramelessWindowHint)
            || (type != Qt::Window && type != Qt::Dialog && type != Qt::Tool)) {
            continue;
        }
        const HWND hwnd = reinterpret_cast<HWND>(window->winId());
        const BOOL active = window->isActiveWindow() ? TRUE : FALSE;
        // This only paints the title bar. It does not change the active window.
        SendMessageW(hwnd, WM_NCACTIVATE, !active, 0);
        SendMessageW(hwnd, WM_NCACTIVATE, active, 0);
    }
#endif
}
}

void MainWindow::setSystemColorMode(QAction* action)
{
    if (action == nullptr)
        return;
    const int mode = action->data().toInt();
    if (mode < Settings::SystemColorModeFollowSystem || mode > Settings::SystemColorModeDark)
        return;
    m_settings->systemColorMode = static_cast<Settings::SystemColorMode>(mode);
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (!window)
            continue;
        for (QAction* choice : window->m_controls->actionGroups.systemColorMode->actions())
            choice->setChecked(choice->data().toInt() == mode);
    }
    applySystemColorMode(m_settings->systemColorMode);
    DockChrome::install();
    MenuStyle::refresh();
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (!window)
            continue;
        // Some platform themes change their control palettes without notifying
        // every window. Refresh after Qt finishes applying the requested mode.
        QTimer::singleShot(0, window, [window]() {
            window->applyThemeSurfacePalette();
            window->updateSplitterStyleSheet();
        });
    }
    // After the queued style and palette updates above.
    QTimer::singleShot(0, qApp, []() { redrawNativeTitleBars(); });
}

void MainWindow::setAppearancePreset(AppearancePreset preset)
{
    // Hybrid keeps the SpeedCrunch theme for the docks and the manual.
    const bool classic = preset != AppearancePreset::Modern;
    const bool systemDocks = preset == AppearancePreset::Classic;
    setMenuAppearance(classic ? m_controls->actions.settingsMenuAppearanceSystem
                              : m_controls->actions.settingsMenuAppearanceSpeedCrunch);
    setDockAppearance(systemDocks ? m_controls->actions.settingsDockAppearanceSystem
                                  : m_controls->actions.settingsDockAppearanceSpeedCrunch);
    setStatusBarAppearance(classic ? m_controls->actions.settingsStatusBarAppearanceSystem
                                   : m_controls->actions.settingsStatusBarAppearanceSpeedCrunch);
    setToolTipAppearance(classic ? m_controls->actions.settingsToolTipAppearanceSystem
                                 : m_controls->actions.settingsToolTipAppearanceSpeedCrunch);
    setManualAppearance(systemDocks ? m_controls->actions.settingsManualAppearanceSystem
                                    : m_controls->actions.settingsManualAppearanceSpeedCrunch);
    setKeypadAppearance(classic ? m_controls->actions.settingsKeypadAppearanceClassic
                                : m_controls->actions.settingsKeypadAppearanceModern);
    setEditorDisplayStyle(classic ? m_controls->actions.settingsEditorDisplayClassic
                                  : m_controls->actions.settingsEditorDisplayModern);
}

void MainWindow::setMenuAppearance(QAction* action)
{
    if (action == nullptr)
        return;
    m_settings->menuAppearance = action->data().toInt() == Settings::MenuAppearanceSpeedCrunch
        ? Settings::MenuAppearanceSpeedCrunch : Settings::MenuAppearanceSystem;
    MenuStyle::refresh();
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (!window)
            continue;
        window->m_controls->actions.settingsMenuAppearanceSystem->setChecked(
            m_settings->menuAppearance == Settings::MenuAppearanceSystem);
        window->m_controls->actions.settingsMenuAppearanceSpeedCrunch->setChecked(
            m_settings->menuAppearance == Settings::MenuAppearanceSpeedCrunch);
        window->updateAppearancePresetActions();
        emit window->menuAppearanceChanged();
    }
}

void MainWindow::setDockAppearance(QAction* action)
{
    if (action == nullptr)
        return;
    m_settings->dockAppearance = action->data().toInt() == Settings::DockAppearanceSystem
        ? Settings::DockAppearanceSystem : Settings::DockAppearanceSpeedCrunch;
    const GeneratedThemeSurfaces surfaces = generatedSurfaceColors(m_settings);
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (!window)
            continue;
        window->m_controls->actions.settingsDockAppearanceSystem->setChecked(
            m_settings->dockAppearance == Settings::DockAppearanceSystem);
        window->m_controls->actions.settingsDockAppearanceSpeedCrunch->setChecked(
            m_settings->dockAppearance == Settings::DockAppearanceSpeedCrunch);
        window->updateAppearancePresetActions();
        for (QDockWidget* dock : window->m_dockLayout->allDocks) {
            DockAppearance::applyDockAppearance(window, dock, surfaces);
        }
        window->m_workspace->refreshPlotAppearance();
        window->applyDockTabBarAppearance();
        window->updateSplitterStyleSheet();
        window->update();
    }
}

void MainWindow::setToolTipAppearance(QAction* action)
{
    if (action == nullptr)
        return;
    m_settings->toolTipAppearance = action->data().toInt() == Settings::ToolTipAppearanceSystem
        ? Settings::ToolTipAppearanceSystem : Settings::ToolTipAppearanceSpeedCrunch;
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (!window)
            continue;
        window->m_controls->actions.settingsToolTipAppearanceSystem->setChecked(
            m_settings->toolTipAppearance == Settings::ToolTipAppearanceSystem);
        window->m_controls->actions.settingsToolTipAppearanceSpeedCrunch->setChecked(
            m_settings->toolTipAppearance == Settings::ToolTipAppearanceSpeedCrunch);
        window->updateAppearancePresetActions();
        window->applyToolTipAppearance();
    }
}

void MainWindow::setManualAppearance(QAction* action)
{
    if (action == nullptr)
        return;
    m_settings->manualAppearance = action->data().toInt() == Settings::ManualAppearanceSystem
        ? Settings::ManualAppearanceSystem : Settings::ManualAppearanceSpeedCrunch;
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (!window)
            continue;
        window->m_controls->actions.settingsManualAppearanceSystem->setChecked(
            m_settings->manualAppearance == Settings::ManualAppearanceSystem);
        window->m_controls->actions.settingsManualAppearanceSpeedCrunch->setChecked(
            m_settings->manualAppearance == Settings::ManualAppearanceSpeedCrunch);
        window->updateAppearancePresetActions();
        window->applyManualWindowAppearance();
    }
}

void MainWindow::applyToolTipAppearance()
{
    m_workspace->refreshPlotAppearance();
    const GeneratedThemeSurfaces surfaces = generatedSurfaceColors(m_settings);
    const ToolTipStyleUtils::PopupTheme resultToolTip = resultToolTipTheme(surfaces);
    for (ResultDisplay* display : m_workspace->splitPaneDisplays())
        display->setThemeToolTipColors(resultToolTip.background, resultToolTip.foreground,
                                       resultToolTip.outline, resultToolTip.cornerRadius);
    for (Editor* editor : m_workspace->splitPaneEditors())
        applyEditorCompletionAppearance(editor, surfaces);
    updatePaneTabBars();
    if (m_widgets.keypad) {
        const ToolTipStyleUtils::PopupTheme keypadToolTip = popupToolTipTheme(surfaces);
        m_widgets.keypad->setToolTipThemeColors(keypadToolTip.background, keypadToolTip.foreground,
                                                keypadToolTip.outline, keypadToolTip.cornerRadius);
    }
    for (QDockWidget* dock : m_dockLayout->allDocks) {
        if (dock != nullptr)
            DockAppearance::applyDockToolTipAppearance(dock, surfaces);
    }
    if (m_widgets.state)
        applyStateLabelTheme();
}

void MainWindow::setKeypadAppearance(QAction* action)
{
    if (action == nullptr)
        return;
    m_settings->keypadAppearance = action->data().toInt() == Settings::KeypadAppearanceClassic
        ? Settings::KeypadAppearanceClassic : Settings::KeypadAppearanceModern;
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (window)
            window->applyKeypadAppearance();
    }
}

void MainWindow::applyKeypadAppearance()
{
    StartupDiagnostics::Scope timing("Apply keypad appearance");
    const bool classic = m_settings->keypadAppearance == Settings::KeypadAppearanceClassic;
    m_controls->actions.settingsKeypadAppearanceClassic->setChecked(classic);
    m_controls->actions.settingsKeypadAppearanceModern->setChecked(!classic);
    updateAppearancePresetActions();
    if (m_widgets.keypad)
        m_widgets.keypad->setAppearance(classic ? Keypad::Classic : Keypad::Modern);
}

void MainWindow::setEditorDisplayStyle(QAction* action)
{
    if (action == nullptr)
        return;
    m_settings->editorDisplayStyle = action->data().toInt() == Settings::EditorDisplayClassic
        ? Settings::EditorDisplayClassic : Settings::EditorDisplayModern;
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (window)
            window->applyEditorDisplayStyle();
    }
    updatePaneEditorCursorVisibility();
}

void MainWindow::setAlignResultsToBottomEnabled(bool enabled)
{
    m_settings->alignResultsToBottom = enabled;
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (window)
            window->applyResultAlignment();
    }
}

void MainWindow::applyResultAlignment()
{
    const bool enabled = m_settings->alignResultsToBottom;
    {
        const QSignalBlocker blocker(m_controls->actions.settingsDisplayAlignResultsToBottom);
        m_controls->actions.settingsDisplayAlignResultsToBottom->setChecked(enabled);
    }
    for (ResultDisplay* display : m_workspace->splitPaneDisplays())
        display->setBottomAligned(enabled);
}

void MainWindow::setInlineResultsEnabled(bool enabled)
{
    m_settings->inlineResults = enabled;
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (window)
            window->applyInlineResults();
    }
}

void MainWindow::applyInlineResults()
{
    const bool enabled = m_settings->inlineResults;
    {
        const QSignalBlocker blocker(m_controls->actions.settingsDisplayInlineResults);
        m_controls->actions.settingsDisplayInlineResults->setChecked(enabled);
    }
    for (ResultDisplay* display : m_workspace->splitPaneDisplays())
        display->setInlineResults(enabled);
    refreshStateResult();
}

void MainWindow::setCommentsAboveEnabled(bool enabled)
{
    m_settings->commentsAbove = enabled;
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (window)
            window->applyCommentsAbove();
    }
}

void MainWindow::applyCommentsAbove()
{
    const bool enabled = m_settings->commentsAbove;
    {
        const QSignalBlocker blocker(m_controls->actions.settingsDisplayCommentsAbove);
        m_controls->actions.settingsDisplayCommentsAbove->setChecked(enabled);
    }
    for (ResultDisplay* display : m_workspace->splitPaneDisplays())
        display->setCommentsAbove(enabled);
}

void MainWindow::applyEditorDisplayStyle()
{
    StartupDiagnostics::Scope timing("Apply editor and display appearance");
    m_controls->actions.settingsEditorDisplayClassic->setChecked(
        m_settings->editorDisplayStyle == Settings::EditorDisplayClassic);
    m_controls->actions.settingsEditorDisplayModern->setChecked(
        m_settings->editorDisplayStyle == Settings::EditorDisplayModern);
    updateAppearancePresetActions();
    for (ResultDisplay* display : m_workspace->splitPaneDisplays())
        display->applyEditorDisplayStyle();
    for (Editor* editor : m_workspace->splitPaneEditors())
        editor->rehighlight();
    updateSplitterStyleSheet();
    if (m_widgets.state != nullptr && m_widgets.state->isVisible()) {
        // The new editor height takes effect when Qt lays out the pane.
        QTimer::singleShot(0, this, [this]() {
            if (m_widgets.state->isVisible())
                layoutStateLabel();
        });
    }
}

void MainWindow::createFixedWidgets()
{
    StartupDiagnostics::Scope timing("Create editor and result display");
    m_widgets.root = new QWidget(this);
    // Install parent backgrounds before controls inherit their styles.
    applyThemeBackgroundRoleToWidget(m_widgets.root,
                                     generatedSurfaceColors(m_settings).window.background);
    setCentralWidget(m_widgets.root);

    m_layouts.root = new QVBoxLayout(m_widgets.root);
    m_layouts.root->setSpacing(0);
    m_layouts.root->setContentsMargins(0, 0, 0, 0);

    m_workspace->splitContainer = new QSplitter(Qt::Horizontal, m_widgets.root);
    m_workspace->splitContainer->setObjectName(QStringLiteral("MainSplitContainer"));
    m_workspace->splitContainer->setChildrenCollapsible(false);
    m_workspace->splitContainer->setHandleWidth(UiConfig::SessionPaneSplitterWidth);
    applyThemeBackgroundRoleToWidget(m_workspace->splitContainer,
                                     generatedSurfaceColors(m_settings).window.background);
    updateSplitterStyleSheet();
    m_layouts.root->addWidget(m_workspace->splitContainer, 1);

    {
        StartupDiagnostics::Scope displayTiming("Construct initial result display");
        m_workspace->activeDisplay = new ResultDisplay();
        m_workspace->activeDisplay->setFrameStyle(QFrame::NoFrame);
    }
    {
        StartupDiagnostics::Scope editorTiming("Construct initial expression editor");
        m_workspace->activeEditor = new Editor();
        m_workspace->activeEditor->setFrameStyle(QFrame::NoFrame);
        m_workspace->activeEditor->installEventFilter(this);
        m_workspace->activeEditor->viewport()->installEventFilter(this);
    }
    {
        StartupDiagnostics::Scope paneTiming("Create and bind initial session pane");
        m_workspace->splitContainer->addWidget(m_workspace->createEditorDisplayPane(m_workspace->activeDisplay, m_workspace->activeEditor));
        m_workspace->currentTabs.insert(m_workspace->activeDisplay, m_workspace->activeSession ? m_workspace->activeSession->key() : QString());
        m_workspace->paneTabs.insert(m_workspace->activeDisplay, QStringList(m_workspace->activeSession ? m_workspace->activeSession->key() : QString()));
        m_workspace->activeDisplay->setSession(m_workspace->activeSession);
        m_workspace->activeEditor->setSession(m_workspace->activeSession);
    }

    m_widgets.state = new QFrame(this);
    m_widgets.state->setObjectName(QStringLiteral("EditorStatePopup"));
    m_widgets.state->setPalette(QToolTip::palette());
    m_widgets.state->setAutoFillBackground(true);
    m_widgets.state->setFrameShape(QFrame::NoFrame);
    m_widgets.state->installEventFilter(this);
    m_widgets.stateText = new QTextEdit(m_widgets.state);
    m_widgets.stateText->setObjectName(QStringLiteral("EditorStateText"));
    m_widgets.stateText->setFrameShape(QFrame::NoFrame);
    m_widgets.stateText->setReadOnly(true);
    m_widgets.stateText->setFocusPolicy(Qt::NoFocus);
    m_widgets.stateText->setTextInteractionFlags(Qt::NoTextInteraction);
    m_widgets.stateText->setContextMenuPolicy(Qt::NoContextMenu);
    m_widgets.stateText->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_widgets.stateText->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    m_widgets.stateText->document()->setDocumentMargin(0);
    m_widgets.stateText->viewport()->setAutoFillBackground(false);
    m_widgets.stateText->viewport()->installEventFilter(this);
    m_widgets.stateCloseButton = new QPushButton(QStringLiteral("×"), m_widgets.state);
    m_widgets.stateCloseButton->setFocusPolicy(Qt::NoFocus);
    m_widgets.stateCloseButton->setFlat(true);
    m_widgets.stateCloseButton->setToolTip(tr("Close preview"));
    m_widgets.stateCloseButton->setStyleSheet(QStringLiteral(R"(
        QPushButton {
            border: none;
            background: transparent;
            padding: 0;
            margin: 0;
            outline: none;
        }

        QPushButton:hover {
            background: transparent;
        }

        QPushButton:pressed {
            background: transparent;
        }
    )"));
    connect(m_widgets.stateCloseButton, &QPushButton::clicked, this, &MainWindow::hideStateLabel);
    m_widgets.state->hide();
}

QHash<QString, Session*> MainWindow::sessionsAcrossWindows(const MainWindow* ignoredWindow)
{
    QHash<QString, Session*> sessions;
    for (const QPointer<MainWindow>& ptr : allMainWindows()) {
        MainWindow* window = ptr.data();
        if (window == nullptr || window == ignoredWindow)
            continue;
        for (auto it = window->m_workspace->loadedSessions.constBegin(); it != window->m_workspace->loadedSessions.constEnd(); ++it)
            sessions.insert(it.key(), it.value());
    }
    return sessions;
}

QString MainWindow::firstAvailableUntitledSessionNameAcrossWindows(const MainWindow* ignoredWindow) const
{
    return SessionStore::firstAvailableUntitledSessionName(sessionsAcrossWindows(ignoredWindow));
}

void MainWindow::copyWindowLayoutFrom(const MainWindow* source)
{
    if (source == nullptr)
        return;

    m_dockLayout->restoreDockColumnOrders(source->m_dockLayout->dockColumnOrders());
    m_dockLayout->restoreDockLayout(source->saveState(MainWindowDockLayout::StateVersion), source->m_dockLayout->openDockNames());

    const auto dockIsVisible = [](QDockWidget* dock) {
        return dock != nullptr && !dock->isHidden();
    };
    const auto statusBarIsVisible = [](const MainWindow* window) {
        const QStatusBar* statusBar = window != nullptr
            ? window->findChild<QStatusBar*>(QString(), Qt::FindDirectChildrenOnly)
            : nullptr;
        return statusBar != nullptr && statusBar->isVisible();
    };

    const bool statusBarVisible = statusBarIsVisible(source);
    if (statusBarIsVisible(this) != statusBarVisible)
        setStatusBarVisible(statusBarVisible);
    m_controls->actions.viewStatusBar->setChecked(statusBarVisible);
    m_controls->status.selectedAngleUnit = source->m_controls->status.selectedAngleUnit;
    m_controls->status.selectedResultFormat = source->m_controls->status.selectedResultFormat;
    m_controls->status.selectedResultPrecision = source->m_controls->status.selectedResultPrecision;
    setStatusBarText();

    const bool formulaBookVisible = dockIsVisible(source->m_dockLayout->docks.book);
    if (dockIsVisible(m_dockLayout->docks.book) != formulaBookVisible)
        setFormulaBookDockVisible(formulaBookVisible, false);
    m_controls->actions.viewFormulaBook->setChecked(formulaBookVisible);

    const bool expressionPreviewVisible = dockIsVisible(source->m_dockLayout->docks.expressionPreview);
    if (dockIsVisible(m_dockLayout->docks.expressionPreview) != expressionPreviewVisible)
        setExpressionPreviewDockVisible(expressionPreviewVisible);
    m_controls->actions.viewExpressionPreview->setChecked(expressionPreviewVisible);


    const bool constantsVisible = dockIsVisible(source->m_dockLayout->docks.constants);
    if (dockIsVisible(m_dockLayout->docks.constants) != constantsVisible)
        setConstantsDockVisible(constantsVisible, false);
    m_controls->actions.viewConstants->setChecked(constantsVisible);

    const bool functionsVisible = dockIsVisible(source->m_dockLayout->docks.functions);
    if (dockIsVisible(m_dockLayout->docks.functions) != functionsVisible)
        setFunctionsDockVisible(functionsVisible, false);
    m_controls->actions.viewFunctions->setChecked(functionsVisible);

    const bool unitsVisible = dockIsVisible(source->m_dockLayout->docks.units);
    if (dockIsVisible(m_dockLayout->docks.units) != unitsVisible)
        setUnitsDockVisible(unitsVisible, false);
    m_controls->actions.viewUnits->setChecked(unitsVisible);

    const bool historyVisible = dockIsVisible(source->m_dockLayout->docks.history);
    if (dockIsVisible(m_dockLayout->docks.history) != historyVisible)
        setHistoryDockVisible(historyVisible, false);
    m_controls->actions.viewHistory->setChecked(historyVisible);

    const bool variablesVisible = dockIsVisible(source->m_dockLayout->docks.variables);
    if (dockIsVisible(m_dockLayout->docks.variables) != variablesVisible)
        setVariablesDockVisible(variablesVisible, false);
    m_controls->actions.viewVariables->setChecked(variablesVisible);

    const bool userFunctionsVisible = dockIsVisible(source->m_dockLayout->docks.userFunctions);
    if (dockIsVisible(m_dockLayout->docks.userFunctions) != userFunctionsVisible)
        setUserFunctionsDockVisible(userFunctionsVisible, false);
    m_controls->actions.viewUserFunctions->setChecked(userFunctionsVisible);

    const bool userUnitsVisible = dockIsVisible(source->m_dockLayout->docks.userUnits);
    if (dockIsVisible(m_dockLayout->docks.userUnits) != userUnitsVisible)
        setUserUnitsDockVisible(userUnitsVisible, false);
    m_controls->actions.viewUserUnits->setChecked(userUnitsVisible);

    const bool bitfieldVisible = dockIsVisible(source->m_dockLayout->docks.bitField);
    if (dockIsVisible(m_dockLayout->docks.bitField) != bitfieldVisible)
        setBitfieldVisible(bitfieldVisible);
    m_controls->actions.viewBitfield->setChecked(bitfieldVisible);

    const bool keypadVisible = source->m_widgets.keypad != nullptr;
    restoreWindowKeypadLayout(keypadVisible, static_cast<int>(source->m_keypadMode));
    restoreWindowKeypadZoom(source->m_keypadZoomPercent);

    applyThemeSurfacePalette();
    refreshPaneThemes();
}

Session* MainWindow::createUntitledSession(bool activateCreatedSession)
{
    Session* recycledSession = nullptr;
    int recycledNumber = (std::numeric_limits<int>::max)();
    for (auto it = m_workspace->loadedSessions.constBegin(); it != m_workspace->loadedSessions.constEnd(); ++it) {
        const QString name = it.key();
        const int number = SessionStore::untitledSessionNumber(name);
        if (number <= 0 || number >= recycledNumber)
            continue;
        // Unread sessions belong to tabs, which are skipped below, so don't
        // read their files to check them.
        if (it.value()->hasDeferredFile() || !it.value()->editorText().isEmpty()
            || !isReusableUntitledSession(it.value())) {
            continue;
        }

        bool alreadyAttachedToPane = false;
        for (auto paneIt = m_workspace->paneTabs.constBegin(); paneIt != m_workspace->paneTabs.constEnd(); ++paneIt) {
            if (paneIt.value().contains(name, Qt::CaseInsensitive)) {
                alreadyAttachedToPane = true;
                break;
            }
        }
        if (alreadyAttachedToPane)
            continue;

        recycledSession = it.value();
        recycledNumber = number;
    }

    if (recycledSession != nullptr) {
        applyUserDefinitions();
        if (activateCreatedSession)
            activateSession(recycledSession);
        return recycledSession;
    }

    const QString name = firstAvailableUntitledSessionNameAcrossWindows();
    Session* session = new Session();
    session->setName(name);
    m_workspace->loadedSessions.insert(name, session);
    updatePaneLoadedSessionCounts();

    applyUserDefinitions();
    if (activateCreatedSession)
        activateSession(session);
    return session;
}

void MainWindow::updateSplitterStyleSheet()
{
    StartupDiagnostics::AppearanceScope timing("Style session splitters", this);
    if (m_workspace->splitContainer == nullptr)
        return;

    const GeneratedThemeSurfaces surfaces = generatedSurfaceColors(m_settings);
    const bool classic = m_settings->editorDisplayStyle == Settings::EditorDisplayClassic;
    const QColor handle = themeSurfaceForShadeIndex(
        surfaces, classic ? UiConfig::ClassicVerticalPaneDividerShade : UiConfig::SplitterShade).background;
    const QColor hoveredHandle = UiConfig::SplitterHoverUsesPrimary
        ? surfaces.primary.background
        : themeSurfaceForShadeIndex(surfaces, UiConfig::SplitterHoverShade).background;
    const bool systemDocks = m_settings->dockAppearance == Settings::DockAppearanceSystem;
    const QPalette systemPalette = MenuStyle::systemPalette(this);
    DockChrome::setSeparatorColors(
        this, systemDocks ? systemPalette.color(QPalette::Mid) : handle,
        systemDocks ? systemPalette.color(QPalette::Highlight) : hoveredHandle,
        systemDocks ? systemPalette.color(QPalette::Window) : QColor(),
        systemDocks ? UiConfig::SystemDockSplitterStrokeWidth : UiConfig::DockSplitterStrokeWidth);

    const QColor classicPaneDivider = themeSurfaceForShadeIndex(
        surfaces, UiConfig::ClassicVerticalPaneDividerShade).background;
    const QString styleSheet = splitterStyleSheet(handle, hoveredHandle);
    const QString classicVerticalStyleSheet = splitterStyleSheet(classicPaneDivider, hoveredHandle);
    const auto applyStyle = [classic, &styleSheet, &classicVerticalStyleSheet](
        QSplitter* splitter, const auto& applyStyleRef) -> void {
        if (splitter == nullptr)
            return;
        setStyleSheetIfChanged(splitter, classic && splitter->orientation() == Qt::Horizontal
            ? classicVerticalStyleSheet : styleSheet);
        for (int i = 0; i < splitter->count(); ++i) {
            if (QSplitter* childSplitter = qobject_cast<QSplitter*>(splitter->widget(i)))
                applyStyleRef(childSplitter, applyStyleRef);
        }
    };
    applyStyle(m_workspace->splitContainer, applyStyle);

    for (QSplitterHandle* splitterHandle : findChildren<QSplitterHandle*>()) {
        splitterHandle->installEventFilter(this);
        const bool classicVerticalDivider = classic
            && splitterHandle->orientation() == Qt::Horizontal
            && m_workspace->splitContainer->isAncestorOf(splitterHandle);
        setStyleSheetIfChanged(splitterHandle, splitterHandleStyleSheet(
            classicVerticalDivider ? classicPaneDivider : handle, hoveredHandle));
        splitterHandle->update();
    }
}

void MainWindow::refreshPaneThemes()
{
    // Settings actions can emit several appearance signals during startup.
    // Apply the final pane theme once settings and session restoration settle.
    if (m_initializingUi)
        return;
    m_workspace->refreshPlotAppearance();
    StartupDiagnostics::AppearanceScope timing("Apply pane themes", this);
    timing.observeInputs("theme", StartupDiagnostics::configuredThemeInputs());
    StartupDiagnostics::observeAppearanceSettings(timing);
    if (StartupDiagnostics::isRecording()) {
        QVariantList panes;
        for (ResultDisplay* display : m_workspace->splitPaneDisplays())
            panes.append(StartupDiagnostics::appearanceObjectId(display));
        for (Editor* editor : m_workspace->splitPaneEditors())
            panes.append(StartupDiagnostics::appearanceObjectId(editor));
        timing.observeInputs("panes", StartupDiagnostics::appearanceInputs(panes));
    }
    const GeneratedThemeSurfaces surfaces = generatedSurfaceColors(m_settings);
    applyThemeBackgroundRoleToWidget(m_workspace->splitContainer, surfaces.window.background);
    const ToolTipStyleUtils::PopupTheme resultToolTip = resultToolTipTheme(surfaces);
    for (ResultDisplay* display : m_workspace->splitPaneDisplays()) {
        QWidget* page = display->parentWidget();
        applyThemeBackgroundRoleToWidget(paneWidgetForDisplay(display),
                                         surfaces.result.background);
        applyThemeBackgroundRoleToWidget(page ? page->parentWidget() : nullptr,
                                         surfaces.result.background);
        applyThemeBackgroundRoleToWidget(page, surfaces.result.background);
        display->setThemeSurfaceColor(surfaces.result.background);
        display->setThemeToolTipColors(resultToolTip.background,
                                       resultToolTip.foreground,
                                       resultToolTip.outline,
                                       resultToolTip.cornerRadius);
        display->setThemeInteractionColors(surfaces.editorAndLists.background,
                                           surfaces.primary.background,
                                           surfaces.headersAndBorders.background,
                                           surfaces.headersAndBorders.foreground,
                                           surfaces.inputs.background,
                                           surfaces.inputs.foreground);
        display->rehighlight();
    }
    for (Editor* editor : m_workspace->splitPaneEditors()) {
        editor->setThemeSurfaceColor(surfaces.editorAndLists.background,
                                     surfaces.result.background);
        applyEditorCompletionAppearance(editor, surfaces);
        editor->rehighlight();
    }
    updatePaneEditorCursorVisibility();
    updatePaneTabBars();
    updateSplitterStyleSheet();
}

void MainWindow::applyDockTabBarAppearance()
{
    StartupDiagnostics::AppearanceScope timing("Apply dock tab bar appearance", this);
    const GeneratedThemeSurfaces tabSurfaces = generatedSurfaceColors(m_settings);
    for (QTabBar* tabBar : findChildren<QTabBar*>()) {
        if (m_workspace->tabBarDisplays.contains(tabBar))
            continue;
        DockAppearance::applyToTabBar(this, tabBar, tabSurfaces,
                                      m_settings->dockAppearance == Settings::DockAppearanceSystem);
    }
}


void MainWindow::applyThemeSurfacePalette()
{
    StartupDiagnostics::AppearanceScope timing("Apply window theme palette", this);
    timing.observeInputs("theme", StartupDiagnostics::configuredThemeInputs());
    StartupDiagnostics::observeAppearanceSettings(timing);
    const GeneratedThemeSurfaces surfaces = generatedSurfaceColors(m_settings);
    if (UiConfig::OklchThemeDebugReportEnabled) {
        const QString reportKey = oklchThemeReportKey(surfaces);
        if (reportKey != lastOklchThemeReportKey()) {
            const QString reportPath = writeOklchGenerationHtmlReport(surfaces.base,
                                                                      1,
                                                                      surfaces.backgrounds.size() - 2,
                                                                      surfaces.polarity,
                                                                      defaultOklchShadeDistanceFactor(),
                                                                      false,
                                                                      surfaces.backgrounds,
                                                                      surfaces.foregrounds,
                                                                      UiConfig::GeneratedTextMinimumContrast);
            if (!reportPath.isEmpty()) {
                lastOklchThemeReportKey() = reportKey;
                QTextStream stream(stderr);
                stream << "OKLCH HTML report: " << reportPath << Qt::endl;
                scheduleThemeRuntimeDiagnosticsReport();
            }
        }
    }
    const ThemeSurfaceColors& surface = surfaces.window;
    applyWindowThemeBackground(this, surface);
    MenuStyle::refresh();

    if (m_widgets.root)
        applyThemeBackgroundRoleToWidget(m_widgets.root, surface.background);
    applyKeypadThemeSurfacePalette();
    MainWindowControls::applyStatusBarAppearance(findChild<QStatusBar*>(QString(), Qt::FindDirectChildrenOnly),
                             surfaces);
    // A shown window restyles every dock, so a theme change reaches them all.
    // Native docks are cheap to style and inherit the themed window palette
    // until they are, so only themed docks wait.
    const bool deferOffScreenDocks = !isVisible() && m_settings->dockAppearance != Settings::DockAppearanceSystem;
    for (QDockWidget* dock : m_dockLayout->allDocks) {
        if (dock == nullptr)
            continue;
        if (deferOffScreenDocks)
            DockAppearance::applyDockAppearanceWhenOnScreen(this, dock, surfaces, true, true);
        else
            DockAppearance::applyDockAppearance(this, dock, surfaces);
    }
    m_workspace->refreshPlotAppearance();
    applyDockTabBarAppearance();
    applyManualWindowAppearance();
    // The direct pass has already polished the controls for the current style.
    m_dockNativePolishPending = false;
    scheduleDockAppearanceRefresh();
}

void MainWindow::restoreWindowThemeBackgrounds()
{
    StartupDiagnostics::AppearanceScope timing("Restore window theme backgrounds", this);
    timing.observeInputs("theme", StartupDiagnostics::configuredThemeInputs());
    StartupDiagnostics::observeAppearanceSettings(timing);
    const GeneratedThemeSurfaces surfaces = generatedSurfaceColors(m_settings);
    // Native polishing can change inherited palettes after the window is shown.
    applyWindowThemeBackground(this, surfaces.window);
    MenuStyle::refresh();
    applyThemeBackgroundRoleToWidget(m_widgets.root, surfaces.window.background);
    // Keep the deferred dock pass after native layout and palette updates settle.
    scheduleDockAppearanceRefresh();
}

void MainWindow::scheduleDockAppearanceRefresh(bool forceNativePolish)
{
    if (m_initializingUi)
        return;
    m_dockNativePolishPending = m_dockNativePolishPending || forceNativePolish;
    if (m_dockAppearanceRefreshPending)
        return;

    m_dockAppearanceRefreshPending = true;
    QTimer::singleShot(0, this, [this]() {
        StartupDiagnostics::AppearanceContext context("Deferred dock refresh");
        StartupDiagnostics::AppearanceScope timing("Refresh deferred dock appearance", this);
        timing.observeInputs("theme", StartupDiagnostics::configuredThemeInputs());
        StartupDiagnostics::observeAppearanceSettings(timing);
        const bool forceNativePolish = m_dockNativePolishPending;
        m_dockNativePolishPending = false;
        const GeneratedThemeSurfaces surfaces = generatedSurfaceColors(m_settings);
        MenuStyle::refresh();
        const QList<QDockWidget*> docks = m_dockLayout->allDocks;
        for (QDockWidget* dock : docks) {
            DockAppearance::applyDockAppearanceWhenOnScreen(this, dock, surfaces, forceNativePolish, false);
        }
        applyDockTabBarAppearance();
        // System colors can change without a theme change.
        applyManualWindowAppearance();
        updateSplitterStyleSheet();
        m_dockAppearanceRefreshPending = false;
        if (m_dockNativePolishPending)
            scheduleDockAppearanceRefresh(true);
    });
}

void MainWindow::applyPendingDockAppearance(QDockWidget* dock)
{
    DockAppearance::applyPending(this, dock, m_settings);
}
void MainWindow::applyManualWindowAppearance()
{
    ManualWindow* manual = m_widgets.manual;
    if (manual == nullptr)
        return;

    // With the SpeedCrunch theme, the manual page uses the formula book's
    // colors. Its examples always use the result display's colors, so they
    // look like calculations in the app.
    const GeneratedThemeSurfaces surfaces = generatedSurfaceColors(m_settings);
    ManualWindow::ThemeColors colors;
    QString scrollBarStyle;
    if (m_settings->manualAppearance == Settings::ManualAppearanceSystem) {
        const QPalette palette = MenuStyle::systemPalette(manual);
        colors.background = palette.color(QPalette::Base);
        colors.foreground = palette.color(QPalette::Text);
        colors.link = palette.color(QPalette::Link);
    } else {
        const ThemeSurfaceColors page =
            themeSurfaceForShadeIndex(surfaces, UiConfig::DockBackgroundShade);
        colors.background = page.background;
        colors.foreground = page.foreground;
        colors.link = surfaces.primary.background;
        scrollBarStyle = scrollBarStyleSheet(
            scrollBarColorsForSurfaceIndex(surfaces, UiConfig::DockBackgroundShade));
    }
    colors.exampleBackground = surfaces.result.background;
    colors.exampleForeground = surfaces.result.foreground;

    const ColorScheme scheme = activeColorScheme(m_settings);
    const QList<QPair<QString, ColorScheme::Role>> syntaxRoles {
        {QStringLiteral("number"), ColorScheme::Number},
        {QStringLiteral("function"), ColorScheme::Function},
        {QStringLiteral("variable"), ColorScheme::Variable},
        {QStringLiteral("operator"), ColorScheme::Operator},
        {QStringLiteral("parens"), ColorScheme::Parens},
        {QStringLiteral("separator"), ColorScheme::Separator},
        {QStringLiteral("unit"), ColorScheme::Unit},
        {QStringLiteral("result"), ColorScheme::Result},
        {QStringLiteral("comment"), ColorScheme::Comment},
    };
    if (scheme.isValid()) {
        for (const auto& role : syntaxRoles) {
            if (scheme.hasColorForRole(role.second))
                colors.syntax.insert(role.first, scheme.colorForRole(role.second));
        }
    }

    QTextBrowser* browser = manual->browser();
    for (QScrollBar* bar : {browser->verticalScrollBar(), browser->horizontalScrollBar()}) {
        if (bar != nullptr)
            setStyleSheetIfChanged(bar, scrollBarStyle);
    }
    manual->setThemeColors(colors);
}

void MainWindow::applyKeypadThemeSurfacePalette()
{
    StartupDiagnostics::AppearanceScope timing("Apply keypad theme palette", m_widgets.keypad);
    if (!m_widgets.keypad)
        return;

    const GeneratedThemeSurfaces surfaces = generatedSurfaceColors(m_settings);
    const ThemeSurfaceColors keypadBackground =
        themeSurfaceForShadeIndex(surfaces, UiConfig::KeypadBackgroundShade);
    const QPalette keypadPalette = paletteForThemeSurface(palette(), keypadBackground);
    const ThemeSurfaceColors keypadButton =
        themeSurfaceForShadeIndex(surfaces, UiConfig::KeypadButtonShade);
    const ThemeSurfaceColors keypadButtonHover =
        themeSurfaceForShadeIndex(surfaces, UiConfig::KeypadButtonHoverShade);
    const ThemeSurfaceColors keypadButtonPressed =
        themeSurfaceForShadeIndex(surfaces, UiConfig::KeypadButtonPressedShade);
    const ToolTipStyleUtils::PopupTheme keypadToolTip = popupToolTipTheme(surfaces);

    applyThemeBackgroundRoleToWidget(m_widgets.keypadContainer, keypadBackground.background);
    // The window theme pass at startup repeats the keypad's own pass. When
    // nothing changed, skip the palette event and the deferred refresh.
    QStringList themeColors;
    for (const QColor& color : {keypadButton.background, keypadButton.foreground,
                                keypadButtonHover.background, keypadButtonHover.foreground,
                                keypadButtonPressed.background, keypadButtonPressed.foreground,
                                surfaces.primary.background, keypadToolTip.background,
                                keypadToolTip.foreground, keypadToolTip.outline}) {
        themeColors.append(color.name(QColor::HexArgb));
    }
    themeColors.append(QString::number(keypadToolTip.cornerRadius));
    const QString themeKey = themeColors.join(QLatin1Char(' '));
    if (m_widgets.keypad->property("speedcrunchKeypadThemeKey").toString() == themeKey
        && m_widgets.keypad->palette() == keypadPalette
        && m_widgets.keypad->palette().resolveMask() == keypadPalette.resolveMask()
        && m_widgets.keypad->autoFillBackground()) {
        StartupDiagnostics::appearanceAssignment(m_widgets.keypad, true, false, true);
        return;
    }
    m_widgets.keypad->setProperty("speedcrunchKeypadThemeKey", themeKey);
    StartupDiagnostics::setAppearancePalette(m_widgets.keypad, keypadPalette);
    m_widgets.keypad->setAutoFillBackground(true);
    const QPointer<Keypad> keypad = m_widgets.keypad;
    QTimer::singleShot(0, this, [keypad, keypadPalette]() {
        if (!keypad)
            return;
        StartupDiagnostics::AppearanceContext context("Deferred keypad refresh");
        StartupDiagnostics::AppearanceScope timing("Refresh deferred keypad palette", keypad);
        StartupDiagnostics::setAppearancePalette(keypad, keypadPalette);
        keypad->setAutoFillBackground(true);
        QEvent paletteChange(QEvent::PaletteChange);
        QApplication::sendEvent(keypad, &paletteChange);
    });
    m_widgets.keypad->setToolTipThemeColors(keypadToolTip.background,
                                            keypadToolTip.foreground,
                                            keypadToolTip.outline,
                                            keypadToolTip.cornerRadius);
    m_widgets.keypad->setThemeButtonColors(keypadButton.background,
                                           keypadButton.foreground,
                                           keypadButtonHover.background,
                                           keypadButtonHover.foreground,
                                           keypadButtonPressed.background,
                                           keypadButtonPressed.foreground,
                                           surfaces.primary.background);
    QEvent paletteChange(QEvent::PaletteChange);
    QApplication::sendEvent(m_widgets.keypad, &paletteChange);
}

void MainWindow::scheduleThemeRuntimeDiagnosticsReport()
{
    writeThemeRuntimeDiagnosticsReport();

    QPointer<MainWindow> guard(this);
    QTimer::singleShot(150, this, [guard]() {
        if (guard)
            guard->writeThemeRuntimeDiagnosticsReport();
    });
}

void MainWindow::writeThemeRuntimeDiagnosticsReport()
{
    const QString path = oklchThemeReportPath();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    QString html = QString::fromUtf8(file.readAll());
    file.close();
    if (html.isEmpty())
        return;

    const GeneratedThemeSurfaces surfaces = generatedSurfaceColors(m_settings);
    QString section;
    QTextStream out(&section);
    out << "\n<!-- speedcrunch-oklch-runtime-start -->\n"
        << "<section class=\"runtime-diagnostics\" "
        << "style=\"margin-top:2rem;padding:1rem;border:1px solid #c6d0c4;"
        << "border-radius:14px;background:#fcfdfb;\">\n"
        << "<h2 style=\"margin:0 0 0.75rem;\">Runtime widget samples</h2>\n"
        << "<p style=\"margin:0 0 1rem;color:#586659;\">Generated after the "
        << "live window has restored its saved layout and the Qt event loop has "
        << "repainted. These values are read from widget palettes, style sheets, "
        << "and widget grabs inside the running application.</p>\n"
        << "<p><strong>Executable:</strong> <code>"
        << QCoreApplication::applicationFilePath().toHtmlEscaped()
        << "</code></p>\n"
        << "<p><strong>Expected shades:</strong> ";
    for (int i = 0; i < surfaces.backgrounds.size(); ++i) {
        if (i > 0)
            out << " ";
        out << "<code>" << i << "=" << debugColorName(surfaces.backgrounds.at(i)) << "</code>";
    }
    out << "</p>\n"
        << "<div style=\"overflow-x:auto;\">"
        << "<table style=\"width:100%;border-collapse:collapse;font-size:0.92rem;\">"
        << "<thead><tr>"
        << "<th style=\"text-align:left;border-bottom:1px solid #c6d0c4;padding:0.4rem;\">Widget</th>"
        << "<th style=\"text-align:left;border-bottom:1px solid #c6d0c4;padding:0.4rem;\">Expected</th>"
        << "<th style=\"text-align:left;border-bottom:1px solid #c6d0c4;padding:0.4rem;\">Palette</th>"
        << "<th style=\"text-align:left;border-bottom:1px solid #c6d0c4;padding:0.4rem;\">Viewport palette</th>"
        << "<th style=\"text-align:left;border-bottom:1px solid #c6d0c4;padding:0.4rem;\">Grab center</th>"
        << "<th style=\"text-align:left;border-bottom:1px solid #c6d0c4;padding:0.4rem;\">Style sheet</th>"
        << "</tr></thead><tbody>\n";

    appendDiagnosticRow(out,
                        QStringLiteral("MainWindow"),
                        debugColorName(surfaces.window.background),
                        paletteColorName(this, QPalette::Window),
                        QStringLiteral("(n/a)"),
                        grabbedCenterColorName(this),
                        shortStyleSheet(this));

    appendDiagnosticRow(out,
                        QStringLiteral("MainSplitContainer"),
                        debugColorName(surfaces.window.background),
                        paletteColorName(m_workspace->splitContainer, QPalette::Window),
                        QStringLiteral("(n/a)"),
                        grabbedCenterColorName(m_workspace->splitContainer),
                        shortStyleSheet(m_workspace->splitContainer));

    int displayIndex = 0;
    for (ResultDisplay* display : m_workspace->splitPaneDisplays()) {
        ++displayIndex;
        QWidget* page = display ? display->parentWidget() : nullptr;
        QWidget* stack = page ? page->parentWidget() : nullptr;
        QWidget* pane = display ? paneWidgetForDisplay(display) : nullptr;
        appendDiagnosticRow(out,
                            QStringLiteral("ResultDisplay %1").arg(displayIndex),
                            debugColorName(surfaces.result.background),
                            paletteColorName(display, QPalette::Base),
                            paletteColorName(display ? display->viewport() : nullptr,
                                             QPalette::Base),
                            grabbedCenterColorName(display ? display->viewport() : nullptr),
                            shortStyleSheet(display));
        appendDiagnosticRow(out,
                            QStringLiteral("ResultDisplay %1 viewport").arg(displayIndex),
                            debugColorName(surfaces.result.background),
                            paletteColorName(display ? display->viewport() : nullptr,
                                             QPalette::Window),
                            QStringLiteral("(n/a)"),
                            grabbedCenterColorName(display ? display->viewport() : nullptr),
                            shortStyleSheet(display ? display->viewport() : nullptr));
        appendDiagnosticRow(out,
                            QStringLiteral("ResultDisplay %1 page").arg(displayIndex),
                            debugColorName(surfaces.result.background),
                            paletteColorName(page, QPalette::Window),
                            QStringLiteral("(n/a)"),
                            grabbedCenterColorName(page),
                            shortStyleSheet(page));
        appendDiagnosticRow(out,
                            QStringLiteral("ResultDisplay %1 stack").arg(displayIndex),
                            debugColorName(surfaces.result.background),
                            paletteColorName(stack, QPalette::Window),
                            QStringLiteral("(n/a)"),
                            grabbedCenterColorName(stack),
                            shortStyleSheet(stack));
        appendDiagnosticRow(out,
                            QStringLiteral("ResultDisplay %1 pane").arg(displayIndex),
                            debugColorName(surfaces.result.background),
                            paletteColorName(pane, QPalette::Window),
                            QStringLiteral("(n/a)"),
                            grabbedCenterColorName(pane),
                            shortStyleSheet(pane));
    }

    int editorIndex = 0;
    for (Editor* editor : m_workspace->splitPaneEditors()) {
        ++editorIndex;
        appendDiagnosticRow(out,
                            QStringLiteral("Editor %1").arg(editorIndex),
                            debugColorName(surfaces.editorAndLists.background),
                            paletteColorName(editor, QPalette::Base),
                            paletteColorName(editor ? editor->viewport() : nullptr,
                                             QPalette::Base),
                            grabbedCenterColorName(editor),
                            shortStyleSheet(editor));
    }

    const ThemeSurfaceColors keypadBackground =
        themeSurfaceForShadeIndex(surfaces, UiConfig::KeypadBackgroundShade);
    appendDiagnosticRow(out,
                        QStringLiteral("Keypad"),
                        debugColorName(keypadBackground.background),
                        paletteColorName(m_widgets.keypad, QPalette::Window),
                        QStringLiteral("(n/a)"),
                        grabbedCenterColorName(m_widgets.keypad),
                        shortStyleSheet(m_widgets.keypad));

    appendDiagnosticRow(out,
                        QStringLiteral("Bitfield"),
                        debugColorName(surfaces.editorAndLists.background),
                        paletteColorName(m_widgets.bitField, QPalette::Window),
                        QStringLiteral("(n/a)"),
                        grabbedCenterColorName(m_widgets.bitField),
                        shortStyleSheet(m_widgets.bitField));

    if (QStatusBar* bar = findChild<QStatusBar*>(QString(), Qt::FindDirectChildrenOnly)) {
        const ThemeSurfaceColors statusBarSurface =
            themeSurfaceForShadeIndex(surfaces, UiConfig::StatusBarBackgroundShade);
        appendDiagnosticRow(out,
                            QStringLiteral("StatusBar"),
                            debugColorName(statusBarSurface.background),
                            paletteColorName(bar, QPalette::Window),
                            QStringLiteral("(n/a)"),
                            grabbedCenterColorName(bar),
                            shortStyleSheet(bar));
    }

    out << "</tbody></table></div>\n"
        << "</section>\n"
        << "<!-- speedcrunch-oklch-runtime-end -->\n";

    const QString startMarker = QStringLiteral("<!-- speedcrunch-oklch-runtime-start -->");
    const QString endMarker = QStringLiteral("<!-- speedcrunch-oklch-runtime-end -->");
    const int start = html.indexOf(startMarker);
    const int end = start >= 0 ? html.indexOf(endMarker, start) : -1;
    if (start >= 0 && end >= 0)
        html.remove(start, end + endMarker.size() - start);

    const int insertAt = html.lastIndexOf(QStringLiteral("</main>"));
    if (insertAt >= 0)
        html.insert(insertAt, section);
    else
        html.append(section);

    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
        return;
    file.write(html.toUtf8());
    file.close();
}

void MainWindow::createBitField() {
    StartupDiagnostics::Scope timing("Create bitfield dock");
    if (m_dockLayout->docks.bitField) {
        m_dockLayout->docks.bitField->show();
        m_dockLayout->docks.bitField->raise();
        m_settings->bitfieldVisible = true;
        return;
    }

    m_dockLayout->docks.bitField = new GenericDock<BitFieldWidget>("MainWindow", QT_TR_NOOP("Bitfield"), this);
    m_dockLayout->docks.bitField->setObjectName("BitfieldDock");
    m_dockLayout->docks.bitField->setMinimumSize(0, 0);
    m_dockLayout->docks.bitField->installEventFilter(this);
    m_dockLayout->docks.bitField->setAllowedAreas(Qt::AllDockWidgetAreas);
    m_widgets.bitField = m_dockLayout->docks.bitField->widget();

    addTabifiedDock(m_dockLayout->docks.bitField, false, Qt::BottomDockWidgetArea);
    m_workspace->activeDisplay->verticalScrollBar()->setValue(m_workspace->activeDisplay->verticalScrollBar()->maximum());
    connect(m_widgets.bitField, SIGNAL(bitsChanged(const QString&)), SLOT(handleBitsChanged(const QString&)));
    connect(m_widgets.bitField, &BitFieldWidget::bitWidthChanged, this, [this](int bitWidth) {
        if (m_settings->bitfieldWidth == bitWidth)
            return;

        m_settings->bitfieldWidth = bitWidth;
        for (const QPointer<MainWindow>& window : allMainWindows()) {
            if (window && window->m_widgets.bitField)
                window->m_widgets.bitField->setBitWidth(bitWidth);
        }
    });
    m_settings->bitfieldVisible = true;
}

void MainWindow::createKeypad()
{
    StartupDiagnostics::Scope timing("Create keypad");
    if (m_widgets.keypad)
        return;

    StartupDiagnostics::Scope step("Construct keypad");
    m_widgets.keypadContainer = new QWidget(m_widgets.root);

    if (m_keypadMode == Settings::KeypadModeCustom) {
        QList<Keypad::CustomButtonDescription> customButtons;
        for (const auto& button : m_settings->customKeypad.buttons) {
            if (button.row < 0 || button.row >= m_settings->customKeypad.rows
                    || button.column < 0 || button.column >= m_settings->customKeypad.columns) {
                continue;
            }
            Keypad::CustomButtonDescription description;
            description.label = button.label;
            description.text = button.text;
            description.action = static_cast<int>(button.action);
            description.row = button.row;
            description.column = button.column;
            customButtons.append(description);
        }
        m_widgets.keypad = new Keypad(customButtons,
                                      m_widgets.keypadContainer,
                                      m_keypadZoomPercent);
        connect(m_widgets.keypad, &Keypad::customButtonPressed,
                this, &MainWindow::handleCustomKeypadButtonPress);
    } else {
        Keypad::LayoutMode layoutMode = Keypad::LayoutModeScientificWide;
        if (m_keypadMode == Settings::KeypadModeBasicWide)
            layoutMode = Keypad::LayoutModeBasicWide;
        else if (m_keypadMode == Settings::KeypadModeScientificNarrow)
            layoutMode = Keypad::LayoutModeScientificNarrow;
        m_widgets.keypad = new Keypad(layoutMode,
                                      m_widgets.keypadContainer,
                                      m_keypadZoomPercent);
        connect(m_widgets.keypad, SIGNAL(buttonPressed(Keypad::Button)), SLOT(handleKeypadButtonPress(Keypad::Button)));
        connect(this, SIGNAL(radixCharacterChanged()), m_widgets.keypad, SLOT(handleRadixCharacterChange()));
    }
    m_widgets.keypad->setFocusPolicy(Qt::NoFocus);
    step.next("Apply initial keypad appearance");
    applyKeypadAppearance();
    step.next("Add keypad to window layout");
    m_widgets.keypad->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_widgets.keypad, SIGNAL(customContextMenuRequested(const QPoint&)),
            SLOT(showKeypadContextMenu(const QPoint&)));

    m_layouts.keypad = new QHBoxLayout(m_widgets.keypadContainer);
    m_layouts.keypad->setContentsMargins(0, 0, 0, 0);
    m_layouts.keypad->addStretch();
    m_layouts.keypad->addWidget(m_widgets.keypad);
    m_layouts.keypad->addStretch();
    m_widgets.keypad->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_layouts.root->addWidget(m_widgets.keypadContainer, 0);

    // show() polishes the container and every button first. Polish them
    // explicitly so the report separates styling from showing the widgets.
    step.next("Polish keypad buttons");
    m_widgets.keypadContainer->ensurePolished();
    step.next("Show keypad");
    m_widgets.keypadContainer->show();
    m_widgets.keypad->show();
    // The theme palette has its own appearance phase.
    step.finish();
    applyKeypadThemeSurfacePalette();
}

void MainWindow::createFixedConnections()
{
    StartupDiagnostics::Scope timing("Connect UI signals");
    for (auto signal : {&MainWindow::variablesChanged, &MainWindow::functionsChanged, &MainWindow::unitsChanged,
                        &MainWindow::complexNumbersChanged, &MainWindow::radixCharacterChanged,
                        &MainWindow::resultRoundingModeChanged})
        connect(this, signal, this, [this]() { m_workspace->refreshPlots(); });
    ResultDisplay* initialDisplay = m_workspace->activeDisplay;
    Editor* initialEditor = m_workspace->activeEditor;
    connect(initialEditor, &Editor::textChanged, this, [this, initialDisplay, initialEditor]() {
        if (initialEditor == m_workspace->activeEditor
            || initialEditor->hasFocus()
            || initialEditor->viewport()->hasFocus()) {
            m_workspace->setActiveEditorDisplayPane(initialDisplay, initialEditor);
        }
    });
    connect(initialEditor, &Editor::selectionChanged, this, [this, initialDisplay, initialEditor]() {
        m_workspace->setActiveEditorDisplayPane(initialDisplay, initialEditor);
    });
    connect(initialDisplay, &ResultDisplay::clicked, this, [this, initialDisplay, initialEditor]() {
        m_workspace->setActiveEditorDisplayPane(initialDisplay, initialEditor, true);
    });
    connect(initialDisplay, &ResultDisplay::selectionChanged, this, [this, initialDisplay, initialEditor]() {
        m_workspace->setActiveEditorDisplayPane(initialDisplay, initialEditor, true);
    });
    connect(this, &MainWindow::colorSchemeChanged, this, &MainWindow::updateSplitterStyleSheet);
    connect(this, &MainWindow::colorSchemeChanged, this, &MainWindow::applyThemeSurfacePalette);
    connect(this, &MainWindow::colorSchemeChanged, this, &MainWindow::refreshPaneThemes);
    connectMenuActions();

    connect(m_workspace->activeEditor, &Editor::autoCalcDisabled, this, [this]() {
        if (sender() == m_workspace->activeEditor)
            hideStateLabel();
    });
    connect(m_workspace->activeEditor, &Editor::autoCalcMessageAvailable, this, &MainWindow::handleAutoCalcMessageAvailable);
    connect(m_workspace->activeEditor, SIGNAL(autoCalcQuantityAvailable(const Quantity&)), SLOT(handleAutoCalcQuantityAvailable(const Quantity&)));
    connect(m_workspace->activeEditor, SIGNAL(returnPressed()), SLOT(evaluateEditorExpression()));
    connect(m_workspace->activeEditor, SIGNAL(escapePressed()), SLOT(handleEditorEscapePressed()));
    connect(m_workspace->activeEditor, SIGNAL(shiftDownPressed()), SLOT(decreaseDisplayFontPointSize()));
    connect(m_workspace->activeEditor, SIGNAL(shiftUpPressed()), SLOT(increaseDisplayFontPointSize()));
    connect(m_workspace->activeEditor, SIGNAL(controlPageUpPressed()), m_workspace->activeDisplay, SLOT(scrollToTop()));
    connect(m_workspace->activeEditor, SIGNAL(controlPageDownPressed()), m_workspace->activeDisplay, SLOT(scrollToBottom()));
    connect(m_workspace->activeEditor, SIGNAL(shiftPageUpPressed()), m_workspace->activeDisplay, SLOT(scrollLineUp()));
    connect(m_workspace->activeEditor, SIGNAL(shiftPageDownPressed()), m_workspace->activeDisplay, SLOT(scrollLineDown()));
    connect(m_workspace->activeEditor, SIGNAL(pageUpPressed()), m_workspace->activeDisplay, SLOT(scrollPageUp()));
    connect(m_workspace->activeEditor, SIGNAL(pageDownPressed()), m_workspace->activeDisplay, SLOT(scrollPageDown()));
    connect(initialEditor, &Editor::textChanged, this, [this, initialEditor]() {
        if (initialEditor == m_workspace->activeEditor
            || initialEditor->hasFocus()
            || initialEditor->viewport()->hasFocus()) {
            handleEditorTextChange();
        }
    });
    connect(m_workspace->activeEditor, SIGNAL(copyAvailable(bool)), SLOT(handleCopyAvailable(bool)));
    connect(initialEditor, &Editor::undoAvailable, this, &MainWindow::syncEditMenuActionState);
    connect(initialEditor, &Editor::redoAvailable, this, &MainWindow::syncEditMenuActionState);
    connect(m_workspace->activeEditor, SIGNAL(copySequencePressed()), SLOT(copy()));
    connect(m_workspace->activeEditor, SIGNAL(selectionChanged()), SLOT(handleEditorSelectionChange()));
    connect(this, SIGNAL(historyChanged()), m_workspace->activeEditor, SLOT(updateHistory()));

    connect(m_workspace->activeDisplay, SIGNAL(copyAvailable(bool)), SLOT(handleCopyAvailable(bool)));
    connect(m_workspace->activeDisplay, SIGNAL(clicked()), SLOT(hideStateLabel()));
    connect(m_workspace->activeDisplay, SIGNAL(expressionSelected(const QString&)), SLOT(insertHistoryExpressionIntoEditor(const QString&)));
    connect(m_workspace->activeDisplay, SIGNAL(editHistoryEntryRequested(int)), SLOT(startHistoryEntryEdit(int)));
    connect(m_workspace->activeDisplay, SIGNAL(editHistoryEntryContextRequested(int)), SLOT(editHistoryEntryContext(int)));
    connect(m_workspace->activeDisplay, SIGNAL(cancelHistoryEditRequested()), SLOT(cancelHistoryEntryEdit()));
    connect(m_workspace->activeDisplay, SIGNAL(removeHistoryEntryRequested(int)), SLOT(removeHistoryEntryAt(int)));
    connect(m_workspace->activeDisplay, SIGNAL(removeHistoryEntriesAboveRequested(int)), SLOT(removeHistoryEntriesAbove(int)));
    connect(m_workspace->activeDisplay, SIGNAL(removeHistoryEntriesBelowRequested(int)), SLOT(removeHistoryEntriesBelow(int)));
    connect(m_workspace->activeDisplay, SIGNAL(newSessionRequested()), SLOT(showNewSessionDialog()));
    connect(m_workspace->activeDisplay, &ResultDisplay::newPlotRequested, this, &MainWindow::newPlotTab);
    connect(m_workspace->activeDisplay, &ResultDisplay::newPrivateSessionRequested, this, &MainWindow::showNewPrivateSession);
    connect(m_workspace->activeDisplay, &ResultDisplay::convertSessionPrivacyRequested, this, &MainWindow::convertSessionPrivacy);
    connect(m_workspace->activeDisplay, SIGNAL(openSessionRequested()), SLOT(showOpenSessionDialog()));
    connect(m_workspace->activeDisplay, SIGNAL(importSessionRequested()), SLOT(showSessionImportDialog()));
    connect(m_workspace->activeDisplay, SIGNAL(exportSessionJsonRequested()), SLOT(exportJson()));
    connect(m_workspace->activeDisplay, SIGNAL(exportSessionPlainTextRequested()), SLOT(exportPlainText()));
    connect(m_workspace->activeDisplay, SIGNAL(exportSessionHtmlRequested()), SLOT(exportHtml()));
    connect(m_workspace->activeDisplay, &ResultDisplay::exportSessionMathMlRequested, this,
            [this, display = m_workspace->activeDisplay](bool useCurrentTheme) {
        exportMathMl(display, useCurrentTheme);
    });
    connect(m_workspace->activeDisplay, &ResultDisplay::exportSessionLatexRequested, this,
            [this, display = m_workspace->activeDisplay]() {
        exportDocument(display, DocumentExport::Latex);
    });
    connect(m_workspace->activeDisplay, &ResultDisplay::exportSessionPdfRequested, this,
            [this, display = m_workspace->activeDisplay]() {
        exportDocument(display, DocumentExport::Pdf);
    });
    connect(m_workspace->activeDisplay, SIGNAL(duplicateSessionRequested()), SLOT(showDuplicateSessionDialog()));
    connect(m_workspace->activeDisplay, SIGNAL(splitLeftRequested()), SLOT(splitActivePaneLeft()));
    connect(m_workspace->activeDisplay, SIGNAL(splitRightRequested()), SLOT(splitActivePaneRight()));
    connect(m_workspace->activeDisplay, SIGNAL(splitUpRequested()), SLOT(splitActivePaneUp()));
    connect(m_workspace->activeDisplay, SIGNAL(splitDownRequested()), SLOT(splitActivePaneDown()));
    connect(m_workspace->activeDisplay, SIGNAL(renameSessionRequested()), SLOT(showRenameSessionDialog()));
    connect(m_workspace->activeDisplay, SIGNAL(clearSessionRequested()), SLOT(clearHistory()));
    connect(m_workspace->activeDisplay, SIGNAL(closeSessionRequested()), SLOT(closeCurrentSession()));
    connect(m_workspace->activeDisplay, SIGNAL(closePaneRequested()), SLOT(closeCurrentPane()));
    connect(m_workspace->activeDisplay, SIGNAL(deleteSessionRequested()), SLOT(deleteCurrentSession()));
    connect(m_workspace->activeDisplay, SIGNAL(loadedSessionsMenuRequested(const QPoint&)), SLOT(showLoadedSessionsMenu(const QPoint&)));
    connect(m_workspace->activeDisplay, SIGNAL(selectionChanged()), SLOT(handleDisplaySelectionChange()));
    connect(m_workspace->activeDisplay, SIGNAL(shiftWheelUp()), SLOT(increaseDisplayFontPointSize()));
    connect(m_workspace->activeDisplay, SIGNAL(shiftWheelDown()), SLOT(decreaseDisplayFontPointSize()));
    connect(m_workspace->activeDisplay, SIGNAL(controlWheelUp()), SLOT(increaseDisplayFontPointSize()));
    connect(m_workspace->activeDisplay, SIGNAL(controlWheelDown()), SLOT(decreaseDisplayFontPointSize()));
    connect(m_workspace->activeDisplay, SIGNAL(shiftControlWheelDown()), SLOT(decreaseOpacity()));
    connect(m_workspace->activeDisplay, SIGNAL(shiftControlWheelUp()), SLOT(increaseOpacity()));
    connect(this, SIGNAL(historyChanged()), m_workspace->activeDisplay, SLOT(refresh()));

    connect(this, SIGNAL(radixCharacterChanged()), m_workspace->activeDisplay, SLOT(refresh()));
    connect(this, SIGNAL(radixCharacterChanged()), m_workspace->activeEditor, SLOT(refreshAutoCalc()));
    connect(this, SIGNAL(angleUnitChanged()), m_workspace->activeEditor, SLOT(refreshAutoCalc()));
    connect(this, SIGNAL(complexNumbersChanged()), m_workspace->activeDisplay, SLOT(refreshLastHistoryEntry()));
    connect(this, SIGNAL(complexNumbersChanged()), m_workspace->activeEditor, SLOT(refreshAutoCalc()));
    connect(this, SIGNAL(resultFormatChanged()), m_workspace->activeDisplay, SLOT(refreshLastHistoryEntry()));
    connect(this, SIGNAL(resultFormatChanged()), m_workspace->activeEditor, SLOT(refreshAutoCalc()));
    connect(this, SIGNAL(resultPrecisionChanged()), m_workspace->activeDisplay, SLOT(refreshLastHistoryEntry()));
    connect(this, SIGNAL(resultPrecisionChanged()), m_workspace->activeEditor, SLOT(refreshAutoCalc()));
    connect(this, SIGNAL(colorSchemeChanged()), m_workspace->activeDisplay, SLOT(rehighlight()));
    connect(this, SIGNAL(colorSchemeChanged()), m_workspace->activeEditor, SLOT(rehighlight()));
    connect(this, SIGNAL(syntaxHighlightingChanged()), m_workspace->activeDisplay, SLOT(rehighlight()));
    connect(this, SIGNAL(syntaxHighlightingChanged()), m_workspace->activeEditor, SLOT(rehighlight()));

    connect(m_controls->actions.settingsDisplayFont, SIGNAL(triggered()), SLOT(showFontDialog()));
    connect(m_controls->actions.settingsDisplayColorSchemeCustom, SIGNAL(triggered()), SLOT(showCustomThemeDialog()));

    connect(this, SIGNAL(languageChanged()), SLOT(retranslateText()));

    connect(m_controls->actions.navigationNextTab, &QAction::triggered, this, &MainWindow::activateNextChild);
    connect(m_controls->actions.navigationPreviousTab, &QAction::triggered, this, &MainWindow::activatePreviousChild);
    connect(m_controls->actions.navigationNextFocus, &QAction::triggered, this, &MainWindow::cycleFocusForward);
    connect(m_controls->actions.navigationPreviousFocus, &QAction::triggered, this, &MainWindow::cycleFocusBackward);
}

void MainWindow::applySettings(bool initializing)
{
    applyKeyBindings();
    if (m_widgets.bitField)
        m_widgets.bitField->setBitWidth(m_settings->bitfieldWidth);
    StartupDiagnostics::AppearanceContext context("Apply startup settings");
    StartupDiagnostics::Scope timing("Apply appearance and language");
    for (QAction* choice : m_controls->actionGroups.systemColorMode->actions())
        choice->setChecked(choice->data().toInt() == m_settings->systemColorMode);
    applySystemColorMode(m_settings->systemColorMode);
    applyKeypadAppearance();
    m_controls->actions.settingsDockAppearanceSystem->setChecked(
        m_settings->dockAppearance == Settings::DockAppearanceSystem);
    m_controls->actions.settingsDockAppearanceSpeedCrunch->setChecked(
        m_settings->dockAppearance == Settings::DockAppearanceSpeedCrunch);
    m_controls->actions.settingsStatusBarAppearanceSystem->setChecked(
        m_settings->statusBarAppearance == Settings::StatusBarAppearanceSystem);
    m_controls->actions.settingsStatusBarAppearanceSpeedCrunch->setChecked(
        m_settings->statusBarAppearance == Settings::StatusBarAppearanceSpeedCrunch);
    m_controls->actions.settingsToolTipAppearanceSystem->setChecked(
        m_settings->toolTipAppearance == Settings::ToolTipAppearanceSystem);
    m_controls->actions.settingsToolTipAppearanceSpeedCrunch->setChecked(
        m_settings->toolTipAppearance == Settings::ToolTipAppearanceSpeedCrunch);
    m_controls->actions.settingsManualAppearanceSystem->setChecked(
        m_settings->manualAppearance == Settings::ManualAppearanceSystem);
    m_controls->actions.settingsManualAppearanceSpeedCrunch->setChecked(
        m_settings->manualAppearance == Settings::ManualAppearanceSpeedCrunch);
    applyEditorDisplayStyle();
    m_controls->actions.settingsMenuAppearanceSystem->setChecked(
        m_settings->menuAppearance == Settings::MenuAppearanceSystem);
    m_controls->actions.settingsMenuAppearanceSpeedCrunch->setChecked(
        m_settings->menuAppearance == Settings::MenuAppearanceSpeedCrunch);
    emit languageChanged();
    m_controls->status.selectedAngleUnit = m_settings->angleUnit;
    m_controls->status.selectedResultFormat = m_settings->resultFormat;
    m_controls->status.selectedResultPrecision = m_settings->resultPrecision;

    // Qt needs the saved window state before restoring dock sizes, especially
    // while a hidden window is waiting to become maximized.
    m_savedWindowGeometryRestored = false;
    // Do not restore the saved layout if this window gets another one before it
    // is shown. A hidden maximized window can keep a first layout for later, and
    // a second layout deletes the items that the first one still uses.
    const bool restoreSavedLayout = !initializing || m_initialLayout == WindowLayout::RestoreSaved;
    if (restoreSavedLayout)
        restoreWindowGeometry(m_settings->windowGeometry);

    // Saved workspaces choose their own docks before session files are read.
    // Other windows use the configured defaults without constructing closed panels.
    if (!initializing)
        m_dockLayout->applyOpenDocks(m_dockLayout->configuredOpenDockNames());
    else if (!m_restorePreviousSessionOnStartup && restoreSavedLayout)
        restoreWindowLayoutState(m_settings->windowState);
    timing.next("Configure keypad, status bar and menu bar");
    updateKeypadModeActionState();
    switch (m_keypadZoomPercent) {
    case 50:
        m_controls->actions.viewKeypadZoom50->setChecked(true);
        break;
    case 75:
        m_controls->actions.viewKeypadZoom75->setChecked(true);
        break;
    case 150:
        m_controls->actions.viewKeypadZoom150->setChecked(true);
        break;
    case 200:
        m_controls->actions.viewKeypadZoom200->setChecked(true);
        break;
    case 100:
    default:
        m_controls->actions.viewKeypadZoom100->setChecked(true);
        break;
    }
    setKeypadVisible(isVisibleKeypadMode(m_keypadMode));
    m_controls->menus.keypadZoom->setEnabled(isVisibleKeypadMode(m_keypadMode));
    setStatusBarVisible(m_settings->statusBarVisible);
    m_controls->actions.viewStatusBar->setChecked(m_settings->statusBarVisible);
#if !defined(Q_OS_MACOS)
    setMenuBarVisible(m_settings->menuBarVisible);
    m_controls->actions.viewMenuBar->setChecked(m_settings->menuBarVisible);
#endif

    timing.next("Restore window option actions");
    // A saved workspace can replace the fallback geometry while scheduling
    // session I/O, before choosing a default size and position below.

    StartupDiagnostics::Scope optionTiming("Restore fullscreen action state");
    m_controls->actions.viewFullScreenMode->setChecked(m_settings->windowOnfullScreen);
    optionTiming.next("Restore always-on-top action state");
    if (!isWaylandPlatform())
        m_controls->actions.settingsBehaviorAlwaysOnTop->setChecked(m_settings->windowAlwaysOnTop);

    optionTiming.next("Restore angle action state");
    if (m_settings->angleUnit == 'r')
        m_controls->actions.settingsAngleUnitRadian->setChecked(true);
    else if (m_settings->angleUnit == 'd')
        m_controls->actions.settingsAngleUnitDegree->setChecked(true);
    else if (m_settings->angleUnit == 'g')
        m_controls->actions.settingsAngleUnitGradian->setChecked(true);
    else if (m_settings->angleUnit == 't')
        m_controls->actions.settingsAngleUnitTurn->setChecked(true);
    else if (m_settings->angleUnit == 'v')
        m_controls->actions.settingsAngleUnitRevolution->setChecked(true);
    optionTiming.finish();

    timing.next("Load global definitions and schedule session restore");
    if (initializing) {
        UserDefinitions::loadInto(m_settings);
        if (m_restorePreviousSessionOnStartup)
            restoreSession();
        applyUserDefinitions();
    }

    timing.next("Restore fallback window geometry");
    if (restoreSavedLayout && !m_savedWindowGeometryRestored && !restoreGeometry(m_settings->windowGeometry)) {
        int defaultWidth = 640;
        if (m_widgets.keypad)
            defaultWidth = m_widgets.keypad->sizeHint().width();
        resize(defaultWidth, 480);
        if (QScreen* screen = QGuiApplication::primaryScreen())
            move(screen->availableGeometry().center() - rect().center());
    }

    timing.next("Apply calculation, editing and display preferences");
    m_controls->actions.settingsBehaviorLeaveLastExpression->setChecked(m_settings->leaveLastExpression);
    switch (m_settings->upDownArrowBehavior) {
    case Settings::UpDownArrowBehaviorNever:
        m_controls->actions.settingsBehaviorUpDownArrowNever->setChecked(true);
        break;
    case Settings::UpDownArrowBehaviorSingleLineOnly:
        m_controls->actions.settingsBehaviorUpDownArrowSingleLineOnly->setChecked(true);
        break;
    case Settings::UpDownArrowBehaviorAlways:
    default:
        m_controls->actions.settingsBehaviorUpDownArrowAlways->setChecked(true);
        break;
    }
    m_controls->actions.settingsBehaviorSaveWindowPositionOnExit->setChecked(m_settings->windowPositionSave);
    m_controls->actions.settingsOpenPrivateTabOnStartup->setChecked(m_settings->openPrivateTabOnStartup);
    for (QAction* action : m_controls->actionGroups.subsequentLaunch->actions())
        action->setChecked(action->data().toInt() == int(m_settings->subsequentLaunchAction));


    checkInitialResultFormat();
    checkInitialResultPrecision();
    checkInitialComplexFormat();
    checkInitialImaginaryUnit();
    m_controls->actions.settingsRemoveTrailingZeroes->setChecked(m_settings->removeTrailingZeroes);
    m_controls->actions.settingsAutoScaleUnitPrefixes->setChecked(m_settings->autoScaleUnitPrefixes);
    for (QAction* action : m_controls->actionGroups.resultUnits->actions())
        action->setChecked(action->data().toInt() == m_settings->resultUnits);
    setRuntimeResultUnits(m_settings->resultUnits);
    switch (m_settings->resultRoundingMode) {
    case Settings::ResultRoundingHalfEven:
        m_controls->actions.settingsResultRoundingHalfEven->setChecked(true);
        break;
    case Settings::ResultRoundingTowardZero:
        m_controls->actions.settingsResultRoundingTowardZero->setChecked(true);
        break;
    case Settings::ResultRoundingTowardPositiveInfinity:
        m_controls->actions.settingsResultRoundingTowardPositiveInfinity->setChecked(true);
        break;
    case Settings::ResultRoundingTowardNegativeInfinity:
        m_controls->actions.settingsResultRoundingTowardNegativeInfinity->setChecked(true);
        break;
    case Settings::ResultRoundingHalfAwayFromZero:
    default:
        m_controls->actions.settingsResultRoundingHalfAwayFromZero->setChecked(true);
        break;
    }
    setRuntimeResultRoundingMode(m_settings->resultRoundingMode);
    if (m_settings->unitNegativeExponentStyle == Settings::UnitNegativeExponentFraction)
        m_controls->actions.settingsUnitNegativeExponentFraction->setChecked(true);
    else
        m_controls->actions.settingsUnitNegativeExponentSuperscript->setChecked(true);
    setRuntimeUnitNegativeExponentStyle(m_settings->unitNegativeExponentStyle);

    if (m_settings->autoAns)
        m_controls->actions.settingsBehaviorAutoAns->setChecked(true);
    else
        setAutoAnsEnabled(false);

    if (m_settings->autoCalc)
        m_controls->actions.settingsBehaviorPartialResults->setChecked(true);
    else
        setAutoCalcEnabled(false);

    if (m_settings->autoCompletion)
        m_controls->actions.settingsBehaviorAutoCompletion->setChecked(true);
    else
        setAutoCompletionEnabled(false);
    setAutoCompletionAcceptWithEnterEnabled(m_settings->autoCompletionAcceptWithEnter);
    m_controls->actions.settingsBehaviorAutoCompletionBuiltInFunctions->setChecked(
        m_settings->autoCompletionBuiltInFunctions);
    m_controls->actions.settingsBehaviorAutoCompletionBuiltInVariables->setChecked(
        m_settings->autoCompletionBuiltInVariables);
    m_controls->actions.settingsBehaviorAutoCompletionBuiltInUnits->setChecked(
        m_settings->autoCompletionBuiltInUnits);
    m_controls->actions.settingsBehaviorAutoCompletionUserFunctions->setChecked(
        m_settings->autoCompletionUserFunctions);
    m_controls->actions.settingsBehaviorAutoCompletionUserVariables->setChecked(
        m_settings->autoCompletionUserVariables);
    m_controls->actions.settingsBehaviorAutoCompletionUserUnits->setChecked(
        m_settings->autoCompletionUserUnits);

    if (initializing) {
        // The editors already read these preferences during construction.
        // Refresh once after the restored sessions and final palette are ready.
        const QSignalBlocker highlighting(m_controls->actions.settingsBehaviorSyntaxHighlighting);
        const QSignalBlocker grouping(m_controls->actions.settingsEditingInputDigitGrouping);
        const QSignalBlocker adjustments(m_controls->actions.settingsEditingAutomaticInputAdjustments);
        m_controls->actions.settingsBehaviorSyntaxHighlighting->setChecked(m_settings->syntaxHighlighting);
        m_controls->actions.settingsEditingInputDigitGrouping->setChecked(m_settings->inputDigitGrouping);
        m_controls->actions.settingsEditingAutomaticInputAdjustments->setChecked(m_settings->automaticInputAdjustments);
    } else {
        if (m_settings->syntaxHighlighting)
            m_controls->actions.settingsBehaviorSyntaxHighlighting->setChecked(true);
        else
            setSyntaxHighlightingEnabled(false);
        m_controls->actions.settingsEditingInputDigitGrouping->setChecked(m_settings->inputDigitGrouping);
        setAutomaticInputAdjustmentsEnabled(m_settings->automaticInputAdjustments);
    }
    setCursorBlinkingEnabled(m_settings->cursorBlinking);
    setEscapeClearsEditorEnabled(m_settings->escapeClearsEditor);
    setSkipClearSessionConfirmationEnabled(m_settings->skipClearSessionConfirmation);

    if (m_settings->hoverHighlightResults)
        m_controls->actions.settingsBehaviorHoverHighlightResults->setChecked(true);
    else
        setHoverHighlightResultsEnabled(false);
    applyResultAlignment();
    applyInlineResults();
    applyCommentsAbove();

    if (m_settings->autoResultToClipboard)
        m_controls->actions.settingsBehaviorAutoResultToClipboard->setChecked(true);
    else
        setAutoResultToClipboardEnabled(false);

    if (m_settings->simplifyResultExpressions)
        m_controls->actions.settingsBehaviorSimplifyResultExpressions->setChecked(true);
    else
        setSimplifyResultExpressionsEnabled(false);

    QFont font;
    font.fromString(m_settings->displayFont);
#ifdef Q_OS_WIN
    // The saved font names its own antialiasing. Follow the system instead.
    font = FontSmoothing::followingSystem(font);
#endif
    for (ResultDisplay* display : m_workspace->splitPaneDisplays())
        display->setFont(font);
    for (Editor* editor : m_workspace->splitPaneEditors())
        editor->setFont(font);

    if (initializing && m_workspace->activeDisplay != nullptr)
        m_workspace->activeDisplay->verticalScrollBar()->setValue(m_workspace->activeDisplay->verticalScrollBar()->maximum());

    updateColorSchemeActionState();
    updateSplitterStyleSheet();
}

void MainWindow::resetAllSettings()
{
    confirmAndResetAllSettings();
}

bool MainWindow::confirmAndResetAllSettings()
{
    QMessageBox confirmation(dialogParent());
    confirmation.setIcon(QMessageBox::Question);
    confirmation.setWindowTitle(tr("Reset All Settings"));
    confirmation.setText(tr("Reset all settings to their default values?"));
    confirmation.setInformativeText(tr("This includes appearance, editing, result formats, keyboard shortcuts, and window preferences. "
                                       "Your calculations, open sessions, and user definitions will be kept."));
    confirmation.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
    confirmation.setDefaultButton(QMessageBox::No);
    confirmation.setEscapeButton(QMessageBox::No);
    if (confirmation.exec() != QMessageBox::Yes)
        return false;

    saveSessionLayout(false);
    if (!m_settings->resetToDefaults()) {
        QMessageBox::warning(dialogParent(), tr("Reset All Settings"),
                             tr("The settings file could not be written."));
        return false;
    }

    DMath::complexMode = m_settings->complexNumbers;
    CMath::setImaginaryUnitSymbol(m_settings->imaginaryUnit);
    MenuStyle::refresh();
    // Keep QActionGroup's exclusive checks working while suppressing window
    // notifications that would reformat existing calculation history.
    std::vector<std::unique_ptr<QSignalBlocker>> windowBlockers;
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (window)
            windowBlockers.push_back(std::make_unique<QSignalBlocker>(window.data()));
    }
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (!window)
            continue;

        std::vector<std::unique_ptr<QSignalBlocker>> blockers;
        window->m_dockLayout->restoreDockColumnOrders(QJsonObject());
        for (QDockWidget* dock : window->m_dockLayout->allDocks)
            blockers.push_back(std::make_unique<QSignalBlocker>(dock));
        // Restore a complete layout to avoid removing live tab groups on Qt 6.10.
        QMainWindow defaultLayout;
        QDockWidget* previousSideDock = nullptr;
        QDockWidget* previousBottomDock = nullptr;
        for (QDockWidget* source : window->m_dockLayout->allDocks) {
            auto* dock = new QDockWidget(&defaultLayout);
            dock->setObjectName(source->objectName());
            const bool bottom = source == window->m_dockLayout->docks.bitField
                || source == window->m_dockLayout->docks.expressionPreview;
            defaultLayout.addDockWidget(bottom ? Qt::BottomDockWidgetArea : Qt::RightDockWidgetArea, dock);
            QDockWidget*& previousDock = bottom ? previousBottomDock : previousSideDock;
            if (previousDock)
                defaultLayout.tabifyDockWidget(previousDock, dock);
            previousDock = dock;
        }
        window->restoreState(defaultLayout.saveState(MainWindowDockLayout::StateVersion), MainWindowDockLayout::StateVersion);
        window->m_dockLayout->applyDockCornerLayout();

        window->deleteKeypad();
        window->m_dockLayout->hasRestoredLayout = false;
        window->m_keypadMode = m_settings->keypadMode;
        window->m_keypadZoomPercent = m_settings->keypadZoomPercent;
        // A maximized or full screen window keeps its size, so make it a normal
        // window before applying the default size.
        window->setWindowState(window->windowState() & ~(Qt::WindowMaximized | Qt::WindowFullScreen));
        window->applySettings(false);
        window->applyToolTipAppearance();
        if (!isWaylandPlatform())
            window->setAlwaysOnTopEnabled(m_settings->windowAlwaysOnTop);
        window->setFullScreenEnabled(m_settings->windowOnfullScreen);
        window->m_dockLayout->keepWindowSize(MainWindowDockLayout::KeptWindowSize::UndoAnyChange);

        if (window->m_dockLayout->docks.constants) {
            for (QComboBox* combo : window->m_dockLayout->docks.constants->widget()->findChildren<QComboBox*>())
                combo->setCurrentIndex(0);
            window->m_dockLayout->docks.constants->widget()->restoreState(QString(), QString(), QStringLiteral(""));
        }
        if (window->m_dockLayout->docks.functions) {
            for (QComboBox* combo : window->m_dockLayout->docks.functions->widget()->findChildren<QComboBox*>())
                combo->setCurrentIndex(0);
            window->m_dockLayout->docks.functions->widget()->setSearchText(QString());
        }
        if (window->m_dockLayout->docks.units) {
            window->m_dockLayout->docks.units->widget()->setSelectedQuantity(QString());
            window->m_dockLayout->docks.units->widget()->setSearchText(QString());
            window->m_dockLayout->docks.units->widget()->setShowsPrefixedUnits(false);
        }
        if (window->m_dockLayout->docks.variables)
            window->m_dockLayout->docks.variables->widget()->setSearchText(QString());
        if (window->m_dockLayout->docks.userFunctions)
            window->m_dockLayout->docks.userFunctions->widget()->setSearchText(QString());
        if (window->m_dockLayout->docks.userUnits)
            window->m_dockLayout->docks.userUnits->widget()->setSearchText(QString());
        if (window->m_dockLayout->docks.book)
            window->m_dockLayout->docks.book->openPage(QUrl(m_settings->formulaBookActivePage));
        if (window->m_widgets.manual)
            window->m_widgets.manual->resize(window->m_widgets.manual->defaultSize());

        for (ResultDisplay* display : window->m_workspace->splitPaneDisplays())
            display->setHoverHighlightEnabled(m_settings->hoverHighlightResults);
        for (Editor* editor : window->m_workspace->splitPaneEditors()) {
            editor->setAutoCalcEnabled(m_settings->autoCalc);
            editor->setAutoCompletionEnabled(m_settings->autoCompletion);
            editor->refreshAutoCalc();
        }
        window->setStatusBarText();
        window->syncStatusBarSelectionMenuActionState();
    }
    windowBlockers.clear();
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (!window)
            continue;
        emit window->languageChanged();
        emit window->colorSchemeChanged();
        emit window->menuAppearanceChanged();
    }
    saveSessionLayout(false);
    m_settings->save();
    return true;
}

void MainWindow::showManualWindow()
{
    if (m_widgets.manual) {
        if (m_widgets.manual->isMinimized())
            m_widgets.manual->setWindowState(m_widgets.manual->windowState() & ~Qt::WindowMinimized);
        m_widgets.manual->raise();
        m_widgets.manual->activateWindow();
        return;
    }

    m_widgets.manual = new ManualWindow();
    applyManualWindowAppearance();
    if (!m_widgets.manual->restoreGeometry(m_settings->manualWindowGeometry))
        m_widgets.manual->resize(m_widgets.manual->defaultSize());
    else
        m_widgets.manual->fitToTextColumn();
    m_widgets.manual->show();
    connect(m_widgets.manual, SIGNAL(windowClosed()), SLOT(handleManualClosed()));
}

void MainWindow::openManualPage(const QUrl& url)
{
    if (!url.isValid())
        return;
    showManualWindow();
    m_widgets.manual->openPage(url);
}

void MainWindow::showContextHelp()
{
    if (m_workspace->activeEditor->hasFocus())
        openManualPage(ManualServer::instance()->urlForKeyword(m_workspace->activeEditor->getKeyword()));
}

void MainWindow::checkInitialResultFormat()
{
    switch (m_settings->resultFormat) {
        case 'g': m_controls->actions.settingsResultFormatGeneral->setChecked(true); break;
        case 'n': m_controls->actions.settingsResultFormatEngineering->setChecked(true); break;
        case 'e': m_controls->actions.settingsResultFormatScientific->setChecked(true); break;
        case 'r': m_controls->actions.settingsResultFormatRational->setChecked(true); break;
        case 'h': m_controls->actions.settingsResultFormatHexadecimal->setChecked(true); break;
        case 'o': m_controls->actions.settingsResultFormatOctal->setChecked(true); break;
        case 'b': m_controls->actions.settingsResultFormatBinary->setChecked(true); break;
        case 's': m_controls->actions.settingsResultFormatSexagesimal->setChecked(true); break;
        default : m_controls->actions.settingsResultFormatFixed->setChecked(true);
    }
}

void MainWindow::checkInitialComplexFormat()
{
    m_settings->complexNumbers = true;
    m_settings->secondaryComplexNumbers = true;
    m_settings->tertiaryComplexNumbers = true;
    m_settings->quaternaryComplexNumbers = true;
    m_settings->quinaryComplexNumbers = true;
    DMath::complexMode = true;

    if (m_settings->resultComplexForm == ComplexForm::Exponential)
        m_controls->actions.settingsResultFormatPolar->setChecked(true);
    else if (m_settings->resultComplexForm == ComplexForm::Trigonometric)
        m_controls->actions.settingsResultFormatTrigonometric->setChecked(true);
    else if (m_settings->resultComplexForm == ComplexForm::Cis)
        m_controls->actions.settingsResultFormatCis->setChecked(true);
    else if (m_settings->resultComplexForm == ComplexForm::Phasor)
        m_controls->actions.settingsResultFormatPolarAngle->setChecked(true);
    else
        m_controls->actions.settingsResultFormatCartesian->setChecked(true);
}

void MainWindow::checkInitialImaginaryUnit()
{
    if (m_settings->imaginaryUnit == 'j')
        m_controls->actions.settingsImaginaryUnitJ->setChecked(true);
    else
        m_controls->actions.settingsImaginaryUnitI->setChecked(true);
}

void MainWindow::checkInitialResultPrecision()
{
    switch (m_settings->resultPrecision) {
        case 0: m_controls->actions.settingsResultFormat0Digits->setChecked(true); break;
        case 2: m_controls->actions.settingsResultFormat2Digits->setChecked(true); break;
        case 3: m_controls->actions.settingsResultFormat3Digits->setChecked(true); break;
        case 8: m_controls->actions.settingsResultFormat8Digits->setChecked(true); break;
        case 15: m_controls->actions.settingsResultFormat15Digits->setChecked(true); break;
        case 50: m_controls->actions.settingsResultFormat50Digits->setChecked(true); break;
        case -1: m_controls->actions.settingsResultFormatAutoPrecision->setChecked(true); break;
        default: m_controls->actions.settingsResultFormatCustomDigits->setChecked(true); break;
    }
}

void MainWindow::saveSettings()
{
    if (m_dockLayout->docks.constants) {
        m_settings->constantsDockDomain = m_dockLayout->docks.constants->widget()->selectedDomain();
        m_settings->constantsDockSubdomain = m_dockLayout->docks.constants->widget()->selectedSubdomain();
        m_settings->constantsDockSearchText = m_dockLayout->docks.constants->widget()->searchText();
    }
    if (m_dockLayout->docks.functions) {
        m_settings->functionsDockDomain = m_dockLayout->docks.functions->widget()->selectedDomain();
        m_settings->functionsDockSearchText = m_dockLayout->docks.functions->widget()->searchText();
    }
    if (m_dockLayout->docks.units) {
        m_settings->unitsDockQuantity = m_dockLayout->docks.units->widget()->selectedQuantity();
        m_settings->unitsDockSearchText = m_dockLayout->docks.units->widget()->searchText();
        m_settings->unitsDockShowsPrefixedUnits = m_dockLayout->docks.units->widget()->showsPrefixedUnits();
    }
    if (m_dockLayout->docks.userFunctions)
        m_settings->userFunctionsDockSearchText = m_dockLayout->docks.userFunctions->widget()->searchText();
    if (m_dockLayout->docks.userUnits)
        m_settings->userUnitsDockSearchText = m_dockLayout->docks.userUnits->widget()->searchText();
    if (m_dockLayout->docks.variables)
        m_settings->variablesDockSearchText = m_dockLayout->docks.variables->widget()->searchText();
    if (m_dockLayout->docks.book)
        m_settings->formulaBookActivePage = m_dockLayout->docks.book->currentPage();

    // These values seed a window only when no session-layout record exists.
    // Use the active window rather than assigning ownership to the first one.
    MainWindow* defaultWindow = activeMainWindowForMenuAction(this);
    m_settings->windowGeometry = m_settings->windowPositionSave
        ? defaultWindow->saveGeometry()
        : QByteArray();
    m_settings->windowState = defaultWindow->saveState(MainWindowDockLayout::StateVersion);
    m_settings->dockColumnOrdersJson = QString::fromUtf8(
        QJsonDocument(defaultWindow->m_dockLayout->dockColumnOrders()).toJson(QJsonDocument::Compact));
    const QStringList openDocks = defaultWindow->m_dockLayout->openDockNames();
    m_settings->formulaBookDockVisible = openDocks.contains(QStringLiteral("BookDock"));
    m_settings->expressionPreviewDockVisible = openDocks.contains(QStringLiteral("ExpressionPreviewDock"));
    m_settings->constantsDockVisible = openDocks.contains(QStringLiteral("ConstantsDock"));
    m_settings->functionsDockVisible = openDocks.contains(QStringLiteral("FunctionsDock"));
    m_settings->unitsDockVisible = openDocks.contains(QStringLiteral("UnitsDock"));
    m_settings->historyDockVisible = openDocks.contains(QStringLiteral("HistoryDock"));
    m_settings->variablesDockVisible = openDocks.contains(QStringLiteral("VariablesDock"));
    m_settings->userFunctionsDockVisible = openDocks.contains(QStringLiteral("UserFunctionsDock"));
    m_settings->userUnitsDockVisible = openDocks.contains(QStringLiteral("UserUnitsDock"));
    m_settings->bitfieldVisible = openDocks.contains(QStringLiteral("BitfieldDock"));
    m_settings->keypadMode = defaultWindow->m_keypadMode;
    m_settings->keypadVisible = defaultWindow->m_widgets.keypad != nullptr;
    m_settings->keypadZoomPercent = defaultWindow->m_keypadZoomPercent;
    if (m_widgets.manual)
        m_settings->manualWindowGeometry = m_settings->windowPositionSave ? m_widgets.manual->saveGeometry() : QByteArray();
    if (m_workspace->activeDisplay != nullptr) {
#ifdef Q_OS_WIN
        m_settings->displayFont = FontSmoothing::followingSystem(m_workspace->activeDisplay->font()).toString();
#else
        m_settings->displayFont = m_workspace->activeDisplay->font().toString();
#endif
    }

    m_settings->save();
}

void MainWindow::saveSession(QString & fname)
{
    m_workspace->captureEditorTextInCurrentSession();
    QJsonObject json;
    m_workspace->activeSession->serialize(json);
    SessionStore::writeSessionJsonToFile(json, fname);
}

void MainWindow::saveSessionLayout(bool captureCurrentViewport, bool captureEditorState)
{
    const bool includeEditorState = captureEditorState || m_shutdownStateSaved || applicationShutdownInProgress();
    const auto editorForDisplay = [](ResultDisplay* display) -> Editor* {
        QWidget* page = display ? display->parentWidget() : nullptr;
        return page ? page->findChild<Editor*>(QString(), Qt::FindDirectChildrenOnly) : nullptr;
    };

    if (captureCurrentViewport) {
        QSet<MainWindow*> capturedWindows;
        for (const QPointer<MainWindow>& ptr : allMainWindows()) {
            MainWindow* window = ptr.data();
            if (window == nullptr || capturedWindows.contains(window))
                continue;

            capturedWindows.insert(window);
            window->m_workspace->captureVisibleSessionViewports();
        }
    }

    QJsonArray windows;
    int windowIndex = 0;
    QSet<MainWindow*> uniqueWindows;
    for (const QPointer<MainWindow>& ptr : allMainWindows()) {
        MainWindow* windowObject = ptr.data();
        if (windowObject == nullptr || windowObject->m_workspace->activeSession == nullptr)
            continue;
        if (uniqueWindows.contains(windowObject))
            continue;
        uniqueWindows.insert(windowObject);

        QJsonArray windowTabs;
        QStringList names;
        for (ResultDisplay* display : windowObject->m_workspace->splitPaneDisplays()) {
            for (const QString& name : windowObject->m_workspace->paneSessionNames(display)) {
                if (!name.isEmpty() && !names.contains(name, Qt::CaseInsensitive))
                    names.append(name);
            }
        }
        if (names.isEmpty())
            names = windowObject->m_workspace->loadedSessions.keys();
        const QString windowActivePaneSessionName = windowObject->m_workspace->activeDisplay != nullptr
            ? windowObject->m_workspace->currentTabs.value(windowObject->m_workspace->activeDisplay)
            : QString();
        const QJsonObject windowActiveEditorState = includeEditorState
            ? editorState(editorForDisplay(windowObject->m_workspace->activeDisplay))
            : QJsonObject();
        for (const QString& name : names) {
            windowTabs.append(sessionLayoutEntry(name,
                windowObject->m_workspace->viewportAnchors.value(name, qMakePair(-1, 0)),
                windowObject->m_workspace->scrollValues.value(name, -1),
                windowActiveEditorState,
                includeEditorState && name.compare(windowActivePaneSessionName, Qt::CaseInsensitive) == 0));
        }

        const auto nodeForWidget = [windowObject, includeEditorState, &editorForDisplay](QWidget* widget, const auto& selfRef) -> QJsonObject {
            QJsonObject node;
            if (widget == nullptr)
                return node;
            if (QSplitter* splitter = qobject_cast<QSplitter*>(widget)) {
                QJsonArray children;
                for (int i = 0; i < splitter->count(); ++i) {
                    const QJsonObject child = selfRef(splitter->widget(i), selfRef);
                    if (!child.isEmpty())
                        children.append(child);
                }
                QJsonArray sizes;
                for (int size : splitter->sizes())
                    sizes.append(size);
                node.insert(QStringLiteral("type"), QStringLiteral("split"));
                node.insert(QStringLiteral("orientation"),
                            splitter->orientation() == Qt::Horizontal ? QStringLiteral("horizontal") : QStringLiteral("vertical"));
                node.insert(QStringLiteral("sizes"), sizes);
                node.insert(QStringLiteral("children"), children);
                return node;
            }
            ResultDisplay* display = widget->findChild<ResultDisplay*>();
            if (display == nullptr)
                return node;
            node.insert(QStringLiteral("type"), QStringLiteral("pane"));
            const QString paneSessionName = windowObject->m_workspace->currentTabs.value(display);
            node.insert(QStringLiteral("active"), paneSessionName);
            QJsonArray paneTabs;
            const QJsonObject paneEditorState = includeEditorState
                ? editorState(editorForDisplay(display))
                : QJsonObject();
            for (const QString& name : windowObject->m_workspace->paneSessionNames(display)) {
                paneTabs.append(sessionLayoutEntry(name,
                    windowObject->m_workspace->viewportAnchors.value(name, qMakePair(-1, 0)),
                    windowObject->m_workspace->scrollValues.value(name, -1),
                    paneEditorState,
                    includeEditorState && name.compare(paneSessionName, Qt::CaseInsensitive) == 0));
            }
            node.insert(QStringLiteral("tabs"), paneTabs);
            return node;
        };

        QJsonObject windowRoot;
        const QList<ResultDisplay*> windowDisplays = windowObject->m_workspace->splitPaneDisplays();
        if (windowObject->m_workspace->splitContainer != nullptr && windowDisplays.size() > 1) {
            windowRoot = nodeForWidget(windowObject->m_workspace->splitContainer, nodeForWidget);
            windowRoot.insert(QStringLiteral("active"), windowObject->m_workspace->activeSession ? windowObject->m_workspace->activeSession->key() : QString());
            windowRoot.insert(QStringLiteral("tabs"), windowTabs);
        } else {
            windowRoot.insert(QStringLiteral("type"), QStringLiteral("tabs"));
            windowRoot.insert(QStringLiteral("active"), windowObject->m_workspace->activeSession ? windowObject->m_workspace->activeSession->key() : QString());
            windowRoot.insert(QStringLiteral("tabs"), windowTabs);
        }

        QJsonObject window;
        const QString id = QStringLiteral("window-%1").arg(windowIndex++);
        window.insert(QStringLiteral("id"), id);
        window.insert(QStringLiteral("active"), windowObject == this);
        window.insert(QStringLiteral("root"), windowRoot);
        const QStatusBar* windowStatusBar =
            windowObject->findChild<QStatusBar*>(QString(), Qt::FindDirectChildrenOnly);
        // isVisible() also becomes false when the top-level window is hidden
        // during shutdown. isHidden() records only the status bar's own choice.
        window.insert(QStringLiteral("statusBarVisible"),
                      windowStatusBar != nullptr && !windowStatusBar->isHidden());
        window.insert(QStringLiteral("statusBarAngleUnit"),
                      QString(QChar::fromLatin1(windowObject->m_controls->status.selectedAngleUnit)));
        window.insert(QStringLiteral("statusBarResultFormat"),
                      QString(QChar::fromLatin1(windowObject->m_controls->status.selectedResultFormat)));
        window.insert(QStringLiteral("statusBarResultPrecision"),
                      windowObject->m_controls->status.selectedResultPrecision);
        window.insert(QStringLiteral("bitfieldVisible"),
                      windowObject->m_dockLayout->docks.bitField != nullptr && !windowObject->m_dockLayout->docks.bitField->isHidden());
        window.insert(QStringLiteral("openDocks"), QJsonArray::fromStringList(windowObject->m_dockLayout->openDockNames()));
        window.insert(QStringLiteral("dockColumnOrders"), windowObject->m_dockLayout->dockColumnOrders());
        const bool keypadVisible = windowObject->m_widgets.keypad != nullptr;
        window.insert(QStringLiteral("keypadVisible"), keypadVisible);
        if (keypadVisible)
            window.insert(QStringLiteral("keypadMode"), static_cast<int>(windowObject->m_keypadMode));
        window.insert(QStringLiteral("keypadZoomPercent"), windowObject->m_keypadZoomPercent);
        window.insert(QStringLiteral("windowState"),
                      QString::fromLatin1(windowObject->saveState(MainWindowDockLayout::StateVersion).toBase64()));
        if (windowObject->m_settings->windowPositionSave)
            window.insert(QStringLiteral("geometry"), QString::fromLatin1(windowObject->saveGeometry().toBase64()));
        windows.append(window);
    }

    QJsonObject layout;
    layout.insert(QStringLiteral("scheme"), 1);
    layout.insert(QStringLiteral("kind"), QStringLiteral("session-layout"));
    layout.insert(QStringLiteral("qualifiedNames"), true);
    layout.insert(QStringLiteral("activeWindow"), QStringLiteral("window-0"));
    QSet<QString> privateNames;
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (window) {
            for (Session* session : window->m_workspace->loadedSessions) {
                if (session->isPrivate())
                    privateNames.insert(session->key());
            }
        }
    }
    QJsonArray persistentWindows;
    for (const QJsonValue& value : windows) {
        QJsonObject window = value.toObject();
        const QJsonObject persistentRoot = persistentSessionLayout(window.value(QStringLiteral("root")).toObject(), privateNames);
        if (!persistentRoot.isEmpty()) {
            window.insert(QStringLiteral("root"), persistentRoot);
            persistentWindows.append(window);
        }
    }
    if (!persistentWindows.isEmpty())
        layout.insert(QStringLiteral("activeWindow"), persistentWindows.first().toObject().value(QStringLiteral("id")));
    layout.insert(QStringLiteral("windows"), persistentWindows);

    m_settings->sessionLayoutJson = QString::fromUtf8(
        QJsonDocument(layout).toJson(QJsonDocument::Compact));
    m_settings->saveSessionLayoutJson();
}

void MainWindow::openImportedSession(Session* session)
{
    if (session == nullptr)
        return;

    if (m_sessionSavePending)
        flushPendingSessionSave();

    const QString title = SessionStore::firstAvailableImportedSessionName(
        session->name(), sessionsAcrossWindows(), session->isPlot());
    session->setName(title);
    const QString name = session->key();
    m_workspace->loadedSessions.insert(name, session);
    updatePaneLoadedSessionCounts();
    applyUserDefinitions();
    activateSession(session);

    QString importedSessionPath = SessionStore::sessionFilePath(name);
    saveSession(importedSessionPath);
    saveSessionLayout(false);
}

void MainWindow::activateSession(Session* session)
{
    StartupDiagnostics::AppearanceContext context("Activate session");
    if (session == nullptr)
        return;

    const bool previousSessionIsLoaded =
        m_workspace->activeSession != nullptr && m_workspace->loadedSessions.values().contains(m_workspace->activeSession);
    if (previousSessionIsLoaded && m_workspace->activeSession != session) {
        if (m_sessionSavePending)
            flushPendingSessionSave();
        m_workspace->captureEditorTextInCurrentSession();
        if (!m_workspace->activeSession->isPlot() && m_workspace->activeDisplay != nullptr
                && m_workspace->currentTabs.value(m_workspace->activeDisplay) == m_workspace->activeSession->key()) {
            m_workspace->viewportAnchors.insert(m_workspace->activeSession->key(), m_workspace->activeDisplay->viewportTopAnchor());
            QScrollBar* bar = m_workspace->activeDisplay->verticalScrollBar();
            const int scrollValue = bar->value() == bar->maximum()
                ? (std::numeric_limits<int>::max)()
                : bar->value();
            m_workspace->scrollValues.insert(m_workspace->activeSession->key(), scrollValue);
        }
    }

    const bool displayAlreadyShowsSession =
        m_workspace->activeDisplay != nullptr && m_workspace->activeDisplay->session() == session;

    m_workspace->activeSession = session;
    m_evaluator = m_workspace->activeSession->evaluator();
    m_evaluator->initializeBuiltInVariables();
    if (m_workspace->activeDisplay != nullptr)
        m_workspace->activeDisplay->setSession(m_workspace->activeSession);
    if (m_workspace->activeEditor != nullptr)
        m_workspace->activeEditor->setSession(m_workspace->activeSession);
    if (m_dockLayout->docks.history) {
        m_dockLayout->docks.history->widget()->setSession(m_workspace->activeSession);
        m_dockLayout->docks.history->widget()->setEnabled(!session->isPlot());
    }
    if (m_dockLayout->docks.expressionPreview)
        m_dockLayout->docks.expressionPreview->widget()->setEnabled(!session->isPlot());
    if (m_dockLayout->docks.variables)
        m_dockLayout->docks.variables->widget()->setEvaluator(m_evaluator);
    if (m_dockLayout->docks.userFunctions)
        m_dockLayout->docks.userFunctions->widget()->setEvaluator(m_evaluator);
    if (m_dockLayout->docks.userUnits)
        m_dockLayout->docks.userUnits->widget()->setEvaluator(m_evaluator);
    if (m_workspace->activeDisplay != nullptr) {
        addSessionToActivePane(session->key());
        m_workspace->showPage(m_workspace->activeDisplay, session);
    }
    m_pendingHistoryEditIndex = -1;
    if (m_workspace->activeDisplay != nullptr)
        m_workspace->activeDisplay->setEditingHistoryIndex(-1);
    if (m_workspace->activeEditor != nullptr)
        m_workspace->activeEditor->setHistoryArrowNavigationEnabled(true);
    if (!session->isPlot() && !displayAlreadyShowsSession)
        restoreEditorTextFromCurrentSession();
    if (m_workspace->activeEditor != nullptr && !session->isPlot())
        m_workspace->activeEditor->updateHistory();
    if (m_workspace->activeDisplay != nullptr && !session->isPlot() && !displayAlreadyShowsSession)
        m_workspace->activeDisplay->refresh();
    if (m_dockLayout->docks.history)
        m_dockLayout->docks.history->widget()->updateHistory();
    const auto notifySessionActivation = [this]() {
        const QScopedValueRollback notifying(m_notifyingSessionActivation, true);
        emit variablesChanged();
        emit functionsChanged();
        emit unitsChanged();
    };
    notifySessionActivation();
    QTimer::singleShot(0, this, notifySessionActivation);
    if (m_workspace->activeDisplay == nullptr) {
        m_conditions.autoAns = !m_workspace->activeSession->historyIsEmpty();
        updatePaneEditorCursorVisibility();
        return;
    }

    m_workspace->activeDisplay->viewport()->update();
    if (!session->isPlot() && !displayAlreadyShowsSession) {
        const QPair<int, int> anchor = m_workspace->viewportAnchors.value(m_workspace->activeSession->key(), qMakePair(-1, 0));
        const int scrollValue = m_workspace->scrollValues.value(m_workspace->activeSession->key(), -1);
        if (anchor.first >= 0) {
            m_workspace->activeDisplay->restoreViewportTopAnchor(anchor);
            QTimer::singleShot(0, this, [this, anchor]() {
                m_workspace->activeDisplay->restoreViewportTopAnchor(anchor);
            });
        }
        if (scrollValue >= 0) {
            m_workspace->activeDisplay->restoreScrollValue(scrollValue);
            QTimer::singleShot(0, this, [this, scrollValue]() {
                m_workspace->activeDisplay->restoreScrollValue(scrollValue);
            });
        }
    }
    m_conditions.autoAns = !m_workspace->activeSession->historyIsEmpty();
    updatePaneEditorCursorVisibility();
}

void MainWindow::restoreEditorTextFromCurrentSession()
{
    if (m_workspace->activeSession == nullptr || m_workspace->activeEditor == nullptr)
        return;

    m_workspace->activeEditor->setText(m_workspace->activeSession->editorText());
    m_workspace->activeEditor->setCursorPosition(m_workspace->activeEditor->text().size());
    showActiveEditorValueInBitfield();
    if (!m_workspace->activeEditor->text().trimmed().isEmpty())
        m_workspace->activeEditor->refreshAutoCalc();
    QTimer::singleShot(0, this, [this]() {
        if (m_workspace->activeEditor)
            m_workspace->activeEditor->refreshAutoCalc();
    });
    m_workspace->activeEditor->setFocus();
}

void MainWindow::initializeApplicationStyle()
{
    StartupDiagnostics::AppearanceContext context("Initialize application style");
    // Set the application style and fonts before any main-window widgets are
    // created.
#ifdef Q_OS_WIN
    FontSmoothing::applyToApplication();
    FontSmoothing::followSystemChanges();
#endif
    applySystemColorMode(Settings::instance()->systemColorMode);
    DockChrome::install();
}

MainWindow::MainWindow(bool restorePreviousSession, WindowLayout layout)
    : QMainWindow()
    , m_controls(std::make_unique<MainWindowControls>(*this))
    , m_dockLayout(std::make_unique<MainWindowDockLayout>(*this))
    , m_workspace(std::make_unique<MainWindowWorkspace>(*this))
    , m_restorePreviousSessionOnStartup(restorePreviousSession)
    , m_initialLayout(layout)
    , m_sessionRestorePending(restorePreviousSession)
{
    StartupDiagnostics::AppearanceContext context("Initial window construction");
    StartupDiagnostics::Scope windowTiming("Construct main window (total)");
    StartupDiagnostics::Scope timing("Register window");
    qApp->setQuitOnLastWindowClosed(false);
    m_dockLayout->applyDockCornerLayout();
    setAttribute(Qt::WA_Hover, true);
    setMouseTracking(true);
    if (primaryMainWindow().isNull())
        primaryMainWindow() = this;
    allMainWindows().append(QPointer<MainWindow>(this));
    if (objectName().isEmpty())
        setObjectName(QStringLiteral("window-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
    windowIds().insert(objectName(), QPointer<MainWindow>(this));

    timing.next("Create initial session and evaluator");
    m_workspace->activeSession = new Session();
    m_workspace->activeSession->setName(SessionStore::firstAvailableUntitledSessionName(m_workspace->loadedSessions));
    m_workspace->loadedSessions.insert(m_workspace->activeSession->key(), m_workspace->activeSession);
    timing.next("Load constants repository");
    m_constants = Constants::instance();
    m_evaluator = m_workspace->activeSession->evaluator();
    LongTaskRunner::install();
    timing.next("Load functions repository");
    m_functions = FunctionRepo::instance();
    m_evaluator->initializeBuiltInVariables();

    timing.next("Initialize window state and menu style");
    m_translator = 0;
    m_settings = Settings::instance();
    // Changing flags later can recreate the native window and repolish its
    // children. Choose the saved flag before constructing the interface.
    if (!isWaylandPlatform() && m_settings->windowAlwaysOnTop)
        setWindowFlag(Qt::WindowStaysOnTopHint);
    m_dockLayout->savedColumnOrders = QJsonDocument::fromJson(m_settings->dockColumnOrdersJson.toUtf8()).object();
    m_startupPrivateTabPending = restorePreviousSession && this == primaryMainWindow()
        && !g_restoringExtraWindows && m_settings->openPrivateTabOnStartup;
    if (g_restoringExtraWindows && primaryMainWindow()
        && primaryMainWindow()->m_startupPrivateTabPending) {
        setAttribute(Qt::WA_ShowWithoutActivating);
    }
    MenuStyle::install();
    m_keypadMode = m_settings->keypadMode;
    m_keypadZoomPercent = m_settings->keypadZoomPercent;
    DMath::complexMode = m_settings->complexNumbers;
    CMath::setImaginaryUnitSymbol(m_settings->imaginaryUnit);

    m_widgets.manual = 0;
    m_widgets.keypad  = 0;
    m_widgets.bitField = nullptr;
    m_widgets.keypadContainer = 0;

    m_conditions.autoAns = false;

    m_dockLayout->docks.book = 0;
    m_dockLayout->docks.history = 0;
    m_dockLayout->docks.constants = 0;
    m_dockLayout->docks.functions = 0;
    m_dockLayout->docks.units = 0;
    m_dockLayout->docks.variables = 0;
    m_dockLayout->docks.userFunctions = 0;
    m_dockLayout->docks.userUnits = 0;
    m_dockLayout->docks.bitField = 0;

    m_controls->status.angleUnit = 0;
    m_controls->status.angleUnitSection = 0;
    m_controls->status.angleUnitLabel = 0;
    m_controls->status.resultFormat = 0;
    m_controls->status.resultFormatSection = 0;
    m_controls->status.resultFormatLabel = 0;
    m_controls->status.resultPrecisionSeparator = 0;
    m_controls->status.resultPrecision = 0;
    m_controls->status.resultPrecisionSection = 0;
    m_controls->status.resultPrecisionLabel = 0;
    m_controls->status.angleUnitSeparator = 0;

    m_workspace->copyWidget = 0;
    m_pendingHistoryEditIndex = -1;
    m_shutdownStateSaved = false;
#ifdef SPEEDCRUNCH_ENABLE_UPDATE_CHECKS
    m_versionCheck = 0;
#endif
    m_deferredSessionSaveTimer = new QTimer(this);
    m_deferredSessionSaveTimer->setSingleShot(true);
    m_deferredSessionSaveTimer->setInterval(200);
    m_sessionSavePending = false;
    m_bulkEvaluationInProgress = false;
    m_bulkHistoryChanged = false;
    m_bulkVariablesChanged = false;
    m_bulkFunctionsChanged = false;
    m_bulkUnitsChanged = false;
    connect(m_deferredSessionSaveTimer, &QTimer::timeout, this, &MainWindow::flushPendingSessionSave);
    connect(qApp, &QApplication::focusChanged, this, &MainWindow::handleApplicationFocusChanged);
    qApp->installEventFilter(this);

    timing.next("Initialize window theme background");
    // Children created below inherit the window palette without a later pass.
    // Final theme application still refreshes palettes after settings restore.
    applyWindowThemeBackground(this, generatedSurfaceColors(m_settings).window);

    if (this == primaryMainWindow() && canCreateNativeWindowDuringFontLoading()) {
        // The first text widget below waits for the font list. Creating the
        // hidden native window first lets that work overlap the font loading.
        // The window flags and attributes that affect creation are set above.
        // Qt chooses the Windows title bar color from the window palette here,
        // so the theme palette must already be set.
        timing.next("Create native window during font loading");
        create();
    }

    // Widgets created after this lay out their text in the final font.
    timing.next("Apply UI language font");
    UiLanguageFont::apply(m_settings->language);
    timing.next("Create main UI (total)");
    createUi();
    timing.next("Apply startup settings (total)");
    applySettings();
    timing.next("Finalize theme and editor focus");
    StartupDiagnostics::AppearanceContext finalThemeContext("Finalize window theme");
    m_initializingUi = false;
    applyThemeSurfacePalette();
    if (!m_sessionRestorePending)
        refreshPaneThemes();
    // Keep direct window construction working without the startup initializer.
    DockChrome::install();
    updatePaneLoadedSessionCounts();
    // Set the initial focus after parenting the editor and restoring the docks.
    m_workspace->activeEditor->setFocus(Qt::OtherFocusReason);

#ifdef SPEEDCRUNCH_ENABLE_UPDATE_CHECKS
    timing.next("Initialize update checker");
    m_versionCheck = new VersionCheck(this, this);
    m_versionCheck->checkForUpdateAfterFirstPaint();
#endif
}

MainWindow::~MainWindow()
{
    // QWidget's destructor can change focus and hide docks before QObject
    // disconnects us. Stop these callbacks while MainWindow is still alive.
    disconnect(qApp, &QApplication::focusChanged, this, &MainWindow::handleApplicationFocusChanged);
    for (QDockWidget* dock : std::as_const(m_dockLayout->allDocks))
        disconnect(dock, nullptr, this, nullptr);
    qApp->removeEventFilter(this);
    // Each window installs its own translator. Without this, it would stay in
    // the application and keep its language after a later change.
    if (m_translator) {
        qApp->removeTranslator(m_translator);
        delete m_translator;
        m_translator = nullptr;
    }
    windowIds().remove(objectName());
    allMainWindows().removeAll(QPointer<MainWindow>(this));
    if (!applicationShutdownInProgress())
        updatePaneEditorCursorVisibility();
    if (m_dockLayout->docks.book)
        deleteBookDock();
    if (m_dockLayout->docks.constants)
        deleteConstantsDock();
    if (m_dockLayout->docks.variables)
        deleteVariablesDock();
    if (m_dockLayout->docks.userFunctions)
        deleteUserFunctionsDock();
    if (m_dockLayout->docks.userUnits)
        deleteUserUnitsDock();
    if (m_dockLayout->docks.functions)
        deleteFunctionsDock();
    if (m_dockLayout->docks.units)
        deleteUnitsDock();
    if (m_dockLayout->docks.history)
        deleteHistoryDock();
}

void MainWindow::showAboutDialog()
{
    AboutBox dialog(this);
    dialog.exec();
}

void MainWindow::showDiagnosticsDialog()
{
    int windows = 0;
    int panes = 0;
    int sessions = 0;
    int unreadSessions = 0;
    qint64 historyEntries = 0;
    qint64 variables = 0;
    qint64 functions = 0;
    qint64 units = 0;
    for (const auto& pointer : allMainWindows()) {
        if (MainWindow* window = pointer.data()) {
            ++windows;
            panes += window->m_workspace->splitPaneDisplays().size();
            sessions += window->m_workspace->loadedSessions.size();
            for (const Session* session : window->m_workspace->loadedSessions) {
                // Reporting must not read files that are not open yet.
                if (session->hasDeferredFile()) {
                    ++unreadSessions;
                    continue;
                }
                historyEntries += session->historySize();
                variables += session->variablesToList().size();
                functions += session->UserFunctionsToList().size();
                units += session->userUnitsToList().size();
            }
        }
    }
    const QString workload = QStringLiteral(
        "Open windows: %1\nVisible session panes: %2\nLoaded sessions: %3\n"
        "Sessions not read yet: %8\n"
        "Loaded history entries: %4\nVariables: %5\nUser functions: %6\nUser units: %7\n"
        "Window angle unit: %9\n")
        .arg(windows).arg(panes).arg(sessions).arg(historyEntries)
        .arg(variables).arg(functions).arg(units).arg(unreadSessions)
        .arg(statusBarAngleUnitValue());
    DiagnosticsDialog dialog(appDiagnosticsReport(workload), this);
    dialog.exec();
}

void MainWindow::clearHistory()
{
    if (m_workspace->activeSession->isPlot())
        return clearPlot(false);
    if (m_workspace->activeSession->historyIsEmpty() && m_workspace->activeEditor->text().isEmpty())
        return;

    if (!m_settings->skipClearSessionConfirmation) {
        QMessageBox confirmation(this);
        confirmation.setIcon(QMessageBox::Question);
        confirmation.setWindowTitle(tr("Clear History"));
        confirmation.setText(tr("Clear this session's calculations and unfinished expression?"));
        confirmation.setInformativeText(tr("Session variables, functions, and units are kept."));
        confirmation.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
        confirmation.setDefaultButton(QMessageBox::No);
        confirmation.setEscapeButton(QMessageBox::No);
        QShortcut clearHistoryEscape(QKeySequence(Qt::Key_Escape), &confirmation);
        connect(&clearHistoryEscape, &QShortcut::activated, &confirmation, &QMessageBox::reject);
        if (confirmation.exec() != QMessageBox::Yes)
            return;
    }

    m_workspace->activeSession->clearHistory();
    m_pendingHistoryEditIndex = -1;
    m_workspace->activeDisplay->setEditingHistoryIndex(-1);
    m_workspace->activeEditor->setHistoryArrowNavigationEnabled(true);
    clearEditorAndBitfield();
    emit historyChanged();

    m_conditions.autoAns = false;
    saveSessionToDefaultPath();
}

void MainWindow::clearSession()
{
    if (m_workspace->activeSession->isPlot())
        return clearPlot(true);
    if (m_workspace->activeSession->historyIsEmpty()
            && m_workspace->activeSession->variablesToList().isEmpty()
            && m_workspace->activeSession->UserFunctionsToList().isEmpty()
            && m_workspace->activeSession->userUnitsToList().isEmpty()
            && m_workspace->activeEditor->text().isEmpty()) {
        return;
    }

    {
        QMessageBox confirmation(this);
        confirmation.setIcon(QMessageBox::Question);
        confirmation.setWindowTitle(tr("Reset"));
        confirmation.setText(tr("Reset this session's calculations, unfinished expression, variables, functions, and units?"));
        confirmation.setInformativeText(tr("Global user definitions are kept."));
        confirmation.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
        confirmation.setDefaultButton(QMessageBox::No);
        confirmation.setEscapeButton(QMessageBox::No);
        QShortcut clearSessionEscape(QKeySequence(Qt::Key_Escape), &confirmation);
        connect(&clearSessionEscape, &QShortcut::activated, &confirmation, &QMessageBox::reject);
        if (confirmation.exec() != QMessageBox::Yes)
            return;
    }

    m_workspace->activeSession->clearHistory();
    m_workspace->activeSession->clearVariables();
    m_workspace->activeSession->clearUserFunctions();
    m_workspace->activeSession->clearUserUnits();
    m_pendingHistoryEditIndex = -1;
    m_workspace->activeDisplay->setEditingHistoryIndex(-1);
    m_workspace->activeEditor->setHistoryArrowNavigationEnabled(true);
    clearEditorAndBitfield();
    m_evaluator->initializeBuiltInVariables();
    applyUserDefinitions();
    emit historyChanged();
    emit variablesChanged();
    emit functionsChanged();
    emit unitsChanged();

    m_conditions.autoAns = false;
    saveSessionToDefaultPath();
}

void MainWindow::showNewSessionDialog()
{
    createUntitledSession();
    saveSessionLayout(false);
}

QString MainWindow::firstAvailableSessionNameAcrossWindows(bool privateSession) const
{
    const auto sessions = sessionsAcrossWindows();
    if (!privateSession)
        return SessionStore::firstAvailableUntitledSessionName(sessions);
    for (int number = 1; number < (std::numeric_limits<int>::max)(); ++number) {
        const QString name = QStringLiteral("Private-%1").arg(number);
        if (!SessionStore::loadedSessionNameExists(sessions, name) && !SessionStore::sessionFileExists(SessionStore::sessionFilePath(name)))
            return name;
    }
    return SessionStore::firstAvailableImportedSessionName(QStringLiteral("Private"), sessions);
}

void MainWindow::showNewPrivateSession()
{
    Session* session = new Session();
    session->setPrivate(true);
    session->setName(firstAvailableSessionNameAcrossWindows(true));
    m_workspace->loadedSessions.insert(session->name(), session);
    applyUserDefinitions();
    activateSession(session);
    // Startup must keep the saved workspace intact while other windows restore.
    if (!m_startupPrivateTabPending)
        saveSessionLayout(false);
}

void MainWindow::finishStartupSessionRestore(bool restoredSession)
{
    StartupDiagnostics::Scope timing("Finalize startup session and focus");
    // A failed load keeps the initial pane, which still needs its final theme.
    if (!restoredSession)
        refreshPaneThemes();
    if (m_startupPrivateTabPending) {
        const bool emptyUntitledSession = SessionStore::untitledSessionNumber(m_workspace->activeSession->key()) > 0
            && !sessionHasPersistableContent(m_workspace->activeSession)
            && m_workspace->activeEditor->text().trimmed().isEmpty();
        if (restoredSession && !emptyUntitledSession) {
            showNewPrivateSession();
        } else {
            // Reuse a blank tab instead of opening an extra empty ordinary session.
            m_workspace->activeSession->setPrivate(true);
            renameLoadedSession(m_workspace->activeSession, firstAvailableSessionNameAcrossWindows(true));
            applyUserDefinitions();
        }
        m_startupPrivateTabPending = false;
        if (isVisible()) {
            raise();
            activateWindow();
        }
    }
    // Startup always ends in the active editor, even if a dock input took focus
    // while the saved window layout was being restored.
    {
        StartupDiagnostics::Scope focusTiming("Restore startup editor focus");
        if (isActiveWindow())
            m_workspace->setActiveEditorDisplayPane(m_workspace->activeDisplay, m_workspace->activeEditor, true);
        else if (auto* input = m_workspace->plotInput())
            input->setFocus(Qt::OtherFocusReason);
        else
            m_workspace->activeEditor->setFocus(Qt::OtherFocusReason);
    }
    m_sessionRestorePending = false;
    m_workspace->refreshPlots();
    if (m_showAfterSessionRestore)
        showWhenReady();
}

void MainWindow::showWhenReady()
{
    // File I/O runs in a worker. Showing the placeholder before its reply
    // exposes an empty tab and lets native styles paint an unfinished layout.
    if (m_sessionRestorePending) {
        m_showAfterSessionRestore = true;
        return;
    }
    StartupDiagnostics::Scope timing("Show restored window");
    const bool preserveStartupFocus = testAttribute(Qt::WA_ShowWithoutActivating);
    {
        StartupDiagnostics::Scope showTiming("Show native window and activate layout");
        // Split show() at the native window creation and the Show event, so
        // the report separates creating, laying out and showing the window.
        const qint64 showStartNs = StartupDiagnostics::isRecording() ? StartupDiagnostics::now() : -1;
        const bool created = testAttribute(Qt::WA_WState_Created);
        m_nativeWindowCreatedNs = -1;
        m_showEventNs = -1;
        show();
        // Test the runtime value first: without diagnostics, showStartNs is a
        // constant and MSVC warns about a constant condition (C4127).
        if (m_showEventNs >= 0 && showStartNs >= 0) {
            qint64 layoutStartNs = showStartNs;
            if (!created && m_nativeWindowCreatedNs >= 0) {
                StartupDiagnostics::recordPhase("Create native window while showing",
                                                showStartNs, m_nativeWindowCreatedNs);
                layoutStartNs = m_nativeWindowCreatedNs;
            }
            StartupDiagnostics::recordPhase("Polish and lay out window before showing",
                                            layoutStartNs, m_showEventNs);
            StartupDiagnostics::recordPhase("Show window in window system",
                                            m_showEventNs, StartupDiagnostics::now());
        }
    }
    timing.next("Restore activation after showing window");
    setAttribute(Qt::WA_ShowWithoutActivating, false);
    if (preserveStartupFocus && primaryMainWindow()) {
        MainWindow* startupWindow = primaryMainWindow();
        QTimer::singleShot(0, startupWindow, [startupWindow]() {
            if (!startupWindow->m_workspace->activeSession || !startupWindow->m_workspace->activeSession->isPrivate())
                return;
            startupWindow->raise();
            startupWindow->activateWindow();
            startupWindow->m_workspace->activeEditor->setFocus();
        });
    }
}

void MainWindow::setVisible(bool visible)
{
    // An explicit show or hide cancels a display request waiting for disk I/O.
    m_showAfterSessionRestore = false;
    QMainWindow::setVisible(visible);
}

void MainWindow::renameLoadedSession(Session* session, const QString& newName)
{
    const QString originalName = session->key();
    session->setName(newName);
    const QString name = session->key();
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (!window)
            continue;
        // Old reopen snapshots must not bring back the session's saved identity.
        for (int i = window->m_workspace->closedSessionTabs.size() - 1; i >= 0; --i) {
            if (window->m_workspace->closedSessionTabs.at(i).name == originalName)
                window->m_workspace->closedSessionTabs.removeAt(i);
        }
        if (window->m_workspace->loadedSessions.value(originalName) != session)
            continue;
        window->m_workspace->loadedSessions.remove(originalName);
        window->m_workspace->loadedSessions.insert(name, session);
        if (window->m_workspace->viewportAnchors.contains(originalName))
            window->m_workspace->viewportAnchors.insert(name, window->m_workspace->viewportAnchors.take(originalName));
        if (window->m_workspace->scrollValues.contains(originalName))
            window->m_workspace->scrollValues.insert(name, window->m_workspace->scrollValues.take(originalName));
        for (QString& paneName : window->m_workspace->currentTabs) {
            if (paneName == originalName)
                paneName = name;
        }
        for (QStringList& names : window->m_workspace->paneTabs) {
            for (QString& paneName : names) {
                if (paneName == originalName)
                    paneName = name;
            }
        }
        window->updatePaneTabBars();
    }
}

void MainWindow::convertSessionPrivacy()
{
    if (m_workspace->activeSession == nullptr || m_workspace->activeSession->isPlot())
        return;
    Session* session = m_workspace->activeSession;
    const QString originalName = session->name();
    const bool makePrivate = !session->isPrivate();
    if (makePrivate) {
        QMessageBox confirmation(QMessageBox::Warning, tr("Make Session Private"),
            tr("The saved session %1 will be deleted. Its contents will stay open in a private session "
               "and will be discarded when that session is closed or SpeedCrunch exits.")
                .arg(originalName), QMessageBox::Yes | QMessageBox::Cancel, this);
        confirmation.setDefaultButton(QMessageBox::Cancel);
        confirmation.setEscapeButton(QMessageBox::Cancel);
        confirmation.button(QMessageBox::Yes)->setText(tr("Make Private"));
        if (confirmation.exec() != QMessageBox::Yes || m_workspace->loadedSessions.value(session->key()) != session)
            return;
    }

    m_workspace->captureEditorTextInCurrentSession();
    const QString name = firstAvailableSessionNameAcrossWindows(makePrivate);
    if (makePrivate) {
        const QString path = SessionStore::sessionFilePath(session->key());
        if (!SessionStore::removeSessionFile(path)) {
            QMessageBox::warning(this, tr("Make Session Private"),
                                 tr("Could not delete the saved session %1.").arg(path));
            saveSessionToDefaultPath();
            return;
        }
    } else {
        QJsonObject json;
        session->serialize(json);
        json.insert(QLatin1String(SessionJsonKeys::Session), name);
        if (SessionStore::writeSessionJsonToFile(json, SessionStore::sessionFilePath(name))
            != SessionStore::WriteResult::Saved) {
            QMessageBox::warning(this, tr("Keep Session"),
                                 tr("Could not save the session. It remains private."));
            return;
        }
    }
    if (m_workspace->activeSession == session)
        cancelPendingSessionSave();
    session->setPrivate(makePrivate);
    renameLoadedSession(session, name);
    saveSessionLayout(true, !makePrivate);
}

void MainWindow::discardClosedSessions()
{
    for (auto it = m_workspace->loadedSessions.begin(); it != m_workspace->loadedSessions.end();) {
        Session* session = it.value();
        bool attached = session == m_workspace->activeSession;
        for (const QStringList& names : m_workspace->paneTabs)
            attached = attached || names.contains(it.key());
        if ((session->isPrivate() || session->isPlot()) && !attached) {
            m_workspace->viewportAnchors.remove(it.key());
            m_workspace->scrollValues.remove(it.key());
            it = m_workspace->loadedSessions.erase(it);
            delete session;
        } else {
            ++it;
        }
    }
}

void MainWindow::showNewSessionWindow()
{
    createNewSessionWindow();
}

MainWindow* MainWindow::createNewSessionWindow(bool activate)
{
    if (m_shutdownStateSaved)
        return nullptr;

    MainWindow* window = new MainWindow(false, WindowLayout::CopyLater);
    window->setAttribute(Qt::WA_DeleteOnClose, true);

    Session* session = window->m_workspace->activeSession;
    if (session != nullptr) {
        const QString name = firstAvailableUntitledSessionNameAcrossWindows(window);
        if (session->name().compare(name, Qt::CaseInsensitive) != 0) {
            window->m_workspace->loadedSessions.remove(session->name());
            session->setName(name);
            window->m_workspace->loadedSessions.insert(name, session);
        }
        session->setEditorText(QString());
        window->m_workspace->viewportAnchors.clear();
        window->m_workspace->scrollValues.clear();
        if (window->m_workspace->activeDisplay != nullptr) {
            window->m_workspace->currentTabs.clear();
            window->m_workspace->paneTabs.clear();
            window->m_workspace->currentTabs.insert(window->m_workspace->activeDisplay, name);
            window->m_workspace->paneTabs.insert(window->m_workspace->activeDisplay, QStringList(name));
            window->m_workspace->activeDisplay->setSession(session);
            window->m_workspace->activeDisplay->refresh();
        }
        if (window->m_workspace->activeEditor != nullptr) {
            window->m_workspace->activeEditor->setSession(session);
            window->m_workspace->activeEditor->setText(QString());
            window->m_workspace->activeEditor->setCursorPosition(0);
            window->m_workspace->activeEditor->updateHistory();
            window->m_workspace->activeEditor->refreshAutoCalc();
        }
        window->m_conditions.autoAns = false;
        window->updatePaneLoadedSessionCounts();
    }

    // Qt needs the window state before the dock layout. The window system then
    // chooses the size and position of a maximized or full screen window.
    const bool sizedBySystem = windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen);
    if (sizedBySystem)
        window->restoreGeometry(saveGeometry());
    window->copyWindowLayoutFrom(this);

    if (!sizedBySystem) {
        window->resize(size());

        QRect availableGeometry;
        if (QScreen* targetScreen = QGuiApplication::screenAt(frameGeometry().center()))
            availableGeometry = targetScreen->availableGeometry();
        else if (QGuiApplication::primaryScreen() != nullptr)
            availableGeometry = QGuiApplication::primaryScreen()->availableGeometry();

        QPoint targetPos = frameGeometry().topLeft() + QPoint(32, 32);
        if (!availableGeometry.isEmpty()
                && !availableGeometry.contains(QRect(targetPos, window->size()))) {
            targetPos = availableGeometry.center() - QRect(QPoint(0, 0), window->size()).center();
        }
        window->move(targetPos);
    }
    window->setAttribute(Qt::WA_ShowWithoutActivating, !activate);
    window->show();
    window->setAttribute(Qt::WA_ShowWithoutActivating, false);
    if (activate) {
        window->raise();
        window->activateWindow();
    }
    window->saveSessionLayout(false);
    return window;
}

void MainWindow::createNewSessionTab()
{
    if (!m_shutdownStateSaved)
        showNewSessionDialog();
}

MainWindow* MainWindow::primaryWindow()
{
    return primaryMainWindow().data();
}

MainWindow* MainWindow::subsequentLaunchWindow()
{
    MainWindow* target = activeMainWindowForMenuAction(primaryMainWindow());
    if (target && allMainWindows().contains(QPointer<MainWindow>(target))
        && !target->m_shutdownStateSaved)
        return target;
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (window && !window->m_shutdownStateSaved)
            return window;
    }
    return nullptr;
}

bool MainWindow::sessionRestoreInProgress()
{
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (window && window->m_sessionRestorePending)
            return true;
    }
    return false;
}

void MainWindow::showOpenSessionDialog()
{
    for (const auto& window : allMainWindows()) {
        if (window)
            window->flushPendingSessionSave();
    }
    SessionStore::waitForAsyncSessionIo();
    const auto entries = SessionStore::savedSessions();

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Open Session"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* filters = new QHBoxLayout;
    auto* search = new QLineEdit(&dialog);
    search->setPlaceholderText(tr("Search sessions"));
    search->setClearButtonEnabled(true);
    auto* kind = new QComboBox(&dialog);
    kind->setAccessibleName(tr("Session type"));
    kind->addItems({tr("All"), tr("Calculations"), tr("Plots")});
    kind->setCurrentIndex(qBound(0, m_settings->openSessionFilter, 2));
    filters->addWidget(search, 1);
    filters->addWidget(kind);
    layout->addLayout(filters);
    auto* list = new QTreeWidget(&dialog);
    list->setRootIsDecorated(false);
    list->setHeaderLabels({tr("Name"), tr("Type"), tr("Last modified")});
    list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    list->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    const auto icon = SessionPaneWidgets::plotIcon(list->palette().color(QPalette::Text));
    for (int i = 0; i < entries.size(); ++i) {
        const auto& entry = entries.at(i);
        const bool plot = SessionKey::isPlot(entry.key);
        auto* item = new QTreeWidgetItem(list, {SessionKey::name(entry.key), plot ? tr("Plot") : tr("Calculation")});
        item->setData(0, Qt::UserRole, i);
        item->setData(2, Qt::DisplayRole, entry.modified);
        if (plot)
            item->setIcon(0, icon);
        if (m_workspace->activeSession && entry.key == m_workspace->activeSession->key())
            list->setCurrentItem(item);
    }
    list->setSortingEnabled(true);
    list->sortItems(2, Qt::DescendingOrder);
    layout->addWidget(list);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Open | QDialogButtonBox::Cancel, &dialog);
    auto* openButton = buttons->button(QDialogButtonBox::Open);
    layout->addWidget(buttons);
    const auto filter = [&]() {
        QTreeWidgetItem* first = nullptr;
        for (int i = 0; i < list->topLevelItemCount(); ++i) {
            auto* item = list->topLevelItem(i);
            const auto& entry = entries.at(item->data(0, Qt::UserRole).toInt());
            const int type = SessionKey::isPlot(entry.key) ? 2 : 1;
            item->setHidden((kind->currentIndex() && kind->currentIndex() != type)
                            || !item->text(0).contains(search->text(), Qt::CaseInsensitive));
            if (!first && !item->isHidden())
                first = item;
        }
        if (!list->currentItem() || list->currentItem()->isHidden())
            list->setCurrentItem(first);
        openButton->setEnabled(first != nullptr);
    };
    connect(search, &QLineEdit::textChanged, &dialog, filter);
    connect(kind, &QComboBox::currentIndexChanged, &dialog, filter);
    connect(list, &QTreeWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    filter();
    search->setFocus();
    dialog.resize(36 * fontMetrics().height(), 24 * fontMetrics().height());
    const int result = dialog.exec();
    m_settings->openSessionFilter = kind->currentIndex();
    if (result != QDialog::Accepted || !list->currentItem() || list->currentItem()->isHidden())
        return;

    const auto& entry = entries.at(list->currentItem()->data(0, Qt::UserRole).toInt());
    if (focusOpenSession(entry.key)) {
        saveSessionLayout(false);
        return;
    }

    Session* selectedSession = m_workspace->loadedSessions.value(entry.key, nullptr);
    bool reloadedSession = false;
    if (selectedSession == nullptr) {
        selectedSession = new Session();
        if (!selectedSession->deSerialize(entry.json, false)) {
            delete selectedSession;
            return;
        }
        m_workspace->loadedSessions.insert(entry.key, selectedSession);
        updatePaneLoadedSessionCounts();
        reloadedSession = true;
    }
    // Deserializing a saved session replaces its symbol tables. Startup global
    // definitions are applied after normal restore, so manual open/reload has
    // to do the same or an empty session appears to have no global symbols.
    if (reloadedSession)
        applyUserDefinitions();

    if (selectedSession != m_workspace->activeSession)
        saveSessionToDefaultPath();

    activateSession(selectedSession);
    saveSessionLayout(false);
}

void MainWindow::showDuplicateSessionDialog()
{
    if (m_workspace->activeSession == nullptr)
        return;

    m_workspace->captureEditorTextInCurrentSession();

    const QString originalName = SessionStore::normalizedSessionName(m_workspace->activeSession->name());
    while (true) {
        bool accepted = false;
        const QString enteredName = QInputDialog::getText(
            this,
            tr("Clone Session"),
            tr("Session name:"),
            QLineEdit::Normal,
            m_workspace->activeSession->isPrivate() ? firstAvailableSessionNameAcrossWindows(true)
                                   : originalName + QStringLiteral(" (copy)"),
            &accepted).trimmed();
        if (!accepted)
            return;

        const QString title = SessionStore::normalizedSessionName(enteredName);
        const QString name = SessionKey::make(title, m_workspace->activeSession->isPlot());
        if (SessionStore::loadedSessionNameExists(sessionsAcrossWindows(), name)
            || SessionStore::sessionFileExists(SessionStore::sessionFilePath(name))) {
            QMessageBox::warning(this,
                                 tr("Clone Session"),
                                 tr("A session named %1 already exists.").arg(title));
            continue;
        }

        QJsonObject duplicateJson;
        m_workspace->activeSession->serialize(duplicateJson);
        duplicateJson.insert(QLatin1String(SessionJsonKeys::Session), title);

        const QString duplicatePath = SessionStore::sessionFilePath(name);
        if (m_workspace->activeSession->isPrivate()) {
            Session* duplicate = new Session(*m_workspace->activeSession);
            duplicate->setName(title);
            m_workspace->loadedSessions.insert(name, duplicate);
            activateSession(duplicate);
            saveSessionLayout(false);
            return;
        }
        const auto writeResult = SessionStore::writeSessionJsonToFile(duplicateJson, duplicatePath);
        if (writeResult == SessionStore::WriteResult::OpenFailed) {
            QMessageBox::warning(this,
                                 tr("Clone Session"),
                                 tr("Could not create session file %1.").arg(duplicatePath));
            continue;
        }
        if (writeResult == SessionStore::WriteResult::WriteFailed) {
            QMessageBox::warning(this,
                                 tr("Clone Session"),
                                 tr("Could not write session file %1.").arg(duplicatePath));
            continue;
        }

        Session* duplicateSession = new Session();
        duplicateSession->deSerialize(duplicateJson, false);
        duplicateSession->setName(title);
        duplicateSession->setEditorText(m_workspace->activeSession->editorText());
        m_workspace->loadedSessions.insert(name, duplicateSession);
        updatePaneLoadedSessionCounts();

        activateSession(duplicateSession);
        m_conditions.autoAns = !duplicateSession->historyIsEmpty();
        saveSessionLayout(false);
        return;
    }
}

void MainWindow::showRenameSessionDialog()
{
    if (m_workspace->activeSession == nullptr)
        return;

    const QString originalName = m_workspace->activeSession->key();
    while (true) {
        bool accepted = false;
        const QString enteredName = QInputDialog::getText(
            this, tr("Rename Session"), tr("Session name:"), QLineEdit::Normal,
            SessionKey::name(originalName), &accepted).trimmed();
        if (!accepted)
            return;
        const QString title = SessionStore::normalizedSessionName(enteredName);
        const QString name = SessionKey::make(title, m_workspace->activeSession->isPlot());
        if (name == originalName)
            return;

        if (SessionStore::loadedSessionNameExists(sessionsAcrossWindows(), name)
            || SessionStore::sessionFileExists(SessionStore::sessionFilePath(name))) {
            QMessageBox::warning(this, tr("Rename Session"),
                                 tr("A session named %1 already exists.").arg(title));
            continue;
        }
        m_workspace->captureEditorTextInCurrentSession();
        if (!m_workspace->activeSession->isPrivate()) {
            QJsonObject json;
            m_workspace->activeSession->serialize(json);
            json.insert(QLatin1String(SessionJsonKeys::Session), title);
            const QString path = SessionStore::sessionFilePath(name);
            if (SessionStore::writeSessionJsonToFile(json, path) != SessionStore::WriteResult::Saved) {
                QMessageBox::warning(this, tr("Rename Session"),
                                     tr("Could not save session file %1.").arg(path));
                continue;
            }
            const QString originalPath = SessionStore::sessionFilePath(originalName);
            if (!SessionStore::sameSessionFile(path, originalPath)
                && !SessionStore::removeSessionFile(originalPath)) {
                SessionStore::removeSessionFile(path);
                QMessageBox::warning(this, tr("Rename Session"),
                                     tr("Could not delete session file %1.").arg(originalPath));
                continue;
            }
            cancelPendingSessionSave();
        }
        renameLoadedSession(m_workspace->activeSession, title);
        saveSessionLayout();
        return;
    }
}

void MainWindow::closeCurrentSession()
{
    if (m_workspace->activeSession == nullptr)
        return;

    QStringList names = m_workspace->paneSessionNames(m_workspace->activeDisplay);
    if (names.size() <= 1) {
        if (m_workspace->splitPaneDisplays().size() <= 1) {
            const QString closingName = m_workspace->activeSession->key();
            rememberClosedSessionTab(m_workspace->activeDisplay, closingName);
            if (shouldDeleteSessionFileOnClose(closingName, m_workspace->activeSession)) {
                SessionStore::removeSessionFile(SessionStore::sessionFilePath(closingName));
                cancelPendingSessionSave();
            } else if (sessionHasPersistableContent(m_workspace->activeSession)) {
                saveSessionToDefaultPath();
            }

            // If other windows are open, close this window with its last tab.
            // If this is the only window, open a new untitled tab instead, so
            // the app keeps running.
            if (otherMainWindowIsOpen(this)) {
                close();
                return;
            }

            Session* replacementSession = createUntitledSession(true);
            QStringList paneNames = m_workspace->paneSessionNames(m_workspace->activeDisplay);
            paneNames.removeAll(closingName);
            if (replacementSession != nullptr && !paneNames.contains(replacementSession->name(), Qt::CaseInsensitive))
                paneNames.append(replacementSession->name());
            m_workspace->paneTabs.insert(m_workspace->activeDisplay, paneNames);
            m_workspace->currentTabs.insert(m_workspace->activeDisplay, replacementSession ? replacementSession->name() : QString());

            Session* closingSession = m_workspace->loadedSessions.take(closingName);
            m_workspace->viewportAnchors.remove(closingName);
            m_workspace->scrollValues.remove(closingName);
            delete closingSession;
            updatePaneLoadedSessionCounts();
            saveSessionLayout(false);
            return;
        }

        QWidget* pane = paneWidgetForDisplay(m_workspace->activeDisplay);
        QSplitter* parentSplitter = qobject_cast<QSplitter*>(pane ? pane->parentWidget() : nullptr);
        if (parentSplitter == nullptr)
            return;
        const int closingPaneIndex = parentSplitter->indexOf(pane);
        const int nextPaneIndex = closingPaneIndex + 1 < parentSplitter->count()
            ? closingPaneIndex + 1
            : qMax(0, closingPaneIndex - 1);
        QWidget* nextPane = parentSplitter->widget(nextPaneIndex);
        ResultDisplay* nextDisplay = nextPane ? nextPane->findChild<ResultDisplay*>() : nullptr;
        Editor* nextEditor = nextPane ? nextPane->findChild<Editor*>() : nullptr;
        if (nextDisplay == nullptr || nextEditor == nullptr || pane == nextPane)
            return;

        const QString closingName = m_workspace->activeSession->key();
        rememberClosedSessionTab(m_workspace->activeDisplay, closingName);
        m_workspace->captureEditorTextInCurrentSession();
        QTabBar* closingTabBar = m_workspace->displayTabBar(m_workspace->activeDisplay);
        m_workspace->currentTabs.remove(m_workspace->activeDisplay);
        m_workspace->paneTabs.remove(m_workspace->activeDisplay);
        m_workspace->paneTabBars.remove(m_workspace->activeDisplay);
        if (closingTabBar != nullptr)
            m_workspace->tabBarDisplays.remove(closingTabBar);
        m_workspace->bindActivePane(nextDisplay, nextEditor);
        deletePaneAfterSessionTabDrag(pane);
        m_workspace->normalizeSplitContainerTree();
        updatePaneLoadedSessionCounts();
        Session* nextSession = m_workspace->loadedSessions.value(m_workspace->currentTabs.value(nextDisplay), nullptr);
        if (nextSession != nullptr)
            activateSession(nextSession);
        discardClosedSessions();
        saveSessionLayout(false);
        return;
    }

    const QString closingName = m_workspace->activeSession->key();
    rememberClosedSessionTab(m_workspace->activeDisplay, closingName);
    if (shouldDeleteSessionFileOnClose(closingName, m_workspace->activeSession)) {
        SessionStore::removeSessionFile(SessionStore::sessionFilePath(closingName));
        cancelPendingSessionSave();
    } else if (sessionHasPersistableContent(m_workspace->activeSession)) {
        saveSessionToDefaultPath();
    }

    const int closingIndex = names.indexOf(closingName);
    const int nextIndex = closingIndex >= 0 && closingIndex + 1 < names.size()
        ? closingIndex + 1
        : qMax(0, closingIndex - 1);
    const QString nextName = names.value(nextIndex);
    Session* nextSession = m_workspace->loadedSessions.value(nextName, nullptr);
    if (nextSession == nullptr || nextSession == m_workspace->activeSession)
        return;

    QStringList paneNames = m_workspace->paneSessionNames(m_workspace->activeDisplay);
    paneNames.removeAll(closingName);
    m_workspace->paneTabs.insert(m_workspace->activeDisplay, paneNames);
    activateSession(nextSession);
    discardClosedSessions();
    updatePaneLoadedSessionCounts();
    saveSessionLayout(false);
}

void MainWindow::closeCurrentPane()
{
    if (m_workspace->activeDisplay == nullptr || m_workspace->activeEditor == nullptr || m_workspace->activeSession == nullptr)
        return;

    m_workspace->captureEditorTextInCurrentSession();

    ResultDisplay* closingDisplay = m_workspace->activeDisplay;
    QWidget* closingPane = paneWidgetForDisplay(closingDisplay);
    if (closingPane == nullptr)
        return;

    QStringList closingNames = m_workspace->paneSessionNames(closingDisplay);
    if (closingNames.isEmpty() && m_workspace->activeSession != nullptr)
        closingNames.append(m_workspace->activeSession->key());

    const auto saveLoadedSession = [this](const QString& name) {
        Session* session = m_workspace->loadedSessions.value(name, nullptr);
        if (session == nullptr || session->isPrivate() || session->hasDeferredFile())
            return;
        if (shouldDeleteSessionFileOnClose(name, session)) {
            SessionStore::removeSessionFile(SessionStore::sessionFilePath(name));
            return;
        }
        if (!sessionHasPersistableContent(session))
            return;

        QJsonObject json;
        session->serialize(json);
        SessionStore::writeSessionJsonToFile(json, SessionStore::sessionFilePath(name));
    };

    cancelPendingSessionSave();
    for (const QString& name : closingNames)
        saveLoadedSession(name);

    const QList<ResultDisplay*> displaysBeforeClose = m_workspace->splitPaneDisplays();
    if (displaysBeforeClose.size() <= 1) {
        Session* replacementSession = createUntitledSession(true);
        const QString replacementName = replacementSession ? replacementSession->name() : QString();
        m_workspace->paneTabs.insert(closingDisplay, replacementName.isEmpty() ? QStringList() : QStringList(replacementName));
        m_workspace->currentTabs.insert(closingDisplay, replacementName);

        for (const QString& name : closingNames) {
            if (name == replacementName)
                continue;
            Session* session = m_workspace->loadedSessions.take(name);
            m_workspace->viewportAnchors.remove(name);
            m_workspace->scrollValues.remove(name);
            delete session;
        }

        if (replacementSession != nullptr)
            activateSession(replacementSession);
        updatePaneLoadedSessionCounts();
        saveSessionLayout(false);
        return;
    }

    const int closingDisplayIndex = displaysBeforeClose.indexOf(closingDisplay);
    ResultDisplay* nextDisplay = nullptr;
    if (closingDisplayIndex >= 0 && closingDisplayIndex + 1 < displaysBeforeClose.size())
        nextDisplay = displaysBeforeClose.at(closingDisplayIndex + 1);
    else if (closingDisplayIndex > 0)
        nextDisplay = displaysBeforeClose.at(closingDisplayIndex - 1);
    else {
        for (ResultDisplay* display : displaysBeforeClose) {
            if (display != closingDisplay) {
                nextDisplay = display;
                break;
            }
        }
    }

    if (nextDisplay == nullptr)
        return;

    Editor* nextEditor = nextDisplay->parentWidget()
        ? nextDisplay->parentWidget()->findChild<Editor*>(QString(), Qt::FindDirectChildrenOnly)
        : nullptr;
    Session* nextSession = m_workspace->loadedSessions.value(m_workspace->currentTabs.value(nextDisplay), nullptr);
    if (nextEditor == nullptr || nextSession == nullptr)
        return;

    m_workspace->currentTabs.remove(closingDisplay);
    m_workspace->paneTabs.remove(closingDisplay);
    QTabBar* closingTabBar = m_workspace->displayTabBar(closingDisplay);
    m_workspace->paneTabBars.remove(closingDisplay);
    if (closingTabBar != nullptr)
        m_workspace->tabBarDisplays.remove(closingTabBar);
    m_workspace->bindActivePane(nextDisplay, nextEditor);

    deletePaneAfterSessionTabDrag(closingPane);
    m_workspace->normalizeSplitContainerTree();

    const auto referencedByRemainingPanes = [this](const QString& name) {
        for (ResultDisplay* display : m_workspace->splitPaneDisplays()) {
            const QStringList names = m_workspace->paneSessionNames(display);
            if (names.contains(name, Qt::CaseInsensitive))
                return true;
        }
        return false;
    };

    activateSession(nextSession);

    for (const QString& name : closingNames) {
        if (referencedByRemainingPanes(name))
            continue;
        Session* session = m_workspace->loadedSessions.take(name);
        m_workspace->viewportAnchors.remove(name);
        m_workspace->scrollValues.remove(name);
        if (session != m_workspace->activeSession)
            delete session;
    }

    updatePaneLoadedSessionCounts();
    updatePaneEditorCursorVisibility();
    saveSessionLayout(false);
}

void MainWindow::deleteCurrentSession()
{
    Session* const deletingSession = m_workspace->activeSession;
    if (deletingSession == nullptr)
        return;
    const QString deletingName = deletingSession->key();

    QMessageBox confirmation(this);
    confirmation.setIcon(QMessageBox::Question);
    confirmation.setWindowTitle(tr("Delete Session"));
    confirmation.setText(tr("Are you sure you want to delete this session?"));
    confirmation.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
    confirmation.setDefaultButton(QMessageBox::No);
    confirmation.setEscapeButton(QMessageBox::No);
    QShortcut deleteSessionEscape(QKeySequence(Qt::Key_Escape), &confirmation);
    connect(&deleteSessionEscape, &QShortcut::activated, &confirmation, &QMessageBox::reject);
    // Closing the dialog can restore focus to another pane.
    if (confirmation.exec() != QMessageBox::Yes
        || m_workspace->loadedSessions.value(deletingName) != deletingSession) {
        return;
    }

    if (!deletingSession->isPrivate()) {
        const QString deletingPath = SessionStore::sessionFilePath(deletingName);
        if (!SessionStore::removeSessionFile(deletingPath)) {
            QMessageBox::warning(this, tr("Delete Session"),
                                 tr("Could not delete session file %1.").arg(deletingPath));
            return;
        }
        for (const QPointer<MainWindow>& window : allMainWindows()) {
            if (window) {
                window->m_workspace->closedSessionTabs.removeIf([&deletingName](const MainWindowWorkspace::ClosedSessionTab& tab) {
                    return tab.name == deletingName;
                });
            }
        }
    }

    if (m_workspace->activeSession == deletingSession) {
        cancelPendingSessionSave();
        m_workspace->activeSession = nullptr;
        m_evaluator = nullptr;
    }
    m_workspace->loadedSessions.remove(deletingName);
    m_workspace->viewportAnchors.remove(deletingName);
    m_workspace->scrollValues.remove(deletingName);

    for (ResultDisplay* display : m_workspace->splitPaneDisplays())
        removeSessionTabFromPane(display, deletingName, m_workspace->paneTabBars.size() > 1);
    updatePaneLoadedSessionCounts();

    delete deletingSession;
    saveSessionLayout(false);
}

void MainWindow::showLoadedSessionsMenu(const QPoint& globalPos)
{
    const QStringList paneNames = m_workspace->paneSessionNames(m_workspace->activeDisplay);
    if (paneNames.isEmpty())
        return;

    QMenu menu(this);
    QStringList names = paneNames;
    names.sort(Qt::CaseInsensitive);
    for (const QString& name : names) {
        QAction* action = menu.addAction(SessionKey::name(name));
        if (SessionKey::isPlot(name))
            action->setIcon(SessionPaneWidgets::plotIcon(menu.palette().color(QPalette::WindowText)));
        action->setCheckable(true);
        action->setChecked(m_workspace->activeSession != nullptr && name == m_workspace->activeSession->key());
        action->setData(name);
    }

    MenuStyle::apply(&menu);
    QAction* selectedAction = menu.exec(globalPos);
    if (selectedAction == nullptr)
        return;

    const QString name = selectedAction->data().toString();
    Session* selectedSession = m_workspace->loadedSessions.value(name, nullptr);
    if (selectedSession == nullptr || selectedSession == m_workspace->activeSession)
        return;

    saveSessionToDefaultPath();

    activateSession(selectedSession);
    saveSessionLayout(false);
}

void MainWindow::clearEditor()
{
    if (auto* input = m_workspace->plotInput()) {
        input->clear();
        input->setFocus();
        return;
    }
    m_workspace->activeEditor->clear();
    if (m_widgets.bitField)
        m_widgets.bitField->clear();
    m_workspace->activeEditor->setFocus();
}

void MainWindow::clearEditorAndBitfield()
{
    clearEditor();
}

void MainWindow::showActiveEditorValueInBitfield()
{
    if (m_widgets.bitField == nullptr || m_workspace->activeEditor == nullptr)
        return;
    if (const Quantity* quantity = m_workspace->activeEditor->liveQuantity())
        m_widgets.bitField->updateBits(*quantity);
    else
        m_widgets.bitField->clear();
}

void MainWindow::copyResultToClipboard()
{
    QClipboard* cb = QApplication::clipboard();
    Quantity q = m_evaluator->getVariable(QLatin1String("ans")).value();
    // The factored form as shown is valid input.
    QString strToCopy = q.factoredForm() ? FactoredFormFormat::text(*q.factoredForm(), m_evaluator)
                                         : NumberFormatter::format(q);
    strToCopy.replace(UnicodeChars::MinusSign, MathDsl::SubOpAl1);
    cb->setText(strToCopy, QClipboard::Clipboard);
}

void MainWindow::decreaseOpacity()
{
    if (windowOpacity() > 0.4)
        setWindowOpacity(windowOpacity() - 0.1);
}

void MainWindow::increaseOpacity()
{
    if (windowOpacity() < 1.0)
        setWindowOpacity(windowOpacity() + 0.1);
}

void MainWindow::deleteVariables()
{
    m_workspace->activeSession->clearVariables();

    if (m_dockLayout->docks.variables)
        m_dockLayout->docks.variables->widget()->updateList();
}

void MainWindow::deleteUserFunctions()
{
    m_workspace->activeSession->clearUserFunctions();

    if (m_dockLayout->docks.userFunctions)
        m_dockLayout->docks.userFunctions->widget()->updateList();
}

void MainWindow::setResultPrecision2Digits()
{
    setResultPrecision(2);
}

void MainWindow::setResultPrecision3Digits()
{
    setResultPrecision(3);
}

void MainWindow::setResultPrecision8Digits()
{
    setResultPrecision(8);
}

void MainWindow::setResultPrecision15Digits()
{
    setResultPrecision(15);
}

void MainWindow::setResultPrecision50Digits()
{
    setResultPrecision(50);
}

void MainWindow::setResultPrecisionAutomatic()
{
    setResultPrecision(-1);
}

void MainWindow::setResultPrecisionCustom()
{
    bool ok = false;
    const int current = (m_settings->resultPrecision >= 0) ? m_settings->resultPrecision : 8;
    const int precision = QInputDialog::getInt(this,
        tr("Custom Precision"),
        tr("Fractional digits:"),
        current,
        0,
        50,
        1,
        &ok);

    if (ok)
        setResultPrecision(precision);

    checkInitialResultPrecision();
}

void MainWindow::showCustomThemeDialog()
{
    showSettingsPage(QStringLiteral("theme"));
}

void MainWindow::applyColorSchemeToAllWindows()
{
    for (const QPointer<MainWindow>& ptr : allMainWindows()) {
        if (MainWindow* window = ptr.data()) {
            window->updateColorSchemeActionState();
            emit window->colorSchemeChanged();
        }
    }
}

void MainWindow::selectEditorExpression()
{
    activateWindow();
    if (auto* input = m_workspace->plotInput()) {
        input->setFocus();
        input->selectAll();
        return;
    }
    m_workspace->activeEditor->selectAll();
    m_workspace->activeEditor->setFocus();
}

void MainWindow::hideStateLabel()
{
    if (m_widgets.state->isVisible() && m_stateShowsCurrentResult) {
        m_currentResultPreviewDismissed = true;
        if (m_workspace->activeEditor != nullptr)
            m_workspace->activeEditor->dismissCurrentAutoCalc();
    }
    m_widgets.state->hide();
}

void MainWindow::hideCurrentResultPreview()
{
    if (m_widgets.state == nullptr
        || !m_widgets.state->isVisible()
        || !m_stateShowsCurrentResult) {
        return;
    }

    hideStateLabel();
}

void MainWindow::handleEditorEscapePressed()
{
    if (m_widgets.state->isVisible()) {
        hideStateLabel();
        return;
    }

    cancelHistoryEntryEdit();
    if (m_settings->escapeClearsEditor
        && (m_workspace->activeEditor->hasFocus() || m_workspace->activeEditor->viewport()->hasFocus())) {
        clearEditor();
    }
}

void MainWindow::wrapSelection()
{
    if (auto* input = m_workspace->plotInput()) {
        input->insert(QLatin1Char('(') + input->selectedText() + QLatin1Char(')'));
        input->setFocus();
        input->cursorBackward(false);
        return;
    }
    m_workspace->activeEditor->wrapSelection();
}

void MainWindow::exportJson()
{
    if (m_workspace->activeSession == nullptr)
        return;

    const QString filters = tr("JSON file (*.json);;Any file (*.*)");
    const QString sessionBaseName = SessionStore::sessionFileBaseName(m_workspace->activeSession->name());
    const QString defaultFileName = SessionStore::sessionFileName(m_workspace->activeSession->name());

    QFileDialog dialog(this, tr("Export session as JSON"), QDir::homePath(), filters);
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix(QStringLiteral("json"));
    dialog.selectFile(defaultFileName);
    QTimer::singleShot(0, &dialog, [sessionBaseName, &dialog]() {
        if (QLineEdit* fileNameEdit = dialog.findChild<QLineEdit*>())
            fileNameEdit->setSelection(0, sessionBaseName.size());
    });

    if (dialog.exec() != QDialog::Accepted)
        return;

    const QStringList selectedFiles = dialog.selectedFiles();
    if (selectedFiles.isEmpty())
        return;

    QString fname = selectedFiles.constFirst();
    if (fname.isEmpty())
        return;

    const bool opened = SessionStore::exportSessionJson(fname, [this]() {
        QJsonObject json;
        m_workspace->captureEditorTextInCurrentSession();
        m_workspace->activeSession->serialize(json);
        return json;
    });
    if (!opened)
        QMessageBox::critical(this, tr("Error"), tr("Can't write to file %1").arg(fname));
}

void MainWindow::showSessionImportDialog()
{
    const QString filters = tr("JSON file (*.json);;Any file (*.*)");
    QFileDialog dialog(this, tr("Import Session"), QDir::homePath(), filters);
    dialog.setAcceptMode(QFileDialog::AcceptOpen);
    dialog.setFileMode(QFileDialog::ExistingFile);
    dialog.setDefaultSuffix(QStringLiteral("json"));

    if (dialog.exec() != QDialog::Accepted)
        return;

    const QStringList selectedFiles = dialog.selectedFiles();
    if (selectedFiles.isEmpty())
        return;

    const QString fname = selectedFiles.constFirst();
    if (fname.isEmpty())
        return;

    const auto file = SessionStore::readSessionFile(fname);
    using ReadError = SessionStore::ReadError;
    QString errorMessage;
    switch (file.error) {
    case ReadError::None:
        break;
    case ReadError::OpenFailed:
        errorMessage = tr("Can't read from file %1").arg(fname);
        break;
    case ReadError::InvalidJson:
        errorMessage = tr("The selected file is not valid JSON: %1").arg(file.detail);
        break;
    case ReadError::NotAnObject:
        errorMessage = tr("The selected file is not a SpeedCrunch session JSON file.");
        break;
    case ReadError::ObsoleteFormat:
        errorMessage = tr("This file uses an obsolete SpeedCrunch session format and cannot be imported.");
        break;
    case ReadError::MissingSchema:
        errorMessage = tr("The selected JSON file is missing the required $schema field.");
        break;
    case ReadError::UnsupportedSchema:
        errorMessage = tr("The selected JSON file uses an unsupported JSON schema: %1").arg(file.detail);
        break;
    case ReadError::MissingId:
        errorMessage = tr("The selected JSON file is missing the SpeedCrunch session schema identifier ($id).");
        break;
    case ReadError::UnsupportedId:
        errorMessage = tr("The selected JSON file uses an unsupported SpeedCrunch session format: %1").arg(file.detail);
        break;
    case ReadError::MissingName:
        errorMessage = tr("The selected JSON file is missing the required session name.");
        break;
    case ReadError::EmptyName:
        errorMessage = tr("The selected JSON file has an empty session name.");
        break;
    }
    if (file.error != ReadError::None) {
        QMessageBox::critical(this, tr("Import Session"), errorMessage);
        return;
    }

    std::unique_ptr<Session> importedSession(new Session());
    if (!importedSession->deSerialize(file.json, false)) {
        QMessageBox::critical(this,
                              tr("Import Session"),
                              tr("The selected JSON file has invalid or incomplete SpeedCrunch session data."));
        return;
    }

    openImportedSession(importedSession.release());
}

void MainWindow::openSessionsFolder()
{
    const bool plot = m_workspace->activeSession && m_workspace->activeSession->isPlot();
    const QString path = plot ? SessionStore::plotsPath() : SessionStore::sessionsPath();
    const QString title = plot ? tr("Open Plots Folder") : tr("Open Sessions Folder");
    if (!QDir().mkpath(path)) {
        QMessageBox::critical(this, title, tr("Could not create the folder %1.").arg(path));
        return;
    }
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
        QMessageBox::critical(this, title, tr("Could not open the folder %1.").arg(path));
}

void MainWindow::applyUserDefinitions()
{
    StartupDiagnostics::Scope timing("Apply global definitions");
    const QString definitionsText = m_settings->startupUserDefinitions.trimmed();
    for (Session* session : m_workspace->loadedSessions) {
        // Hidden sessions apply the definitions when their files are read.
        if (session != nullptr && !session->hasDeferredFile())
            UserDefinitions::importInto(*session, definitionsText, true);
    }

    if (m_evaluator)
        m_evaluator->initializeBuiltInVariables();
    if (m_workspace->activeDisplay != nullptr && m_workspace->activeSession != nullptr)
        m_workspace->activeDisplay->setSession(m_workspace->activeSession);
    if (m_workspace->activeEditor != nullptr && m_workspace->activeSession != nullptr)
        m_workspace->activeEditor->setSession(m_workspace->activeSession);

    emit variablesChanged();
    emit functionsChanged();
    emit unitsChanged();
}

void MainWindow::showUserDefinitionsImportDialog()
{
    showSettingsPage(QStringLiteral("userDefinitions"));
}

void MainWindow::setAlwaysOnTopEnabled(bool b)
{
    m_settings->windowAlwaysOnTop = b;
    if (windowFlags().testFlag(Qt::WindowStaysOnTopHint) == b)
        return;

    // move() uses the outer frame position, not the global client-area origin.
    const bool wasVisible = isVisible();
    const QPoint cur = pos();
    if (b)
        setWindowFlags(windowFlags() | Qt::WindowStaysOnTopHint);
    else
        setWindowFlags(windowFlags() & (~ Qt::WindowStaysOnTopHint));
    move(cur);
    if (wasVisible)
        show();
}

void MainWindow::setAutoAnsEnabled(bool b)
{
    m_settings->autoAns = b;
}

void MainWindow::setAutoCalcEnabled(bool b)
{
    m_settings->autoCalc = b;
    if (m_workspace->activeEditor != nullptr)
        m_workspace->activeEditor->setAutoCalcEnabled(b);
}

void MainWindow::setHistorySizeLimit()
{
    bool ok = false;
    const int current = m_workspace->activeSession->historyLimit();
    const int value = QInputDialog::getInt(
        this,
        tr("History Size Limit"),
        tr("Maximum number of history entries for this session (0 = unlimited):"),
        current,
        0,
        1000000,
        100,
        &ok);

    if (!ok || value == current)
        return;

    m_workspace->activeSession->setHistoryLimit(value);
    m_conditions.autoAns = !m_workspace->activeSession->historyIsEmpty();
    emit historyChanged();
    saveSessionToDefaultPath();
}

void MainWindow::setLeaveLastExpressionEnabled(bool b)
{
    m_settings->leaveLastExpression = b;
}

void MainWindow::setUpDownArrowBehavior(QAction* action)
{
    if (!action)
        return;
    m_settings->upDownArrowBehavior =
        static_cast<Settings::UpDownArrowBehavior>(action->data().toInt());
}

void MainWindow::setWindowPositionSaveEnabled(bool b)
{
    m_settings->windowPositionSave = b;
}

void MainWindow::setOpenPrivateTabOnStartupEnabled(bool enabled)
{
    if (m_settings->openPrivateTabOnStartup == enabled)
        return;
    m_settings->openPrivateTabOnStartup = enabled;
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (!window)
            continue;
        const QSignalBlocker blocker(window->m_controls->actions.settingsOpenPrivateTabOnStartup);
        window->m_controls->actions.settingsOpenPrivateTabOnStartup->setChecked(enabled);
    }
    m_settings->save();
}

void MainWindow::setSubsequentLaunchAction(QAction* action)
{
    if (!action)
        return;
    m_settings->subsequentLaunchAction =
        static_cast<Settings::SubsequentLaunchAction>(action->data().toInt());
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (!window)
            continue;
        for (QAction* choice : window->m_controls->actionGroups.subsequentLaunch->actions()) {
            const QSignalBlocker blocker(choice);
            choice->setChecked(choice->data().toInt() == int(m_settings->subsequentLaunchAction));
        }
    }
    m_settings->save();
}

void MainWindow::setAutoCompletionEnabled(bool b)
{
    m_settings->autoCompletion = b;
    if (m_workspace->activeEditor != nullptr)
        m_workspace->activeEditor->setAutoCompletionEnabled(b);
}

void MainWindow::setAutoCompletionAcceptWithEnterEnabled(bool enabled)
{
    m_settings->autoCompletionAcceptWithEnter = enabled;
    QList<QPointer<MainWindow>> windows = allMainWindows();
    if (!windows.contains(QPointer<MainWindow>(this)))
        windows.append(QPointer<MainWindow>(this));
    for (const QPointer<MainWindow>& window : windows) {
        if (!window)
            continue;
        const QSignalBlocker blocker(window->m_controls->actions.settingsBehaviorAutoCompletionAcceptWithEnter);
        window->m_controls->actions.settingsBehaviorAutoCompletionAcceptWithEnter->setChecked(enabled);
    }
}

void MainWindow::setAutoCompletionBuiltInFunctionsEnabled(bool b)
{
    m_settings->autoCompletionBuiltInFunctions = b;
}

void MainWindow::setAutoCompletionBuiltInVariablesEnabled(bool b)
{
    m_settings->autoCompletionBuiltInVariables = b;
}

void MainWindow::setAutoCompletionBuiltInUnitsEnabled(bool b)
{
    m_settings->autoCompletionBuiltInUnits = b;
}

void MainWindow::setAutoCompletionUserFunctionsEnabled(bool b)
{
    m_settings->autoCompletionUserFunctions = b;
}

void MainWindow::setAutoCompletionUserVariablesEnabled(bool b)
{
    m_settings->autoCompletionUserVariables = b;
}

void MainWindow::setAutoCompletionUserUnitsEnabled(bool b)
{
    m_settings->autoCompletionUserUnits = b;
}

void MainWindow::setBitfieldVisible(bool b)
{
    if (b)
        createBitField();
    else
        deleteBitField();
}

void MainWindow::setSyntaxHighlightingEnabled(bool b)
{
    m_settings->syntaxHighlighting = b;
    emit syntaxHighlightingChanged();
}

void MainWindow::setAutomaticInputAdjustmentsEnabled(bool enabled)
{
    m_settings->automaticInputAdjustments = enabled;
    QList<QPointer<MainWindow>> windows = allMainWindows();
    if (!windows.contains(QPointer<MainWindow>(this)))
        windows.append(QPointer<MainWindow>(this));
    for (const QPointer<MainWindow>& window : windows) {
        if (!window)
            continue;
        const QSignalBlocker blocker(window->m_controls->actions.settingsEditingAutomaticInputAdjustments);
        window->m_controls->actions.settingsEditingAutomaticInputAdjustments->setChecked(enabled);
        for (Editor* editor : window->findChildren<Editor*>())
            editor->refreshInputMode();
        for (ResultDisplay* display : window->findChildren<ResultDisplay*>())
            display->refresh();
    }
}

void MainWindow::setInputDigitGroupingEnabled(bool enabled)
{
    m_settings->inputDigitGrouping = enabled;
    QList<QPointer<MainWindow>> windows = allMainWindows();
    if (!windows.contains(QPointer<MainWindow>(this)))
        windows.append(QPointer<MainWindow>(this));
    for (const QPointer<MainWindow>& window : windows) {
        if (!window)
            continue;
        const QSignalBlocker blocker(window->m_controls->actions.settingsEditingInputDigitGrouping);
        window->m_controls->actions.settingsEditingInputDigitGrouping->setChecked(enabled);
        emit window->syntaxHighlightingChanged();
    }
}

void MainWindow::setCursorBlinkingEnabled(bool enabled)
{
    m_settings->cursorBlinking = enabled;
    QList<QPointer<MainWindow>> windows = allMainWindows();
    if (!windows.contains(QPointer<MainWindow>(this)))
        windows.append(QPointer<MainWindow>(this));
    for (const QPointer<MainWindow>& window : windows) {
        if (!window)
            continue;
        const QSignalBlocker blocker(window->m_controls->actions.settingsEditingCursorBlinking);
        window->m_controls->actions.settingsEditingCursorBlinking->setChecked(enabled);
        for (Editor* editor : window->findChildren<Editor*>())
            editor->setCursorBlinkingEnabled(enabled);
    }
}

void MainWindow::setEscapeClearsEditorEnabled(bool enabled)
{
    m_settings->escapeClearsEditor = enabled;
    QList<QPointer<MainWindow>> windows = allMainWindows();
    if (!windows.contains(QPointer<MainWindow>(this)))
        windows.append(QPointer<MainWindow>(this));
    for (const QPointer<MainWindow>& window : windows) {
        if (!window)
            continue;
        const QSignalBlocker blocker(window->m_controls->actions.settingsEditingEscapeClearsEditor);
        window->m_controls->actions.settingsEditingEscapeClearsEditor->setChecked(enabled);
    }
}

void MainWindow::setDigitGroupingIntegerPartOnlyEnabled(bool b)
{
    m_settings->digitGroupingIntegerPartOnly = b;
    emit historyChanged();
    if (m_workspace->activeEditor != nullptr)
        m_workspace->activeEditor->refreshAutoCalc();
    emit syntaxHighlightingChanged();
}

void MainWindow::setAutoResultToClipboardEnabled(bool b)
{
    m_settings->autoResultToClipboard = b;
}

void MainWindow::setSkipClearSessionConfirmationEnabled(bool enabled)
{
    m_settings->skipClearSessionConfirmation = enabled;
    QList<QPointer<MainWindow>> windows = allMainWindows();
    if (!windows.contains(QPointer<MainWindow>(this)))
        windows.append(QPointer<MainWindow>(this));
    for (const QPointer<MainWindow>& window : windows) {
        if (!window)
            continue;
        const QSignalBlocker blocker(window->m_controls->actions.settingsSkipClearSessionConfirmation);
        window->m_controls->actions.settingsSkipClearSessionConfirmation->setChecked(enabled);
    }
}

void MainWindow::setSimplifyResultExpressionsEnabled(bool b)
{
    m_settings->simplifyResultExpressions = b;
    QList<QPointer<MainWindow>> windows = allMainWindows();
    if (!windows.contains(QPointer<MainWindow>(this)))
        windows.append(QPointer<MainWindow>(this));
    for (const QPointer<MainWindow>& window : windows) {
        if (!window)
            continue;
        const QSignalBlocker blocker(window->m_controls->actions.settingsBehaviorSimplifyResultExpressions);
        window->m_controls->actions.settingsBehaviorSimplifyResultExpressions->setChecked(b);
    }
    refreshLivePreviewsInAllWindows();
}

void MainWindow::setHoverHighlightResultsEnabled(bool b)
{
    m_settings->hoverHighlightResults = b;
    for (ResultDisplay* display : m_workspace->splitPaneDisplays())
        display->setHoverHighlightEnabled(b);
}

inline static QString documentsLocation()
{
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
}

void MainWindow::exportHtml()
{
    exportDocument(m_workspace->activeDisplay, DocumentExport::Html);
}

void MainWindow::exportLatex()
{
    exportDocument(m_workspace->activeDisplay, DocumentExport::Latex);
}

void MainWindow::exportPdf()
{
    exportDocument(m_workspace->activeDisplay, DocumentExport::Pdf);
}

void MainWindow::exportMathMl(const ResultDisplay* display, bool useCurrentTheme)
{
    exportDocument(display, useCurrentTheme ? DocumentExport::MathMlTheme : DocumentExport::MathMlPrint);
}

void MainWindow::exportDocument(const ResultDisplay* display, DocumentExport format)
{
    const Session* session = display ? display->session() : nullptr;
    if (!session)
        return;

    // The PDF typesets the math in STIX Two Math, like the Expression Preview
    // dock. Without that font, the math would look wrong.
    if (format == DocumentExport::Pdf && !MathPreview::hasMathFont()) {
        QMessageBox::critical(this, tr("Error"),
                              tr("PDF export needs the STIX Two Math font. Install it and try again."));
        return;
    }

    const QPointer<const ResultDisplay> source(display);
    const QString sessionBaseName = SessionStore::sessionFileBaseName(session->name());
    QString title = tr("Export session as HTML with MathML");
    QString suffix = QStringLiteral("html");
    QString filter = tr("HTML file (*.html)");
    if (format == DocumentExport::Html) {
        title = tr("Export session as HTML");
    } else if (format == DocumentExport::Latex) {
        title = tr("Export session as LaTeX");
        suffix = QStringLiteral("tex");
        filter = tr("LaTeX file (*.tex)");
    } else if (format == DocumentExport::Pdf) {
        title = tr("Export session as PDF");
        suffix = QStringLiteral("pdf");
        filter = tr("PDF file (*.pdf)");
    }
    QFileDialog dialog(this, title, documentsLocation(), filter);
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix(suffix);
    dialog.selectFile(sessionBaseName + QLatin1Char('.') + suffix);
    QTimer::singleShot(0, &dialog, [sessionBaseName, &dialog]() {
        if (QLineEdit* fileNameEdit = dialog.findChild<QLineEdit*>())
            fileNameEdit->setSelection(0, sessionBaseName.size());
    });

    if (dialog.exec() != QDialog::Accepted || !source || source->session() != session)
        return;

    const QStringList selectedFiles = dialog.selectedFiles();
    if (selectedFiles.isEmpty())
        return;

    const QString fname = selectedFiles.constFirst();
    if (fname.isEmpty())
        return;

    QSaveFile file(fname);
    bool written = file.open(QIODevice::WriteOnly);
    if (written && format == DocumentExport::Pdf) {
        const QPageSize pageSize(PdfExport::paperSize(m_settings->pdfPageSize));
        const QPageLayout::Orientation orientation = m_settings->pdfLandscape ? QPageLayout::Landscape
                                                                              : QPageLayout::Portrait;
        written = source->exportPdf(&file, pageSize, orientation,
                                    PdfExport::resolution(m_settings->pdfResolution));
    } else if (written) {
        QString text;
        if (format == DocumentExport::Html)
            text = source->exportHtml();
        else if (format == DocumentExport::Latex)
            text = source->exportLatex();
        else
            text = source->exportMathMl(format == DocumentExport::MathMlTheme);
        const QByteArray encodedText = text.toUtf8();
        written = file.write(encodedText) == encodedText.size();
    }
    if (!written || !file.commit())
        QMessageBox::critical(this, tr("Error"), tr("Can't write to file %1").arg(fname));
}

void MainWindow::exportPlainText()
{
    if (m_workspace->activeSession == nullptr)
        return;

    const QString sessionBaseName = SessionStore::sessionFileBaseName(m_workspace->activeSession->name());
    QFileDialog dialog(this, tr("Export session as plain text"), documentsLocation(),
                       tr("Text file (*.txt);;Any file (*.*)"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix(QStringLiteral("txt"));
    dialog.selectFile(sessionBaseName + QLatin1String(".txt"));
    QTimer::singleShot(0, &dialog, [sessionBaseName, &dialog]() {
        if (QLineEdit* fileNameEdit = dialog.findChild<QLineEdit*>())
            fileNameEdit->setSelection(0, sessionBaseName.size());
    });

    if (dialog.exec() != QDialog::Accepted)
        return;

    const QStringList selectedFiles = dialog.selectedFiles();
    if (selectedFiles.isEmpty())
        return;

    const QString fname = selectedFiles.constFirst();
    if (fname.isEmpty())
        return;

    QFile file(fname);
    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::critical(this, tr("Error"), tr("Can't write to file %1").arg(fname));
        return;
    }

    QByteArray text;
    QTextStream stream(&text, QIODevice::WriteOnly | QIODevice::Text);
    stream << m_workspace->activeDisplay->document()->toPlainText();
    stream.flush();

    file.write(text);
    file.close();
}

void MainWindow::setWidgetsDirection()
{
    QLocale::Language lang = QLocale().language();
    bool rtlSystem = (lang == QLocale::Hebrew || lang == QLocale::Arabic || lang == QLocale::Persian);

    QString code = m_settings->language;
    bool rtlCustom = (code.contains("he") || code.contains("ar") || code.contains("fa"));

    if ((m_settings->language == "C" && rtlSystem) || rtlCustom)
        qApp->setLayoutDirection(Qt::RightToLeft);
    else
        qApp->setLayoutDirection(Qt::LeftToRight);
}

void MainWindow::showFontDialog()
{
    QFont font = m_workspace->activeDisplay->font();
    if (chooseDisplayFont(this, &font))
        setDisplayFont(font);
}

void MainWindow::setDisplayFont(const QFont& chosenFont)
{
#ifdef Q_OS_WIN
    // The chosen font names its own antialiasing. Follow the system instead.
    const QFont font = FontSmoothing::followingSystem(chosenFont);
#else
    const QFont& font = chosenFont;
#endif
    // New windows read the shared preference. Existing tabs share the editor
    // and result display in their pane, so updating every pane covers them too.
    m_settings->displayFont = font.toString();
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (!window)
            continue;
        for (ResultDisplay* display : window->m_workspace->splitPaneDisplays())
            display->setFont(font);
        for (Editor* editor : window->m_workspace->splitPaneEditors())
            editor->setFont(font);
        if (window->m_widgets.state != nullptr && window->m_widgets.state->isVisible())
            window->layoutStateLabel();
    }
}

void MainWindow::applyStateLabelTheme()
{
    const ToolTipStyleUtils::PopupTheme theme = resultToolTipTheme(generatedSurfaceColors(m_settings));
    QColor foreground = theme.foreground;
    if (!theme.background.isValid()) {
        // The event filter paints the system tooltip panel under the text.
        const QPalette palette = ToolTipStyleUtils::nativeToolTipPalette();
        foreground = palette.color(QPalette::ToolTipText);
        m_widgets.state->setStyleSheet(QString());
        m_widgets.state->setPalette(palette);
        ToolTipStyleUtils::applyNativeToolTipMask(m_widgets.state);
    } else {
        m_widgets.state->clearMask();
        m_widgets.state->setStyleSheet(ToolTipStyleUtils::labelToolTipStyleSheet(
            QStringLiteral("QFrame#EditorStatePopup"),
            theme.background,
            theme.foreground,
            theme.outline,
            theme.cornerRadius));
    }
    QPalette textPalette = m_widgets.stateText->palette();
    textPalette.setColor(QPalette::Text, foreground);
    m_widgets.stateText->setPalette(textPalette);
    m_widgets.stateCloseButton->setStyleSheet(QStringLiteral(R"(
        QPushButton {
            border: none;
            background: transparent;
            color: %1;
            padding: 0;
            margin: 0;
            outline: none;
        }

        QPushButton:hover {
            background: transparent;
            color: %1;
        }

        QPushButton:pressed {
            background: transparent;
            color: %1;
        }
    )").arg(foreground.name()));
}

void MainWindow::showStateLabel(const QString& msg)
{
    showStateLabel(msg, AutoCalcMessageKind::Status);
}

void MainWindow::showStateLabel(const QString& msg, AutoCalcMessageKind kind)
{
    m_stateShowsCurrentResult = kind == AutoCalcMessageKind::CurrentResult;
    if (m_stateShowsCurrentResult)
        m_lastCurrentResultPreviewMessage = msg;
    if (kind == AutoCalcMessageKind::Status) {
        m_stateResultMarkup.clear();
        m_widgets.stateText->setText(msg);
    } else {
        m_stateResultMarkup = msg;
        updateStateResultText();
    }

    applyStateLabelTheme();
    layoutStateLabel();
    m_widgets.state->show();
    m_widgets.state->raise();
}

void MainWindow::updateStateResultText()
{
    QString markup = m_stateResultMarkup;
    if (m_settings->inlineResults)
        markup.replace(QStringLiteral("<br/>"), QStringLiteral(" "));
    m_widgets.stateText->setHtml(markup);
    SyntaxHighlighter::spaceDigitGroups(m_widgets.stateText->document());
}

// Shows the visible live result again with the current display settings.
void MainWindow::refreshStateResult()
{
    if (m_stateResultMarkup.isEmpty() || !m_widgets.state->isVisible())
        return;
    updateStateResultText();
    layoutStateLabel();
}

void MainWindow::layoutStateLabel()
{
    Editor* positionEditor = m_workspace->activeEditor;
    if (positionEditor == nullptr || positionEditor->window() != this)
        positionEditor = windowFocus().activeEditor;
    if (positionEditor == nullptr)
        return;

    const int horizontalMargin = m_settings->editorDisplayStyle == Settings::EditorDisplayClassic
        ? UiConfig::ClassicTextInset : UiConfig::ResultTooltipStartMargin;
    const QPoint anchor = positionEditor->mapTo(this, QPoint(horizontalMargin, 0));
    const int paneTop = positionEditor->parentWidget()->mapTo(this, QPoint()).y();
    const int leftPadding = 6;
    const int verticalPadding = 3;
    const int closeButtonSize = qMax(14, m_widgets.stateCloseButton->fontMetrics().height());
    const int closeButtonRightPadding = 2;
    const int closeButtonReservedWidth = closeButtonSize + closeButtonRightPadding + 2;

    // Measure the text before wrapping, then cap it at the pane's width.
    QTextEdit* text = m_widgets.stateText;
    text->setFont(positionEditor->font());
    // Keep scrollbar changes from resizing the viewport during measurement.
    text->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QTextDocument* document = text->document();
    document->setTextWidth(-1);
    const int availableWidth = positionEditor->width() - 2 * horizontalMargin;
    const int maxTextWidth = qMax(1, availableWidth - leftPadding - closeButtonReservedWidth);
    const int textWidth = qBound(1, qCeil(document->idealWidth()), maxTextWidth);
    document->setTextWidth(textWidth);
    const int maxTextHeight = qMax(closeButtonSize, anchor.y() - paneTop - 2 * verticalPadding);
    const int naturalHeight = qCeil(document->size().height());
    const int textHeight = qBound(closeButtonSize, naturalHeight, maxTextHeight);
    const int width = leftPadding + textWidth + closeButtonReservedWidth;
    const int height = textHeight + 2 * verticalPadding;

    m_widgets.state->setGeometry(anchor.x(), anchor.y() - height, width, height);
    text->setGeometry(leftPadding, verticalPadding, textWidth, textHeight);
    if (naturalHeight > maxTextHeight)
        text->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    m_widgets.stateCloseButton->setFixedSize(closeButtonSize, closeButtonSize);
    m_widgets.stateCloseButton->move(width - closeButtonSize - closeButtonRightPadding, 1);
}

void MainWindow::handleAutoCalcMessageAvailable(const QString& message, AutoCalcMessageKind kind)
{
    if (windowFocus().pendingDockFocusTarget != nullptr)
        return;
    if (Editor* editor = qobject_cast<Editor*>(sender()); editor != nullptr && editor != m_workspace->activeEditor)
        return;
    const bool isCurrentResult = kind == AutoCalcMessageKind::CurrentResult;
    if (isCurrentResult
        && !m_widgets.state->isVisible()
        && message == m_lastCurrentResultPreviewMessage) {
        return;
    }
    if (m_currentResultPreviewDismissed && isCurrentResult)
        return;
    showStateLabel(message, kind);
}

void MainWindow::handleAutoCalcQuantityAvailable(const Quantity& quantity)
{
    if (Editor* editor = qobject_cast<Editor*>(sender()); editor != nullptr && editor != m_workspace->activeEditor)
        return;
    if (m_widgets.bitField && m_dockLayout->docks.bitField && !m_dockLayout->docks.bitField->isHidden())
        m_widgets.bitField->updateBits(quantity);
}

void MainWindow::setFullScreenEnabled(bool b)
{
    m_settings->windowOnfullScreen = b;
    b ? showFullScreen() : showNormal();
}

bool MainWindow::event(QEvent* e)
{
    if (e != nullptr && e->type() == QEvent::WinIdChange && StartupDiagnostics::isRecording())
        m_nativeWindowCreatedNs = StartupDiagnostics::now();
    if (e != nullptr && e->type() == QEvent::Show && StartupDiagnostics::isRecording())
        m_showEventNs = StartupDiagnostics::now();
    if (e != nullptr && m_dockLayout->restoreTimer != nullptr && m_dockLayout->restoreTimer->isActive()) {
        if (e->type() == QEvent::Show)
            m_dockLayout->restoreDeadline = QDeadlineTimer(3000);
        // Dragging a dock separator replaces the restored sizes.
        else if (e->type() == QEvent::MouseButtonPress)
            m_dockLayout->stopKeepingRestoredDockLayout();
    }
    if (e != nullptr && m_settings != nullptr
        && m_settings->statusBarAppearance == Settings::StatusBarAppearanceSystem
        && (e->type() == QEvent::ApplicationPaletteChange || e->type() == QEvent::ThemeChange
            || e->type() == QEvent::StyleChange)
        && !property("speedcrunchStatusBarRefreshPending").toBool()) {
        setProperty("speedcrunchStatusBarRefreshPending", true);
        QTimer::singleShot(0, this, [this]() {
            MainWindowControls::applyStatusBarAppearance(findChild<QStatusBar*>(QString(), Qt::FindDirectChildrenOnly),
                                     generatedSurfaceColors(m_settings));
            updateStatusBarSectionVisibility();
            setProperty("speedcrunchStatusBarRefreshPending", false);
        });
    }
    if (e != nullptr && m_settings != nullptr && !m_initializingUi
        && m_settings->toolTipAppearance == Settings::ToolTipAppearanceSystem
        && (e->type() == QEvent::ApplicationPaletteChange || e->type() == QEvent::ThemeChange)
        && !property("speedcrunchToolTipRefreshPending").toBool()) {
        setProperty("speedcrunchToolTipRefreshPending", true);
        QTimer::singleShot(0, this, [this]() {
            applyToolTipAppearance();
            setProperty("speedcrunchToolTipRefreshPending", false);
        });
    }
    if (e != nullptr && !m_dockLayout->allDocks.isEmpty()
        && m_settings->dockAppearance == Settings::DockAppearanceSystem
        && (e->type() == QEvent::ApplicationPaletteChange || e->type() == QEvent::ThemeChange
            || e->type() == QEvent::StyleChange)) {
        scheduleDockAppearanceRefresh(true);
    }
    if (e != nullptr) {
        const bool updateDockSeparators =
            e->type() == QEvent::Enter
            || e->type() == QEvent::Leave
            || e->type() == QEvent::HoverEnter
            || e->type() == QEvent::HoverMove
            || e->type() == QEvent::HoverLeave
            || e->type() == QEvent::MouseButtonPress
            || e->type() == QEvent::MouseButtonRelease
            || e->type() == QEvent::MouseMove;
        if (updateDockSeparators && !m_dockLayout->allDocks.isEmpty())
            update();

        const bool splitCursor = cursor().shape() == Qt::SplitHCursor
            || cursor().shape() == Qt::SplitVCursor;
        if (splitCursor && e->type() == QEvent::MouseButtonPress) {
            const QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(e);
            if (mouseEvent->button() == Qt::LeftButton)
                hideCurrentResultPreview();
        } else if (splitCursor && e->type() == QEvent::MouseMove) {
            const QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(e);
            if (mouseEvent->buttons() & Qt::LeftButton)
                hideCurrentResultPreview();
        }
    }

    if (e != nullptr
        && (e->type() == QEvent::KeyPress || e->type() == QEvent::ShortcutOverride)) {
        QKeyEvent* keyEvent = static_cast<QKeyEvent*>(e);
        if (e->type() == QEvent::KeyPress
            && (matchesKeyBinding(QStringLiteral("navigationNextFocus"), keyEvent)
                || matchesKeyBinding(QStringLiteral("navigationPreviousFocus"), keyEvent))
            && qApp->activeModalWidget() == nullptr
            && qApp->activePopupWidget() == nullptr) {
            if (matchesKeyBinding(QStringLiteral("navigationPreviousFocus"), keyEvent))
                cycleFocusBackward();
            else
                cycleFocusForward();
            keyEvent->accept();
            return true;
        }
        if (keyEvent->key() == Qt::Key_Escape
            && m_widgets.state != nullptr
            && m_widgets.state->isVisible()
            && m_stateShowsCurrentResult) {
            m_currentResultPreviewDismissed = true;
            if (m_workspace->activeEditor != nullptr)
                m_workspace->activeEditor->dismissCurrentAutoCalc();
        }
    }

    if (e != nullptr && e->type() == QEvent::WindowDeactivate) {
        QWidget* focusWidget = windowFocus().lastFocusInActiveWindow;
        if (focusWidget == nullptr)
            focusWidget = QApplication::focusWidget();
        windowFocus().focusBeforeDeactivate =
            focusWidget != nullptr && focusWidget->window() == this
            ? focusWidget
            : m_workspace->activeEditor;
        windowFocus().editorBeforeDeactivate = m_workspace->activeEditor;
    }

    if (e != nullptr && e->type() == QEvent::WindowActivate) {
        lastActiveMainWindow() = this;
        retargetSettingsDialog();
        // Restore the exact widget that had focus before the app lost focus.
        // On macOS the toolkit may later replay passive editor FocusIn events
        // in widget order, and the replay can otherwise promote the last pane.
        QPointer<QWidget> focusWidget(windowFocus().focusBeforeDeactivate);
        if (focusWidget != nullptr && focusWidget->window() != this)
            focusWidget = nullptr;
        QPointer<Editor> activeEditor(qobject_cast<Editor*>(focusWidget.data()));
        if (activeEditor == nullptr && focusWidget != nullptr)
            activeEditor = qobject_cast<Editor*>(focusWidget->parentWidget());
        if (activeEditor != nullptr && activeEditor->window() != this)
            activeEditor = nullptr;
        if (activeEditor == nullptr) {
            QPointer<Editor> previousEditor(windowFocus().editorBeforeDeactivate);
            if (previousEditor != nullptr && previousEditor->window() == this)
                activeEditor = previousEditor;
        }
        if (activeEditor == nullptr)
            activeEditor = m_workspace->activeEditor;
        windowFocus().focusBeforeDeactivate = nullptr;
        windowFocus().editorBeforeDeactivate = nullptr;
        windowFocus().pendingActivationEditor = activeEditor;
        windowFocus().pendingActivationFocus = focusWidget;
        const int restoreGeneration = ++windowFocus().activationGeneration;
        const auto restoreWindowFocus = [this, activeEditor, focusWidget, restoreGeneration]() {
            if (activeEditor == nullptr
                || windowFocus().activationGeneration != restoreGeneration
                || QApplication::activePopupWidget() != nullptr)
                return;
            QWidget* pane = activeEditor->parentWidget();
            ResultDisplay* display = pane
                ? pane->findChild<ResultDisplay*>(QString(), Qt::FindDirectChildrenOnly)
                : nullptr;
            if (display != nullptr)
                m_workspace->setActiveEditorDisplayPane(display, activeEditor);
            if (focusWidget != nullptr
                && focusWidget->window() == this
                && windowFocus().activationGeneration == restoreGeneration) {
                focusWidget->setFocus(Qt::ActiveWindowFocusReason);
            }
        };
        QTimer::singleShot(0, this, restoreWindowFocus);
        QTimer::singleShot(50, this, restoreWindowFocus);
        QTimer::singleShot(150, this, restoreWindowFocus);
        // Some platforms deliver a delayed focus replay after the activation
        // event has returned. Keep one late restore before clearing the guard.
        QTimer::singleShot(300, this, restoreWindowFocus);
        QTimer::singleShot(350, this, [activeEditor, focusWidget, restoreGeneration]() {
            if (windowFocus().activationGeneration == restoreGeneration
                && windowFocus().pendingActivationEditor == activeEditor
                && windowFocus().pendingActivationFocus == focusWidget) {
                windowFocus().pendingActivationEditor = nullptr;
                windowFocus().pendingActivationFocus = nullptr;
            }
        });

        const QString activeName = m_workspace->currentTabs.value(m_workspace->activeDisplay);
        if (!activeName.isEmpty()) {
            if (Session* activeSession = m_workspace->loadedSessions.value(activeName, nullptr))
                activateSession(activeSession);
        } else if (m_workspace->activeSession != nullptr) {
            m_evaluator = m_workspace->activeSession->evaluator();
            m_evaluator->initializeBuiltInVariables();
        }

        {
            const QScopedValueRollback notifying(m_notifyingSessionActivation, true);
            applyStatusBarSelectionState();
        }
        syncViewMenuActionState();
    }

    return QMainWindow::event(e);
}

bool MainWindow::eventFilter(QObject* o, QEvent* e)
{
    m_dockLayout->beforeWindowResize(o, e);
    if (m_controls->filterConfiguredShortcut(o, e))
        return true;
    if (o == m_widgets.state && e != nullptr && m_settings != nullptr
        && m_settings->toolTipAppearance == Settings::ToolTipAppearanceSystem) {
        // Draw the system tooltip panel behind the preview text.
        if (e->type() == QEvent::Paint)
            ToolTipStyleUtils::paintNativeToolTipPanel(m_widgets.state);
        else if (e->type() == QEvent::Resize)
            ToolTipStyleUtils::applyNativeToolTipMask(m_widgets.state);
    }

    if (o == qApp && e != nullptr && e->type() == QEvent::Quit
        && primaryMainWindow() == this) {
        // QApplication closes top-level windows in an unspecified order.
        // Save all windows before floating docks receive Close and hide.
        qApp->setProperty("speedcrunchShutdownInProgress", true);
        persistSessionAndSettingsForShutdown();
    }

    if (m_workspace->filterFocusNavigation(o, e))
        return true;
    if (m_workspace->filterSplitterEvent(o, e))
        return QMainWindow::eventFilter(o, e);

    if (const auto result = DockAppearance::filterChromeEvent(o, e))
        return *result || QMainWindow::eventFilter(o, e);
    if (const auto result = m_workspace->filterInput(o, e))
        return *result || QMainWindow::eventFilter(o, e);

    if (m_widgets.state != nullptr && e->type() == QEvent::MouseButtonPress
        && (o == m_widgets.state || o == m_widgets.stateText->viewport())) {
        QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(e);
        if (mouseEvent->button() == Qt::LeftButton) {
            hideStateLabel();
            return true;
        }
    }

    if (m_controls->filterStatusControl(o, e))
        return true;
    if (const auto result = m_dockLayout->filterDockClose(o, e))
        return *result;

    return QMainWindow::eventFilter(o, e);
}

void MainWindow::deleteKeypad(bool deferredDeletion)
{
    if (!m_widgets.keypad)
        return;

    disconnect(m_widgets.keypad);
    if (deferredDeletion)
        m_widgets.keypad->deleteLater();
    else
        delete m_widgets.keypad;
    m_widgets.keypad = 0;

    if (m_widgets.keypadContainer) {
        m_layouts.root->removeWidget(m_widgets.keypadContainer);
        if (deferredDeletion)
            m_widgets.keypadContainer->deleteLater();
        else
            delete m_widgets.keypadContainer;
        m_widgets.keypadContainer = 0;
    } else {
        m_layouts.root->removeItem(m_layouts.keypad);
        if (deferredDeletion)
            m_layouts.keypad->deleteLater();
        else
            delete m_layouts.keypad;
    }
    m_layouts.keypad = 0;
}

void MainWindow::deleteBitField()
{
    if (!m_dockLayout->docks.bitField)
        return;

    deleteDock(m_dockLayout->docks.bitField);
    m_controls->actions.viewBitfield->setChecked(false);
    m_settings->bitfieldVisible = false;
}

void MainWindow::setKeypadVisible(bool b)
{
    if (b && !m_widgets.keypad)
        createKeypad();
    else if (!b && m_widgets.keypad)
        deleteKeypad();
}

void MainWindow::setKeypadMode(QAction* action)
{
    if (!action)
        return;

    const Settings::KeypadMode mode = static_cast<Settings::KeypadMode>(action->data().toInt());
    if (m_keypadMode == mode)
        return;

    const bool wasVisible = isVisibleKeypadMode(m_keypadMode);
    const bool nowVisible = isVisibleKeypadMode(mode);
    m_keypadMode = mode;
    m_settings->keypadMode = mode;
    updateKeypadModeActionState();

    if (wasVisible && nowVisible) {
        deleteKeypad();
        createKeypad();
        return;
    }

    setKeypadVisible(nowVisible);
}

void MainWindow::setKeypadZoom(QAction* action)
{
    if (!action)
        return;

    const int zoomPercent = action->data().toInt();
    if (zoomPercent != 50 && zoomPercent != 75
            && zoomPercent != 100 && zoomPercent != 150
            && zoomPercent != 200)
        return;
    if (m_keypadZoomPercent == zoomPercent)
        return;

    m_keypadZoomPercent = zoomPercent;
    m_settings->keypadZoomPercent = zoomPercent;
    if (m_widgets.keypad) {
        deleteKeypad();
        createKeypad();
    }
}

void MainWindow::editCustomKeypad()
{
    showSettingsPage(QStringLiteral("keypad"));
}

void MainWindow::applyCustomKeypad(const Settings::CustomKeypad& keypad)
{
    m_settings->customKeypad = keypad;
    // All windows share the custom keypad.
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (window == nullptr || window == this || window->m_keypadMode != Settings::KeypadModeCustom
                || !window->m_widgets.keypad) {
            continue;
        }
        window->m_dockLayout->keepWindowSize(MainWindowDockLayout::KeptWindowSize::UndoOlderSizes);
        window->deleteKeypad();
        window->createKeypad();
    }
    m_dockLayout->keepWindowSize(MainWindowDockLayout::KeptWindowSize::UndoOlderSizes);
    if (m_keypadMode == Settings::KeypadModeCustom) {
        deleteKeypad();
        createKeypad();
    } else {
        setKeypadMode(m_controls->actions.viewKeypadCustom);
    }
    syncViewMenuActionState();
}

void MainWindow::setResultFormatBinary()
{
    setResultFormat('b');
    setStatusBarText();
}

void MainWindow::setResultFormatCartesian()
{
    if (m_settings->resultComplexForm == ComplexForm::Rectangular)
        return;

    m_settings->complexNumbers = true;
    m_settings->secondaryComplexNumbers = true;
    m_settings->tertiaryComplexNumbers = true;
    m_settings->quaternaryComplexNumbers = true;
    m_settings->quinaryComplexNumbers = true;
    m_settings->resultComplexForm = ComplexForm::Rectangular;
    m_settings->secondaryResultComplexForm = ComplexForm::Rectangular;
    m_settings->tertiaryResultComplexForm = ComplexForm::Rectangular;
    m_settings->quaternaryResultComplexForm = ComplexForm::Rectangular;
    m_settings->quinaryResultComplexForm = ComplexForm::Rectangular;
    DMath::complexMode = true;
    setStatusBarText();
    emit resultFormatChanged();
}

void MainWindow::setResultFormatEngineering()
{
    setResultFormat('n');
    setStatusBarText();
}

void MainWindow::setResultFormatFixed()
{
    setResultFormat('f');
    setStatusBarText();
}
void MainWindow::setResultFormatGeneral()
{
    setResultFormat('g');
    setStatusBarText();
}

void MainWindow::setResultFormatHexadecimal()
{
    setResultFormat('h');
    setStatusBarText();
}

void MainWindow::setImaginaryUnitI()
{
    if (m_settings->imaginaryUnit == 'i')
        return;

    m_settings->complexNumbers = true;
    DMath::complexMode = true;
    m_settings->imaginaryUnit = 'i';
    CMath::setImaginaryUnitSymbol(QLatin1Char('i'));
    m_evaluator->initializeBuiltInVariables();
    setStatusBarText();
    emit complexNumbersChanged();
    emit resultFormatChanged();
}

void MainWindow::setImaginaryUnitJ()
{
    if (m_settings->imaginaryUnit == 'j')
        return;

    m_settings->complexNumbers = true;
    DMath::complexMode = true;
    m_settings->imaginaryUnit = 'j';
    CMath::setImaginaryUnitSymbol(QLatin1Char('j'));
    m_evaluator->initializeBuiltInVariables();
    setStatusBarText();
    emit complexNumbersChanged();
    emit resultFormatChanged();
}

void MainWindow::setResultFormatOctal()
{
    setResultFormat('o');
    setStatusBarText();
}

void MainWindow::setResultFormatPolar()
{
    if (m_settings->resultComplexForm == ComplexForm::Exponential)
        return;

    m_settings->complexNumbers = true;
    m_settings->secondaryComplexNumbers = true;
    m_settings->tertiaryComplexNumbers = true;
    m_settings->quaternaryComplexNumbers = true;
    m_settings->quinaryComplexNumbers = true;
    m_settings->resultComplexForm = ComplexForm::Exponential;
    m_settings->secondaryResultComplexForm = ComplexForm::Exponential;
    m_settings->tertiaryResultComplexForm = ComplexForm::Exponential;
    m_settings->quaternaryResultComplexForm = ComplexForm::Exponential;
    m_settings->quinaryResultComplexForm = ComplexForm::Exponential;
    DMath::complexMode = true;
    setStatusBarText();
    emit resultFormatChanged();
}

void MainWindow::setResultFormatTrigonometric()
{
    if (m_settings->resultComplexForm == ComplexForm::Trigonometric)
        return;

    m_settings->complexNumbers = true;
    m_settings->secondaryComplexNumbers = true;
    m_settings->tertiaryComplexNumbers = true;
    m_settings->quaternaryComplexNumbers = true;
    m_settings->quinaryComplexNumbers = true;
    m_settings->resultComplexForm = ComplexForm::Trigonometric;
    m_settings->secondaryResultComplexForm = ComplexForm::Trigonometric;
    m_settings->tertiaryResultComplexForm = ComplexForm::Trigonometric;
    m_settings->quaternaryResultComplexForm = ComplexForm::Trigonometric;
    m_settings->quinaryResultComplexForm = ComplexForm::Trigonometric;
    DMath::complexMode = true;
    setStatusBarText();
    emit resultFormatChanged();
}

void MainWindow::setResultFormatCis()
{
    if (m_settings->resultComplexForm == ComplexForm::Cis)
        return;

    m_settings->complexNumbers = true;
    m_settings->secondaryComplexNumbers = true;
    m_settings->tertiaryComplexNumbers = true;
    m_settings->quaternaryComplexNumbers = true;
    m_settings->quinaryComplexNumbers = true;
    m_settings->resultComplexForm = ComplexForm::Cis;
    m_settings->secondaryResultComplexForm = ComplexForm::Cis;
    m_settings->tertiaryResultComplexForm = ComplexForm::Cis;
    m_settings->quaternaryResultComplexForm = ComplexForm::Cis;
    m_settings->quinaryResultComplexForm = ComplexForm::Cis;
    DMath::complexMode = true;
    setStatusBarText();
    emit resultFormatChanged();
}

void MainWindow::setResultFormatPolarAngle()
{
    if (m_settings->resultComplexForm == ComplexForm::Phasor)
        return;

    m_settings->complexNumbers = true;
    m_settings->secondaryComplexNumbers = true;
    m_settings->tertiaryComplexNumbers = true;
    m_settings->quaternaryComplexNumbers = true;
    m_settings->quinaryComplexNumbers = true;
    m_settings->resultComplexForm = ComplexForm::Phasor;
    m_settings->secondaryResultComplexForm = ComplexForm::Phasor;
    m_settings->tertiaryResultComplexForm = ComplexForm::Phasor;
    m_settings->quaternaryResultComplexForm = ComplexForm::Phasor;
    m_settings->quinaryResultComplexForm = ComplexForm::Phasor;
    DMath::complexMode = true;
    setStatusBarText();
    emit resultFormatChanged();
}

void MainWindow::setResultFormatScientific()
{
    setResultFormat('e');
    setStatusBarText();
}

void MainWindow::setResultFormatRational()
{
    setResultFormat('r');
    setStatusBarText();
}

void MainWindow::setResultFormatSexagesimal()
{
    setResultFormat('s');
    setStatusBarText();
}

void MainWindow::insertConstantIntoEditor(const QString& c)
{
    if (c.isEmpty())
        return;

    // Insertion takes precedence over focus recovery from the dock click.
    windowFocus().setPendingDockFocusTarget(nullptr);
    windowFocus().setPendingDockTextInputFocusTarget(nullptr);
    QString s = c;
    s.replace(MathDsl::DotSep, m_settings->radixCharacter());
    insertTextIntoEditor(s);
}

void MainWindow::insertHistoryExpressionIntoEditor(const QString& text)
{
    const QString prefix = m_workspace->activeEditor->text().left(m_workspace->activeEditor->textCursor().selectionStart());
    insertTextIntoEditor(prefix.contains(MathDsl::CommentSep)
        ? text : Editor::historyExpressionForInput(text));
}

void MainWindow::insertTextIntoEditor(const QString& s)
{
    if (s.isEmpty())
        return;
    if (auto* input = m_workspace->plotInput()) {
        windowFocus().setPendingDockFocusTarget(nullptr);
        windowFocus().setPendingDockTextInputFocusTarget(nullptr);
        input->insert(s);
        if (!isActiveWindow())
            activateWindow();
        input->setFocus();
        return;
    }

    const QString prefix = m_workspace->activeEditor->text().left(m_workspace->activeEditor->textCursor().selectionStart());
    const QString normalized = !m_settings->automaticInputAdjustments || prefix.contains(MathDsl::CommentSep)
        ? s : EditorUtils::normalizeExpressionOperatorsForEditorInput(s);
    const bool atExpressionStart = [&]() {
        const QString text = m_workspace->activeEditor->text();
        int i = m_workspace->activeEditor->textCursor().position() - 1;
        while (i >= 0 && text.at(i).isSpace())
            --i;
        return i < 0;
    }();
    if (m_settings->automaticInputAdjustments && atExpressionStart && !normalized.isEmpty()) {
        int firstNonSpace = 0;
        while (firstNonSpace < normalized.size() && normalized.at(firstNonSpace).isSpace())
            ++firstNonSpace;

        if (firstNonSpace < normalized.size()) {
            const QChar leadingChar = normalized.at(firstNonSpace);
            if (!EditorUtils::isAllowedLeadingCharAtExpressionStart(leadingChar, m_settings->autoAns))
                return;
        }
    }

    bool shouldAutoComplete = m_workspace->activeEditor->isAutoCompletionEnabled();
    m_workspace->activeEditor->setAutoCompletionEnabled(false);
    m_workspace->activeEditor->insert(normalized);
    m_workspace->activeEditor->setAutoCompletionEnabled(shouldAutoComplete);

    if (!isActiveWindow())
        activateWindow();
    m_workspace->activeEditor->setFocus();
}

void MainWindow::insertFunctionIntoEditor(const QString& f)
{
    if (f.isEmpty())
        return;

    const QString functionCall = f + QStringLiteral("()");
    if (auto* input = m_workspace->plotInput()) {
        insertTextIntoEditor(functionCall);
        input->cursorBackward(false);
        return;
    }
    const bool keepAsciiFunctionName =
        (f.compare(QStringLiteral("sqrt"), Qt::CaseInsensitive) == 0
         || f.compare(QStringLiteral("sum"), Qt::CaseInsensitive) == 0
         || f.compare(QStringLiteral("prod"), Qt::CaseInsensitive) == 0);
    if (keepAsciiFunctionName) {
        bool shouldAutoComplete = m_workspace->activeEditor->isAutoCompletionEnabled();
        m_workspace->activeEditor->setAutoCompletionEnabled(false);
        m_workspace->activeEditor->insertPlainText(functionCall);
        m_workspace->activeEditor->setAutoCompletionEnabled(shouldAutoComplete);

        if (!isActiveWindow())
            activateWindow();
        m_workspace->activeEditor->setFocus();
    } else {
        insertTextIntoEditor(functionCall);
    }

    QTextCursor cursor = m_workspace->activeEditor->textCursor();
    cursor.movePosition(QTextCursor::PreviousCharacter);
    m_workspace->activeEditor->setTextCursor(cursor);
}

void MainWindow::handleKeypadButtonPress(Keypad::Button b)
{
    const auto typeWithRules = [this](const QString& s) {
        QWidget* input = m_workspace->plotInput();
        if (!input)
            input = m_workspace->activeEditor;
        typeTextThroughEditorInputRules(input, s);
        if (!isActiveWindow())
            activateWindow();
        input->setFocus();
    };

    switch (b) {
    case Keypad::Key0: typeWithRules("0"); break;
    case Keypad::Key1: typeWithRules("1"); break;
    case Keypad::Key2: typeWithRules("2"); break;
    case Keypad::Key3: typeWithRules("3"); break;
    case Keypad::Key4: typeWithRules("4"); break;
    case Keypad::Key5: typeWithRules("5"); break;
    case Keypad::Key6: typeWithRules("6"); break;
    case Keypad::Key7: typeWithRules("7"); break;
    case Keypad::Key8: typeWithRules("8"); break;
    case Keypad::Key9: typeWithRules("9"); break;

    case Keypad::KeyPlus: typeWithRules("+"); break;
    case Keypad::KeyMinus: typeWithRules("−"); break;
    case Keypad::KeyTimes: typeWithRules(QString(MathDsl::MulCrossOp)); break;
    case Keypad::KeyDivide: typeWithRules("÷"); break;

    case Keypad::KeyEE: insertTextIntoEditor("e"); break;
    case Keypad::KeyLeftPar: typeWithRules("("); break;
    case Keypad::KeyRightPar: typeWithRules(")"); break;
    case Keypad::KeyRaise: typeWithRules("^"); break;
    case Keypad::KeyBackspace: {
        if (auto* input = m_workspace->plotInput()) {
            input->backspace();
            input->setFocus();
            return;
        }
        m_workspace->activeEditor->doBackspace();
        if (!isActiveWindow())
            activateWindow();
        m_workspace->activeEditor->setFocus();
        break;
    }
    case Keypad::KeyPercent: typeWithRules("%"); break;
    case Keypad::KeyFactorial: typeWithRules("!"); break;

    case Keypad::KeySquare: typeWithRules("^2"); break;
    case Keypad::KeyArgumentSeparator: typeWithRules(";"); break;
    case Keypad::KeyPi: insertTextIntoEditor("pi"); break;
    case Keypad::KeyAns:
        if (!m_workspace->plotInput())
            insertTextIntoEditor("ans");
        break;

    case Keypad::KeySqrt: insertTextIntoEditor("sqrt("); break;
    case Keypad::KeyRoot: insertTextIntoEditor("root("); break;
    case Keypad::KeyLog10: insertTextIntoEditor("log10("); break;
    case Keypad::KeyMod: insertTextIntoEditor("mod("); break;
    case Keypad::KeyLn: insertTextIntoEditor("ln("); break;
    case Keypad::KeyExp:insertTextIntoEditor("exp("); break;
    case Keypad::KeySin: insertTextIntoEditor("sin("); break;
    case Keypad::KeyCos: insertTextIntoEditor("cos("); break;
    case Keypad::KeyTan: insertTextIntoEditor("tan("); break;
    case Keypad::KeyAcos: insertTextIntoEditor("arccos("); break;
    case Keypad::KeyAtan: insertTextIntoEditor("arctan("); break;
    case Keypad::KeyAsin: insertTextIntoEditor("arcsin("); break;

    case Keypad::KeyRadixChar: typeWithRules(QString(m_settings->radixCharacter())); break;

    case Keypad::KeyClear: clearEditor(); break;
    case Keypad::KeyEquals: evaluateEditorExpression(); break;

    default: break;
    }
}

void MainWindow::handleCustomKeypadButtonPress(int action, const QString& text)
{
    const auto typeWithRules = [this](const QString& s) {
        QWidget* input = m_workspace->plotInput();
        if (!input)
            input = m_workspace->activeEditor;
        typeTextThroughEditorInputRules(input, s);
        if (!isActiveWindow())
            activateWindow();
        input->setFocus();
    };

    switch (static_cast<Settings::CustomKeypadButtonAction>(action)) {
    case Settings::CustomKeypadActionInsertText:
        typeWithRules(text);
        break;
    case Settings::CustomKeypadActionBackspace: {
        if (auto* input = m_workspace->plotInput()) {
            input->backspace();
            input->setFocus();
            return;
        }
        m_workspace->activeEditor->doBackspace();
        if (!isActiveWindow())
            activateWindow();
        m_workspace->activeEditor->setFocus();
        break;
    }
    case Settings::CustomKeypadActionClearExpression:
        clearEditor();
        break;
    case Settings::CustomKeypadActionEvaluateExpression:
        evaluateEditorExpression();
        break;
    default:
        break;
    }
}

#ifdef SPEEDCRUNCH_ENABLE_UPDATE_CHECKS
void MainWindow::checkForUpdates()
{
    if (!m_versionCheck)
        return;
    m_versionCheck->checkForUpdateNow();
}
#endif

void MainWindow::openFeedbackURL()
{
    QDesktopServices::openUrl(QUrl(QString::fromLatin1(kFeedbackUrl)));
}

void MainWindow::openSourceURL()
{
    QDesktopServices::openUrl(QUrl(QString::fromLatin1(kSourceUrl)));
}

void MainWindow::openCommunityURL()
{
    QDesktopServices::openUrl(QUrl(QString::fromLatin1(kCommunityUrl)));
}

void MainWindow::openDonateURL()
{
    QDesktopServices::openUrl(QUrl(QString::fromLatin1(kDonateUrl)));
}

void MainWindow::copy()
{
    if (auto* input = m_workspace->plotInput())
        input->copy();
    else
        m_workspace->copyWidget->copy();
}

void MainWindow::restoreSession(bool restoreHistory) {
    StartupDiagnostics::Scope timing("Migrate history and schedule session restore");
    SessionStore::migrateLegacyHistoryIfNeeded();
    SessionStore::ensureSessionsPath();

    if (restoreSessionLayout(restoreHistory))
        return;

    restoreWindowLayoutState(m_settings->windowState);

    const QString name = m_workspace->activeSession->key();
    const QString filePath = SessionStore::sessionFilePath(name);
    QPointer<MainWindow> windowGuard(this);
    const auto startupTask = StartupDiagnostics::task("Restore single session (async total)");
    SessionStore::startFileWorker([windowGuard, filePath, name, restoreHistory, startupTask]() {
        StartupDiagnostics::Scope timing("Read single session JSON");
        QJsonObject json;
        const bool ok = SessionStore::readValidSessionJson(filePath, &json);
        if (ok && !restoreHistory)
            json.remove(QLatin1String(SessionJsonKeys::History));

        if (!windowGuard)
            return;

        timing.finish();
        QMetaObject::invokeMethod(windowGuard.data(), [windowGuard, ok, json, name, filePath,
                                                       restoreHistory, startupTask]() {
            StartupDiagnostics::Scope timing("Apply restored single session");
            if (!windowGuard)
                return;
            MainWindow* window = windowGuard.data();
            auto restored = ok ? std::make_unique<Session>() : nullptr;
            if (!restored || !restored->deSerialize(json, false)) {
                if (SessionStore::sessionFileExists(filePath)) {
                    window->renameLoadedSession(window->m_workspace->activeSession,
                                                window->firstAvailableUntitledSessionNameAcrossWindows());
                }
                window->finishStartupSessionRestore(false);
                return;
            }

            Session* loadedSession = restored.release();
            loadedSession->setName(name);
            Session* oldSession = window->m_workspace->activeSession;
            window->m_workspace->loadedSessions.remove(oldSession ? oldSession->name() : QString());
            window->m_workspace->loadedSessions.insert(name, loadedSession);
            window->activateSession(loadedSession);
            if (oldSession != nullptr)
                delete oldSession;

            // The initial session receives globals before this async load finishes.
            window->applyUserDefinitions();
            window->refreshPaneThemes();
            emit window->historyChanged();
            emit window->variablesChanged();
            emit window->functionsChanged();
            emit window->unitsChanged();
            window->restoreEditorTextFromCurrentSession();
            window->m_conditions.autoAns = restoreHistory && !loadedSession->historyIsEmpty();
            window->finishStartupSessionRestore(true);
        }, Qt::QueuedConnection);
    });
}

void MainWindow::deferSessionFile(Session* session, const QString& filePath, bool restoreHistory)
{
    QPointer<MainWindow> windowGuard(this);
    session->deferFile(filePath, [windowGuard, filePath, restoreHistory](Session& loading) {
        StartupDiagnostics::Scope timing("Read unread session file");
        QJsonObject json;
        const bool read = SessionStore::readValidSessionJson(filePath, &json);
        const QString name = loading.name();
        if (read) {
            if (!restoreHistory)
                json.remove(QLatin1String(SessionJsonKeys::History));
            json.insert(QLatin1String(SessionJsonKeys::Session), name);
        }
        if (!read || !loading.deSerialize(json, false)) {
            // Startup used to leave out tabs whose files cannot be read. Keep
            // the tab empty for now, and never write it over the file.
            if (ApplicationLogging::warningsEnabled)
                qWarning("Could not read session file %s", qPrintable(QDir::toNativeSeparators(filePath)));
            loading.setPrivate(true);
            return;
        }
        loading.setName(name);
        // Global definitions skip sessions until they are read.
        if (windowGuard)
            UserDefinitions::importInto(loading, windowGuard->m_settings->startupUserDefinitions.trimmed(), true);
    });
}

bool MainWindow::restoreSessionLayout(bool restoreHistory)
{
    StartupDiagnostics::Scope timing("Parse saved window layout");
    if (m_settings->sessionLayoutJson.isEmpty())
        return false;

    const QJsonDocument layoutDoc = QJsonDocument::fromJson(m_settings->sessionLayoutJson.toUtf8());
    if (!layoutDoc.isObject())
        return false;

    const QJsonObject layout = layoutDoc.object();
    if (layout.value(QStringLiteral("scheme")).toInt() != 1
            || layout.value(QStringLiteral("kind")).toString() != QLatin1String("session-layout")) {
        return false;
    }

    const QJsonArray windows = layout.value(QStringLiteral("windows")).toArray();
    if (windows.isEmpty())
        return false;

    const QString activeWindowId = layout.value(QStringLiteral("activeWindow")).toString();
    QJsonObject window;
    for (const QJsonValue& value : windows) {
        if (!value.isObject())
            continue;
        const QJsonObject candidate = value.toObject();
        if ((!activeWindowId.isEmpty() && candidate.value(QStringLiteral("id")).toString() == activeWindowId)
                || (activeWindowId.isEmpty() && candidate.value(QStringLiteral("active")).toBool())) {
            window = candidate;
            break;
        }
    }
    if (window.isEmpty() && windows.first().isObject())
        window = windows.first().toObject();
    if (window.isEmpty())
        return false;

    QJsonObject root = window.value(QStringLiteral("root")).toObject();
    // In older layouts even names starting with "plots/" are calculations.
    if (!layout.value(QStringLiteral("qualifiedNames")).toBool()) {
        const auto qualify = [](QJsonObject node, const auto& self) -> QJsonObject {
            node.insert(QStringLiteral("active"), SessionKey::make(node.value(QStringLiteral("active")).toString()));
            QJsonArray tabs;
            for (const auto& value : node.value(QStringLiteral("tabs")).toArray()) {
                auto tab = value.toObject();
                tab.insert(QStringLiteral("name"), SessionKey::make(tab.value(QStringLiteral("name")).toString()));
                tabs.append(tab);
            }
            node.insert(QStringLiteral("tabs"), tabs);
            if (node.contains(QStringLiteral("children"))) {
                QJsonArray children;
                for (const auto& child : node.value(QStringLiteral("children")).toArray())
                    children.append(self(child.toObject(), self));
                node.insert(QStringLiteral("children"), children);
            }
            return node;
        };
        root = qualify(root, qualify);
    }
    const QString rootType = root.value(QStringLiteral("type")).toString();
    if (rootType != QLatin1String("tabs") && rootType != QLatin1String("split"))
        return false;

    QJsonArray tabs = rootType == QLatin1String("tabs")
        ? root.value(QStringLiteral("tabs")).toArray()
        : QJsonArray();
    const auto appendPaneTabs = [&tabs](const QJsonObject& node, const auto& appendPaneTabsRef) -> void {
        const QString type = node.value(QStringLiteral("type")).toString();
        if (type == QLatin1String("pane")) {
            const QJsonArray paneTabs = node.value(QStringLiteral("tabs")).toArray();
            for (const QJsonValue& tabValue : paneTabs)
                tabs.append(tabValue);
            return;
        }
        if (type != QLatin1String("split"))
            return;
        const QJsonArray children = node.value(QStringLiteral("children")).toArray();
        for (const QJsonValue& childValue : children) {
            if (childValue.isObject())
                appendPaneTabsRef(childValue.toObject(), appendPaneTabsRef);
        }
    };
    if (rootType == QLatin1String("split"))
        appendPaneTabs(root, appendPaneTabs);
    if (tabs.isEmpty())
        return false;

    // Window-local chrome is independent of session-file I/O. Restore it now
    // so every window, including the first, has its final UI before it is shown.
    restoreWindowUiState(window);

    QString activeSessionName = SessionStore::normalizedSessionName(root.value(QStringLiteral("active")).toString());
    QList<SessionStore::File> sessionFiles;
    QHash<QString, QJsonObject> tabLayouts;
    QStringList loadNames;

    for (const QJsonValue& value : tabs) {
        if (!value.isObject())
            continue;

        const QJsonObject tab = value.toObject();
        const QString name = SessionStore::normalizedSessionName(tab.value(QStringLiteral("name")).toString());
        if (loadNames.contains(name, Qt::CaseInsensitive))
            continue;
        loadNames.append(name);

        const QString fileName = tab.value(QStringLiteral("file")).toString();
        sessionFiles.append({name, SessionStore::savedSessionFilePath(name, fileName)});
        tabLayouts.insert(name, tab);
    }

    if (sessionFiles.isEmpty())
        return false;

    // Hidden calculations can defer reading their files until first use.
    // Plot tabs only create their widgets and start sampling when shown.
    QStringList shownNames;
    const auto addShownName = [&shownNames, &loadNames](const QString& name) {
        if (loadNames.contains(name, Qt::CaseInsensitive) && !shownNames.contains(name, Qt::CaseInsensitive))
            shownNames.append(name);
    };
    const auto addShownPaneNames = [&addShownName, &loadNames](const QJsonObject& node,
                                                                const auto& addShownPaneNamesRef) -> void {
        const QString type = node.value(QStringLiteral("type")).toString();
        if (type == QLatin1String("split")) {
            for (const QJsonValue& childValue : node.value(QStringLiteral("children")).toArray()) {
                if (childValue.isObject())
                    addShownPaneNamesRef(childValue.toObject(), addShownPaneNamesRef);
            }
            return;
        }
        const QString activeName = SessionStore::normalizedSessionName(node.value(QStringLiteral("active")).toString());
        if (loadNames.contains(activeName, Qt::CaseInsensitive)) {
            addShownName(activeName);
            return;
        }
        for (const QJsonValue& tabValue : node.value(QStringLiteral("tabs")).toArray()) {
            const QString name = SessionStore::normalizedSessionName(tabValue.toObject().value(QStringLiteral("name")).toString());
            if (loadNames.contains(name, Qt::CaseInsensitive)) {
                addShownName(name);
                return;
            }
        }
    };
    addShownPaneNames(root, addShownPaneNames);
    addShownName(activeSessionName);

    QPointer<MainWindow> windowGuard(this);
    const auto startupTask = StartupDiagnostics::task("Restore window sessions (async total)");
    SessionStore::startFileWorker([windowGuard, sessionFiles, tabLayouts, shownNames, activeSessionName,
                                   layout, window, root, tabs, restoreHistory, startupTask]() {
        StartupDiagnostics::Scope timing("Read saved session files (worker total)");
        const auto files = SessionStore::readSessionFiles(sessionFiles, shownNames, restoreHistory);
        QHash<QString, QPair<int, int>> viewportAnchors;
        QHash<QString, int> scrollValues;

        for (const SessionStore::File& spec : sessionFiles) {
            if (!files.json.contains(spec.name) && !files.unread.contains(spec.name))
                continue;
            const QJsonObject scroll = tabLayouts.value(spec.name).value(QStringLiteral("scroll")).toObject();
            const int block = scroll.value(QStringLiteral("block")).toInt(-1);
            const int offset = scroll.value(QStringLiteral("offset")).toInt(0);
            const int scrollValue = scroll.value(QStringLiteral("value")).toInt(-1);
            if (block >= 0)
                viewportAnchors.insert(spec.name, qMakePair(block, offset));
            if (scrollValue >= 0)
                scrollValues.insert(spec.name, scrollValue);
        }

        if (!windowGuard)
            return;

        timing.finish();
        QMetaObject::invokeMethod(windowGuard.data(), [windowGuard, layout, window, root, tabs,
                                                       activeSessionName, restoreHistory,
                                                       files, viewportAnchors,
                                                       scrollValues, startupTask]() mutable {
            StartupDiagnostics::Scope timing("Apply restored window sessions (total)");
            if (!windowGuard)
                return;
            windowGuard->finishRestoreSessionLayout(layout, window, root, tabs, activeSessionName,
                                                    restoreHistory, files.json, files.unread,
                                                    viewportAnchors, scrollValues);
        }, Qt::QueuedConnection);
    });
    return true;
}

void MainWindow::finishRestoreSessionLayout(const QJsonObject& layout,
                                            const QJsonObject& window,
                                            const QJsonObject& root,
                                            const QJsonArray& tabs,
                                            const QString& activeSessionName,
                                            bool restoreHistory,
                                            QHash<QString, QJsonObject> sessionJsons,
                                            QHash<QString, QString> unreadSessionFiles,
                                            QHash<QString, QPair<int, int>> viewportAnchors,
                                            QHash<QString, int> scrollValues)
{
    StartupDiagnostics::AppearanceContext context("Restore session panes");
    StartupDiagnostics::Scope timing("Deserialize saved sessions (total)");
    const QJsonArray windows = layout.value(QStringLiteral("windows")).toArray();
    const QString rootType = root.value(QStringLiteral("type")).toString();

    QHash<QString, Session*> restoredSessions;
    for (auto it = sessionJsons.constBegin(); it != sessionJsons.constEnd(); ++it) {
        auto session = std::make_unique<Session>();
        if (!session->deSerialize(it.value(), false))
            continue;
        session->setName(SessionKey::name(it.key()));
        restoredSessions.insert(it.key(), session.release());
    }
    if (restoredSessions.isEmpty()) {
        finishStartupSessionRestore(false);
        return;
    }
    for (auto it = unreadSessionFiles.constBegin(); it != unreadSessionFiles.constEnd(); ++it) {
        Session* session = new Session();
        session->setName(SessionKey::name(it.key()));
        deferSessionFile(session, it.value(), restoreHistory);
        restoredSessions.insert(it.key(), session);
    }

    timing.next("Rebuild session panes and tabs");
    m_workspace->viewportAnchors = viewportAnchors;
    m_workspace->scrollValues = scrollValues;

    QString activeSessionNameToRestore = activeSessionName;
    Session* activeSession = restoredSessions.value(activeSessionNameToRestore, nullptr);

    if (activeSession == nullptr) {
        activeSessionNameToRestore = restoredSessions.keys().constFirst();
        activeSession = restoredSessions.value(activeSessionNameToRestore);
    }

    const QFont displayFont = m_workspace->activeDisplay->font();
    const QFont editorFont = m_workspace->activeEditor->font();
    QWidget* initialPane = paneWidgetForDisplay(m_workspace->activeDisplay);
    std::unique_ptr<QWidget> reusablePane(
        m_workspace->splitContainer->count() == 1
            && initialPane == m_workspace->splitContainer->widget(0) ? initialPane : nullptr);
    ResultDisplay* initialDisplay = reusablePane ? m_workspace->activeDisplay : nullptr;
    Editor* initialEditor = reusablePane ? m_workspace->activeEditor : nullptr;
    QTabBar* initialTabBar = m_workspace->paneTabBars.value(initialDisplay, nullptr);
    if (initialEditor != nullptr) {
        initialEditor->stopAutoCalc();
        initialEditor->stopAutoComplete(false);
    }
    const QList<Session*> oldSessions = m_workspace->loadedSessions.values();
    m_workspace->loadedSessions = restoredSessions;
    m_workspace->activeSession = nullptr;
    m_evaluator = nullptr;

    m_workspace->bindActivePane(nullptr, nullptr);
    // Keep the retained pane parented. A split layout can transfer it directly
    // to its new splitter without turning the whole pane into a top-level widget.
    {
        StartupDiagnostics::Scope removeTiming("Remove previous session panes");
        for (int i = m_workspace->splitContainer->count() - 1; i >= 0; --i) {
            QWidget* child = m_workspace->splitContainer->widget(i);
            if (child != reusablePane.get())
                delete child;
        }
    }

    m_workspace->currentTabs.clear();
    m_workspace->paneTabs.clear();
    m_workspace->paneTabBars.clear();
    m_workspace->tabBarDisplays.clear();

    ResultDisplay* activeDisplay = nullptr;
    Editor* activeEditor = nullptr;
    ResultDisplay* firstDisplay = nullptr;
    Editor* firstEditor = nullptr;

    const auto paneNamesFromNode = [](const QJsonObject& node) -> QStringList {
        QStringList names;
        const QJsonArray paneTabs = node.value(QStringLiteral("tabs")).toArray();
        for (const QJsonValue& tabValue : paneTabs) {
            if (!tabValue.isObject())
                continue;
            const QString name = SessionStore::normalizedSessionName(tabValue.toObject().value(QStringLiteral("name")).toString());
            if (!name.isEmpty() && !names.contains(name, Qt::CaseInsensitive))
                names.append(name);
        }
        const QString activeName = SessionStore::normalizedSessionName(node.value(QStringLiteral("active")).toString());
        if (!activeName.isEmpty() && !names.contains(activeName, Qt::CaseInsensitive))
            names.prepend(activeName);
        return names;
    };

    const auto firstLoadedName = [this](const QStringList& names) -> QString {
        for (const QString& name : names) {
            if (m_workspace->loadedSessions.contains(name))
                return name;
        }
        return QString();
    };

    const auto editorStateFromNode = [](const QJsonObject& node, const QString& activeName) -> QJsonObject {
        const QJsonArray paneTabs = node.value(QStringLiteral("tabs")).toArray();
        for (const QJsonValue& tabValue : paneTabs) {
            if (!tabValue.isObject())
                continue;
            const QJsonObject tab = tabValue.toObject();
            const QString tabName = SessionStore::normalizedSessionName(tab.value(QStringLiteral("name")).toString());
            if (tabName.compare(activeName, Qt::CaseInsensitive) == 0)
                return tab.value(QStringLiteral("editor")).toObject();
        }
        return QJsonObject();
    };

    const auto createPane = [this, &displayFont, &editorFont, &activeSessionNameToRestore, &paneNamesFromNode,
                             &activeDisplay, &activeEditor, &firstDisplay, &firstEditor,
                             &reusablePane, initialDisplay, initialEditor, initialTabBar,
                             &firstLoadedName, &editorStateFromNode](const QJsonObject& node) -> QWidget* {
        const QStringList names = paneNamesFromNode(node);
        QStringList loadedNames;
        for (const QString& name : names) {
            if (m_workspace->loadedSessions.contains(name) && !loadedNames.contains(name, Qt::CaseInsensitive))
                loadedNames.append(name);
        }
        if (loadedNames.isEmpty())
            return nullptr;

        QString activeName = SessionStore::normalizedSessionName(node.value(QStringLiteral("active")).toString());
        if (!m_workspace->loadedSessions.contains(activeName))
            activeName = firstLoadedName(loadedNames);
        if (activeName.isEmpty())
            return nullptr;
        if (!loadedNames.contains(activeName, Qt::CaseInsensitive))
            loadedNames.prepend(activeName);

        ResultDisplay* display = nullptr;
        Editor* editor = nullptr;
        QWidget* pane = nullptr;
        if (reusablePane) {
            StartupDiagnostics::Scope reuseTiming("Reuse initial session pane");
            pane = reusablePane.release();
            display = initialDisplay;
            editor = initialEditor;
            // Keep the existing signal connections and the configured controls.
            m_workspace->paneTabBars.insert(display, initialTabBar);
            m_workspace->tabBarDisplays.insert(initialTabBar, display);
        } else {
            StartupDiagnostics::Scope createTiming("Create restored session pane widgets");
            display = new ResultDisplay();
            display->setFrameStyle(QFrame::NoFrame);
            display->setFont(displayFont);
            display->setHoverHighlightEnabled(m_settings->hoverHighlightResults);
            display->setLoadedSessionCount(1);
            display->rehighlight();

            editor = new Editor();
            editor->setFrameStyle(QFrame::NoFrame);
            editor->setFont(editorFont);
            editor->setAutoCalcEnabled(m_settings->autoCalc);
            editor->setAutoCompletionEnabled(m_settings->autoCompletion);
            editor->rehighlight();

            pane = m_workspace->createEditorDisplayPane(display, editor);
            m_workspace->configureEditorDisplayPane(display, editor);
        }

        m_workspace->currentTabs.insert(display, activeName);
        m_workspace->paneTabs.insert(display, loadedNames);
        Session* paneSession = m_workspace->loadedSessions.value(activeName, nullptr);
        const QSignalBlocker displaySignals(display);
        const QSignalBlocker editorSignals(editor);
        StartupDiagnostics::Scope bindTiming("Bind restored pane session");
        // The final historyChanged signal renders after settings and themes are ready.
        display->setSession(paneSession, false);
        m_workspace->showPage(display, paneSession);
        if (paneSession != nullptr)
            editor->setSession(paneSession);
        bindTiming.next("Restore pane editor state");
        restoreEditorState(editor,
                           editorStateFromNode(node, activeName),
                           paneSession != nullptr ? paneSession->editorText() : QString());
        bindTiming.finish();

        if (firstDisplay == nullptr) {
            firstDisplay = display;
            firstEditor = editor;
        }
        if (activeName == activeSessionNameToRestore) {
            activeDisplay = display;
            activeEditor = editor;
        }
        return pane;
    };

    const auto restoreSplitterSizes = [](QSplitter* splitter, const QJsonObject& node) {
        QJsonArray splitSizes = node.value(QStringLiteral("sizes")).toArray();
        if (splitSizes.isEmpty())
            return;
        QList<int> sizes;
        for (const QJsonValue& value : splitSizes)
            sizes.append(value.toInt());
        if (sizes.size() == splitter->count())
            splitter->setSizes(sizes);
    };

    const auto restoreNode = [this, &createPane, &restoreSplitterSizes](const QJsonObject& node,
                                                                        const auto& restoreNodeRef) -> QWidget* {
        const QString type = node.value(QStringLiteral("type")).toString();
        if (type == QLatin1String("pane"))
            return createPane(node);

        StartupDiagnostics::Scope splitterTiming("Create restored session splitter");
        QSplitter* splitter = new QSplitter(
            node.value(QStringLiteral("orientation")).toString() == QLatin1String("vertical")
                ? Qt::Vertical
                : Qt::Horizontal);
        splitter->setChildrenCollapsible(false);
        splitter->setHandleWidth(UiConfig::SessionPaneSplitterWidth);
        splitter->setStyleSheet(m_workspace->splitContainer->styleSheet());
        // Child panes report their own timings.
        splitterTiming.finish();

        const QJsonArray children = node.value(QStringLiteral("children")).toArray();
        for (const QJsonValue& childValue : children) {
            if (!childValue.isObject())
                continue;
            QWidget* child = restoreNodeRef(childValue.toObject(), restoreNodeRef);
            if (child != nullptr)
                splitter->addWidget(child);
        }
        restoreSplitterSizes(splitter, node);
        return splitter;
    };

    if (rootType == QLatin1String("tabs")) {
        if (QWidget* pane = createPane(root)) {
            if (m_workspace->splitContainer->indexOf(pane) < 0)
                m_workspace->splitContainer->addWidget(pane);
        }
    } else if (rootType == QLatin1String("split")) {
        m_workspace->splitContainer->setOrientation(
            root.value(QStringLiteral("orientation")).toString() == QLatin1String("vertical")
                ? Qt::Vertical
                : Qt::Horizontal);
        const QJsonArray children = root.value(QStringLiteral("children")).toArray();
        int restoredIndex = 0;
        for (const QJsonValue& childValue : children) {
            if (!childValue.isObject())
                continue;
            QWidget* child = restoreNode(childValue.toObject(), restoreNode);
            if (child != nullptr) {
                if (m_workspace->splitContainer->indexOf(child) != restoredIndex)
                    m_workspace->splitContainer->insertWidget(restoredIndex, child);
                ++restoredIndex;
            }
        }
        restoreSplitterSizes(m_workspace->splitContainer, root);
    }

    if (m_workspace->splitContainer->count() == 0 || firstDisplay == nullptr) {
        for (int i = m_workspace->splitContainer->count() - 1; i >= 0; --i) {
            QWidget* child = m_workspace->splitContainer->widget(i);
            if (child != reusablePane.get())
                delete child;
        }
        m_workspace->currentTabs.clear();
        m_workspace->paneTabs.clear();
        m_workspace->paneTabBars.clear();
        m_workspace->tabBarDisplays.clear();
        activeDisplay = nullptr;
        activeEditor = nullptr;
        firstDisplay = nullptr;
        firstEditor = nullptr;

        QJsonObject pane;
        pane.insert(QStringLiteral("type"), QStringLiteral("pane"));
        pane.insert(QStringLiteral("active"), activeSessionNameToRestore);
        pane.insert(QStringLiteral("tabs"), tabs);
        m_workspace->splitContainer->addWidget(createPane(pane));
    }

    m_workspace->bindActivePane(activeDisplay ? activeDisplay : firstDisplay, activeEditor ? activeEditor : firstEditor);
    updatePaneLoadedSessionCounts();
    m_workspace->activeSession = nullptr;
    {
        StartupDiagnostics::Scope activateTiming("Activate restored session");
        activateSession(activeSession);
    }
    // Apply globals to every restored tab after replacing the initial sessions.
    applyUserDefinitions();
    // Rebind retained widgets and docks before releasing the initial session.
    {
        StartupDiagnostics::Scope releaseTiming("Release replaced sessions");
        const QList<Session*> retainedSessions = restoredSessions.values();
        for (Session* oldSession : oldSessions) {
            if (!retainedSessions.contains(oldSession))
                delete oldSession;
        }
    }
    m_conditions.autoAns = restoreHistory && !m_workspace->activeSession->historyIsEmpty();
    updatePaneEditorCursorVisibility();
    timing.next("Restore per-window settings and theme");
    // Pane rebuilding keeps the docks and keypad restored before session loading.
    // Reapply selections after the central layout changes.
    restoreWindowUiState(window, false);
    // Existing controls keep their theme. Refresh the new panes below.
    restoreWindowThemeBackgrounds();
    refreshPaneThemes();
    {
        // Listeners such as the docks refresh their contents here.
        StartupDiagnostics::Scope notifyTiming("Notify restored history");
        emit historyChanged();
        notifyTiming.next("Notify restored variables");
        emit variablesChanged();
        notifyTiming.next("Notify restored functions");
        emit functionsChanged();
        notifyTiming.next("Notify restored units");
        emit unitsChanged();
    }
    m_workspace->restoreVisibleSessionViewports();
    const auto viewportTask = StartupDiagnostics::task("Deferred history viewport restoration");
    QTimer::singleShot(0, this, [this, viewportTask]() {
        m_workspace->restoreVisibleSessionViewports();
    });

    timing.next("Restore additional windows");
    if (this == primaryMainWindow() && !g_restoringExtraWindows && !g_multiWindowSpawnDone && windows.size() > 1) {
        g_multiWindowSpawnDone = true;
        g_restoringExtraWindows = true;
        for (int i = 0; i < windows.size(); ++i) {
            const QJsonValue value = windows.at(i);
            if (!value.isObject())
                continue;
            const QJsonObject candidate = value.toObject();
            if (candidate.value(QStringLiteral("id")).toString() == window.value(QStringLiteral("id")).toString())
                continue;

            QJsonObject singleLayout = layout;
            singleLayout.insert(QStringLiteral("windows"), QJsonArray({ candidate }));
            singleLayout.insert(QStringLiteral("activeWindow"), candidate.value(QStringLiteral("id")).toString());
            const QString previousLayoutJson = m_settings->sessionLayoutJson;
            m_settings->sessionLayoutJson = QString::fromUtf8(QJsonDocument(singleLayout).toJson(QJsonDocument::Compact));
            MainWindow* extraWindow = new MainWindow();
            m_settings->sessionLayoutJson = previousLayoutJson;
            const QString geometryBase64 = candidate.value(QStringLiteral("geometry")).toString();
            extraWindow->showRestoredWindow(
                QByteArray::fromBase64(geometryBase64.toLatin1()));
        }
        g_restoringExtraWindows = false;
    }
    finishStartupSessionRestore(true);
}

void MainWindow::restoreWindowUiState(const QJsonObject& window, bool restoreLayout)
{
    StartupDiagnostics::AppearanceScope timing(restoreLayout
        ? "Restore window UI state" : "Restore window selections and geometry", this);
    const QString restoredAngleUnit =
        window.value(QStringLiteral("statusBarAngleUnit")).toString();
    if (restoredAngleUnit.size() == 1
        && QByteArray("drgtv").contains(restoredAngleUnit.at(0).toLatin1())) {
        m_controls->status.selectedAngleUnit = restoredAngleUnit.at(0).toLatin1();
    }
    const QString restoredResultFormat =
        window.value(QStringLiteral("statusBarResultFormat")).toString();
    if (restoredResultFormat.size() == 1
        && QByteArray("gnerhobsf").contains(restoredResultFormat.at(0).toLatin1())) {
        m_controls->status.selectedResultFormat = restoredResultFormat.at(0).toLatin1();
    }
    if (window.contains(QStringLiteral("statusBarResultPrecision"))) {
        const int restoredPrecision =
            window.value(QStringLiteral("statusBarResultPrecision")).toInt(-1);
        if (restoredPrecision >= -1 && restoredPrecision <= 50)
            m_controls->status.selectedResultPrecision = restoredPrecision;
    }
    if (restoreLayout && window.contains(QStringLiteral("statusBarVisible")))
        setStatusBarVisible(window.value(QStringLiteral("statusBarVisible")).toBool(true));
    else
        setStatusBarText();
    if (QApplication::activeWindow() == this)
        applyStatusBarSelectionState();
    const QString geometryBase64 = window.value(QStringLiteral("geometry")).toString();
    if (restoreLayout) {
        if (window.value(QStringLiteral("dockColumnOrders")).isObject())
            m_dockLayout->restoreDockColumnOrders(window.value(QStringLiteral("dockColumnOrders")).toObject());
        const QString windowStateBase64 = window.value(QStringLiteral("windowState")).toString();
        const QByteArray state = windowStateBase64.isEmpty()
            ? m_settings->windowState
            : QByteArray::fromBase64(windowStateBase64.toLatin1());
        if (!geometryBase64.isEmpty())
            restoreWindowGeometry(QByteArray::fromBase64(geometryBase64.toLatin1()));
        if (window.value(QStringLiteral("openDocks")).isArray()) {
            QStringList names;
            for (const QJsonValue& value : window.value(QStringLiteral("openDocks")).toArray()) {
                if (value.isString())
                    names.append(value.toString());
            }
            m_dockLayout->restoreDockLayout(state, names);
        } else {
            restoreWindowLayoutState(state);
        }
        if (!window.contains(QStringLiteral("openDocks")) && window.contains(QStringLiteral("bitfieldVisible")))
            setBitfieldVisible(window.value(QStringLiteral("bitfieldVisible")).toBool(false));
        if (window.contains(QStringLiteral("keypadVisible"))) {
            restoreWindowKeypadLayout(
                window.value(QStringLiteral("keypadVisible")).toBool(false),
                window.value(QStringLiteral("keypadMode")).toInt(static_cast<int>(m_keypadMode)));
        }
        if (window.contains(QStringLiteral("keypadZoomPercent"))) {
            restoreWindowKeypadZoom(
                window.value(QStringLiteral("keypadZoomPercent")).toInt(m_keypadZoomPercent));
        }
    }
}

void MainWindow::restoreWindowGeometry(const QByteArray& geometry)
{
    if (geometry.isEmpty())
        return;

    StartupDiagnostics::Scope timing("Restore saved window geometry");
    // Qt creates the native window inside restoreGeometry() when the saved
    // state is maximized or full screen. Its WinIdChange event splits that
    // creation from the rest of the restore without creating the window early.
    const qint64 restoreStartNs = testAttribute(Qt::WA_WState_Created)
        ? -1 : StartupDiagnostics::now();
    m_nativeWindowCreatedNs = -1;
    const bool restored = restoreGeometry(geometry);
    if (restoreStartNs >= 0 && m_nativeWindowCreatedNs >= 0) {
        StartupDiagnostics::recordPhase("Create native window during geometry restore",
                                        restoreStartNs, m_nativeWindowCreatedNs);
        StartupDiagnostics::recordPhase("Apply window state after native window creation",
                                        m_nativeWindowCreatedNs, StartupDiagnostics::now());
    }
    if (!restored)
        return;
    m_savedWindowGeometryRestored = true;
    // A later restore, such as a saved workspace after the settings, wins.
    const int generation = ++m_windowGeometryRestoreGeneration;
    // The dock layout restored together with this geometry is recorded next.
    m_dockLayout->layoutAwaitingFinalGeometry.clear();

    // The window system chooses the size of maximized and fullscreen windows.
    // Applying the normal geometry again would shrink a visible X11 window.
    static constexpr Qt::WindowStates sizedBySystem = Qt::WindowMaximized | Qt::WindowFullScreen;
    if (windowState() & sizedBySystem)
        return;

    // Restoring window controls and rebuilding session panes can change size
    // constraints on later event-loop turns. The native menu bar also creates
    // the macOS window early, and its initial size can arrive after the saved
    // one. Reapply the saved geometry once those events have been handled.
    const auto reapply = [this, geometry, generation]() {
        if (generation != m_windowGeometryRestoreGeneration || (windowState() & sizedBySystem))
            return false;
        restoreGeometry(geometry);
        return true;
    };
    QTimer::singleShot(0, this, [this, reapply]() {
        StartupDiagnostics::Scope timing("Restore geometry after layout events");
        reapply();
        QTimer::singleShot(0, this, [this, reapply]() {
            StartupDiagnostics::Scope timing("Restore geometry after native events");
            if (!reapply())
                return;
            // The docks were fitted to the early native size, and Qt gives
            // later growth to the central widget. Restore their saved sizes at
            // the final size. Qt keeps no pending layout for a normal window,
            // so restoring the state again is safe here.
            const QByteArray dockState = std::exchange(m_dockLayout->layoutAwaitingFinalGeometry, {});
            if (!dockState.isEmpty() && restoreState(dockState, MainWindowDockLayout::StateVersion))
                m_dockLayout->applyDockCornerLayout();
        });
    });
}

void MainWindow::showRestoredWindow(const QByteArray& geometry)
{
    // Keep restored secondary windows hidden until their controls and central
    // layout have settled, so the first visible frame uses the saved layout.
    QTimer::singleShot(0, this, [this, geometry]() {
        QTimer::singleShot(0, this, [this, geometry]() {
            if (!geometry.isEmpty())
                restoreGeometry(geometry);
            showWhenReady();
        });
    });
}

void MainWindow::restoreWindowKeypadLayout(bool visible, int modeValue)
{
    if (modeValue < static_cast<int>(Settings::KeypadModeDisabled)
            || modeValue > static_cast<int>(Settings::KeypadModeCustom)) {
        modeValue = static_cast<int>(m_keypadMode);
    }

    Settings::KeypadMode mode = static_cast<Settings::KeypadMode>(modeValue);
    if (mode == Settings::KeypadModeBasicNarrow)
        mode = Settings::KeypadModeBasicWide;
    if (!visible || !isVisibleKeypadMode(mode))
        mode = Settings::KeypadModeDisabled;

    if (m_keypadMode != mode && m_widgets.keypad != nullptr)
        deleteKeypad(isVisible());
    m_keypadMode = mode;
    setKeypadVisible(isVisibleKeypadMode(mode));
    updateKeypadModeActionState();
}

void MainWindow::restoreWindowKeypadZoom(int zoomPercent)
{
    if (zoomPercent != 50 && zoomPercent != 75
            && zoomPercent != 100 && zoomPercent != 150
            && zoomPercent != 200)
        return;
    if (m_keypadZoomPercent == zoomPercent)
        return;

    m_keypadZoomPercent = zoomPercent;
    if (m_widgets.keypad != nullptr) {
        deleteKeypad(isVisible());
        createKeypad();
    }
}

void MainWindow::evaluateEditorExpression()
{
    if (m_workspace->activeSession->isPlot()) {
        insertTextIntoEditor(QStringLiteral("="));
        return;
    }
    const bool startedFromHistoryEdit = (m_pendingHistoryEditIndex >= 0);
    const QString enteredExpr = m_workspace->activeEditor->text();
    QString expr = m_evaluator->autoFix(enteredExpr);
    const bool isCommentOnly = Evaluator::isCommentOnlyExpression(expr);

    if (expr.isEmpty())
        return;

    if (m_pendingHistoryEditIndex >= 0) {
        const int previousDisplayScrollValue = m_workspace->activeDisplay->verticalScrollBar()->value();
        const auto restoreDisplayScroll = [this, previousDisplayScrollValue]() {
            QScrollBar* bar = m_workspace->activeDisplay->verticalScrollBar();
            const int clamped = qBound(bar->minimum(), previousDisplayScrollValue, bar->maximum());
            bar->setValue(clamped);
            QTimer::singleShot(0, this, [this, previousDisplayScrollValue]() {
                QScrollBar* deferredBar = m_workspace->activeDisplay->verticalScrollBar();
                const int deferredClamped = qBound(deferredBar->minimum(),
                                                   previousDisplayScrollValue,
                                                   deferredBar->maximum());
                deferredBar->setValue(deferredClamped);
            });
        };
        const int historySize = m_workspace->activeSession->historySize();
        if (m_pendingHistoryEditIndex >= historySize) {
            m_pendingHistoryEditIndex = -1;
            m_workspace->activeDisplay->setEditingHistoryIndex(-1);
            m_workspace->activeEditor->setHistoryArrowNavigationEnabled(true);
            m_workspace->activeEditor->clear();
            restoreDisplayScroll();
        } else {
            QList<HistoryEntry> updatedEntries = m_workspace->activeSession->historyToList();
            HistoryEntry updatedEntry = updatedEntries.at(m_pendingHistoryEditIndex);
            updatedEntry.setExpr(enteredExpr);
            updatedEntries[m_pendingHistoryEditIndex] = updatedEntry;

            const HistoryReplayResult replay = m_workspace->activeSession->replayHistory(
                updatedEntries, m_pendingHistoryEditIndex, renderHistoryEntry,
                Session::ReplayInput::EditedFirstEntry);
            if (!replay.success) {
                m_workspace->activeDisplay->setEditingHistoryIndex(m_pendingHistoryEditIndex);
                restoreDisplayScroll();
                showStateLabel(tr("Could not recalculate from calculation %1: %2").arg(replay.errorIndex + 1).arg(replay.error));
                return;
            }

            m_conditions.autoAns = replay.hasAnswer;
            m_pendingHistoryEditIndex = -1;
            m_workspace->activeDisplay->setEditingHistoryIndex(-1);
            m_workspace->activeEditor->setHistoryArrowNavigationEnabled(true);
            emit historyChanged();
            emit variablesChanged();
            emit functionsChanged();
            emit unitsChanged();
            restoreDisplayScroll();
            m_workspace->activeEditor->clear();

            m_workspace->activeEditor->stopAutoCalc();
            m_workspace->activeEditor->stopAutoComplete();
            saveSessionToDefaultPath();
            return;
        }
    }

    const EvaluationContext evalContext = EvaluationContext::fromSettings(*m_settings);
    m_evaluator->setExpression(expr, Evaluator::ExpressionInput::CalculatorEditor);
    Quantity result = m_evaluator->evalUpdateAns();

    if (!m_evaluator->error().isEmpty()) {
        showStateLabel(m_evaluator->error());
        return;
    }

    if (m_evaluator->isUserFunctionAssign()) {
        result = CMath::nan();
        if (m_bulkEvaluationInProgress)
            m_bulkFunctionsChanged = true;
        else
            emit functionsChanged();
    } else if (m_evaluator->isUserUnitAssign()) {
        result = CMath::nan();
        if (m_bulkEvaluationInProgress)
            m_bulkUnitsChanged = true;
        else
            emit unitsChanged();
    } else if (m_evaluator->isUserDefinitionDelete()) {
        // A successful del leaves no trace in the history.
        if (m_bulkEvaluationInProgress) {
            m_bulkFunctionsChanged = true;
            m_bulkVariablesChanged = true;
            m_bulkUnitsChanged = true;
        } else {
            emit functionsChanged();
            emit variablesChanged();
            emit unitsChanged();
        }
        if (m_settings->leaveLastExpression)
            m_workspace->activeEditor->selectAll();
        else
            m_workspace->activeEditor->clear();
        m_workspace->activeEditor->stopAutoCalc();
        m_workspace->activeEditor->stopAutoComplete();
        if (m_bulkEvaluationInProgress)
            m_sessionSavePending = true;
        else
            saveSessionToDefaultPath();
        return;
    } else if (result.isNan() && !isCommentOnly)
        return;

    const QString interpretedExpr = m_evaluator->interpretedExpression();
    const bool warnHistoryLimitReached = m_workspace->activeSession->nextHistoryEntryReachesLimit();
    HistoryEntry historyEntry(enteredExpr, result, interpretedExpr, evalContext);
    {
        ScopedEvaluationContext context(*m_settings);
        context.apply(evalContext);
        renderHistoryEntry(historyEntry, *m_evaluator);
    }
    m_workspace->activeSession->addHistoryEntry(historyEntry);
    const bool userVariableAssign = m_evaluator->isUserVariableAssign();
    if (m_bulkEvaluationInProgress)
        m_bulkHistoryChanged = true;
    else
        emit historyChanged();
    if (!startedFromHistoryEdit)
        m_workspace->activeDisplay->verticalScrollBar()->setValue(m_workspace->activeDisplay->verticalScrollBar()->maximum());
    if (userVariableAssign) {
        if (m_bulkEvaluationInProgress)
            m_bulkVariablesChanged = true;
        else
            emit variablesChanged();
    }
    if (m_evaluator->isUserUnitAssign()) {
        if (m_bulkEvaluationInProgress)
            m_bulkUnitsChanged = true;
        else
            emit unitsChanged();
    }

    if (m_settings->autoResultToClipboard)
        copyResultToClipboard();

    if (m_settings->leaveLastExpression)
        m_workspace->activeEditor->selectAll();
    else
        m_workspace->activeEditor->clear();

    // Emptying the editor resets the bits, so show the result afterwards.
    m_workspace->activeEditor->setLiveQuantity(result);
    if (m_widgets.bitField && m_dockLayout->docks.bitField && !m_dockLayout->docks.bitField->isHidden())
        m_widgets.bitField->updateBits(result);

    m_workspace->activeEditor->stopAutoCalc();
    m_workspace->activeEditor->stopAutoComplete();
    if (!result.isNan())
        m_conditions.autoAns = true;
    if (warnHistoryLimitReached) {
        QTimer::singleShot(0, this, [this]() {
            QMessageBox::information(
                this,
                tr("History Size Limit Reached"),
                tr("This calculation fills the last available history slot. "
                   "Future calculations will remove the oldest calculation from history. "
                   "You can increase the limit from Session > History Size Limit."));
        });
    }
    if (m_bulkEvaluationInProgress)
        m_sessionSavePending = true;
    else
        saveSessionToDefaultPath();
}

void MainWindow::startHistoryEntryEdit(int index)
{
    const int historySize = m_workspace->activeSession->historySize();
    if (index < 0 || index >= historySize)
        return;

    m_pendingHistoryEditIndex = index;
    m_workspace->activeDisplay->setEditingHistoryIndex(index);
    m_workspace->activeEditor->setHistoryArrowNavigationEnabled(false);
    m_workspace->activeEditor->setText(Editor::historyExpressionForInput(m_workspace->activeSession->historyEntryAt(index).expr()));
    m_workspace->activeEditor->setFocus();
    m_workspace->activeEditor->setCursorPosition(m_workspace->activeEditor->text().size());
    showStateLabel(tr("Editing calculation. Press Esc twice to cancel."));
}

void MainWindow::handleBulkEvaluationStarted()
{
    m_bulkEvaluationInProgress = true;
    m_bulkHistoryChanged = false;
    m_bulkVariablesChanged = false;
    m_bulkFunctionsChanged = false;
    m_bulkUnitsChanged = false;
}

void MainWindow::handleBulkEvaluationFinished()
{
    m_bulkEvaluationInProgress = false;

    if (m_bulkHistoryChanged)
        emit historyChanged();
    if (m_bulkVariablesChanged)
        emit variablesChanged();
    if (m_bulkFunctionsChanged)
        emit functionsChanged();
    if (m_bulkUnitsChanged)
        emit unitsChanged();

    if (m_bulkHistoryChanged && m_workspace->activeDisplay)
        m_workspace->activeDisplay->verticalScrollBar()->setValue(m_workspace->activeDisplay->verticalScrollBar()->maximum());

    if (m_bulkHistoryChanged || m_bulkVariablesChanged || m_bulkFunctionsChanged || m_bulkUnitsChanged || m_sessionSavePending)
        saveSessionToDefaultPath();
}

void MainWindow::editHistoryEntryContext(int index)
{
    const int historySize = m_workspace->activeSession->historySize();
    if (index < 0 || index >= historySize)
        return;

    HistoryEntry entry = m_workspace->activeSession->historyEntryAt(index);
    EvaluationContext ctx = entry.context();

    ResultSlotsDialog dialog(tr("Calculation Settings"), ctx, this);

    if (dialog.exec() != QDialog::Accepted)
        return;

    ctx = dialog.evaluationContext(ctx);

    const int previousDisplayScrollValue = m_workspace->activeDisplay->verticalScrollBar()->value();
    QList<HistoryEntry> updatedEntries = m_workspace->activeSession->historyToList();
    HistoryEntry updatedEntry = updatedEntries.at(index);
    updatedEntry.setContext(ctx);
    updatedEntries[index] = updatedEntry;

    const HistoryReplayResult replay = m_workspace->activeSession->replayHistory(updatedEntries, index, renderHistoryEntry);
    if (!replay.success) {
        QScrollBar* bar = m_workspace->activeDisplay->verticalScrollBar();
        bar->setValue(qBound(bar->minimum(), previousDisplayScrollValue, bar->maximum()));
        showStateLabel(tr("Could not recalculate from calculation %1: %2").arg(replay.errorIndex + 1).arg(replay.error));
        return;
    }

    m_conditions.autoAns = replay.hasAnswer;
    emit historyChanged();
    emit variablesChanged();
    emit functionsChanged();
    emit unitsChanged();
    QScrollBar* bar = m_workspace->activeDisplay->verticalScrollBar();
    const int clamped = qBound(bar->minimum(), previousDisplayScrollValue, bar->maximum());
    bar->setValue(clamped);
    QTimer::singleShot(0, this, [this, previousDisplayScrollValue]() {
        QScrollBar* deferredBar = m_workspace->activeDisplay->verticalScrollBar();
        const int deferredClamped = qBound(deferredBar->minimum(),
                                           previousDisplayScrollValue,
                                           deferredBar->maximum());
        deferredBar->setValue(deferredClamped);
    });
    saveSessionToDefaultPath();
}

void MainWindow::cancelHistoryEntryEdit()
{
    if (m_pendingHistoryEditIndex < 0)
        return;

    const int previousDisplayScrollValue = m_workspace->activeDisplay->verticalScrollBar()->value();
    m_pendingHistoryEditIndex = -1;
    m_workspace->activeDisplay->setEditingHistoryIndex(-1);
    m_workspace->activeEditor->setHistoryArrowNavigationEnabled(true);
    m_workspace->activeDisplay->verticalScrollBar()->setValue(previousDisplayScrollValue);
    m_workspace->activeEditor->clear();
    hideStateLabel();
}

void MainWindow::removeHistoryEntryAt(int index)
{
    const int historySize = m_workspace->activeSession->historySize();
    if (index < 0 || index >= historySize)
        return;

    m_workspace->activeSession->removeHistoryEntryAt(index);
    if (m_pendingHistoryEditIndex == index)
        m_pendingHistoryEditIndex = -1;
    else if (m_pendingHistoryEditIndex > index)
        --m_pendingHistoryEditIndex;
    m_workspace->activeDisplay->setEditingHistoryIndex(m_pendingHistoryEditIndex);
    m_workspace->activeEditor->setHistoryArrowNavigationEnabled(m_pendingHistoryEditIndex < 0);
    m_conditions.autoAns = !m_workspace->activeSession->historyIsEmpty();
    emit historyChanged();
    saveSessionToDefaultPath();
}

void MainWindow::removeHistoryEntriesAbove(int index)
{
    const int historySize = m_workspace->activeSession->historySize();
    if (historySize == 0 || index <= 0 || index >= historySize)
        return;

    for (int i = 0; i < index; ++i)
        m_workspace->activeSession->removeHistoryEntryAt(0);

    if (m_pendingHistoryEditIndex >= 0) {
        if (m_pendingHistoryEditIndex < index)
            m_pendingHistoryEditIndex = -1;
        else
            m_pendingHistoryEditIndex -= index;
    }
    m_workspace->activeDisplay->setEditingHistoryIndex(m_pendingHistoryEditIndex);
    m_workspace->activeEditor->setHistoryArrowNavigationEnabled(m_pendingHistoryEditIndex < 0);
    m_conditions.autoAns = !m_workspace->activeSession->historyIsEmpty();
    emit historyChanged();
    saveSessionToDefaultPath();
}

void MainWindow::removeHistoryEntriesBelow(int index)
{
    const int historySize = m_workspace->activeSession->historySize();
    if (historySize == 0 || index < 0 || index >= historySize - 1)
        return;

    for (int i = historySize - 1; i > index; --i)
        m_workspace->activeSession->removeHistoryEntryAt(i);

    if (m_pendingHistoryEditIndex > index)
        m_pendingHistoryEditIndex = -1;
    m_workspace->activeDisplay->setEditingHistoryIndex(m_pendingHistoryEditIndex);
    m_workspace->activeEditor->setHistoryArrowNavigationEnabled(m_pendingHistoryEditIndex < 0);
    m_conditions.autoAns = !m_workspace->activeSession->historyIsEmpty();
    emit historyChanged();
    saveSessionToDefaultPath();
}

void MainWindow::clearTextEditSelection(QPlainTextEdit* edit)
{
    QTextCursor cursor = edit->textCursor();
    if (cursor.hasSelection()) {
        cursor.clearSelection();
        edit->setTextCursor(cursor);
    }
}

void MainWindow::handleManualClosed()
{
    disconnect(m_widgets.manual);
    m_settings->manualWindowGeometry = m_settings->windowPositionSave ? m_widgets.manual->saveGeometry() : QByteArray();
    m_widgets.manual->deleteLater();
    m_widgets.manual = 0;
}

void MainWindow::handleDisplaySelectionChange()
{
    const QTextCursor displayCursor = m_workspace->activeDisplay->textCursor();
    if (displayCursor.hasSelection()) {
        clearTextEditSelection(m_workspace->activeEditor);
        const QString rawSelected = m_workspace->activeDisplay->selectedTextByLine();
        if (rawSelected.contains(RegExpPatterns::lineBreak())) {
            m_workspace->activeEditor->autoCalcSelection(rawSelected);
            return;
        }

        const QString selected = normalizedDisplaySelectionForEvaluation(rawSelected);
        m_workspace->activeEditor->autoCalcSelection(selected);
        return;
    }

    hideStateLabel();
}

void MainWindow::handleEditorSelectionChange()
{
    if (m_workspace->activeEditor->textCursor().hasSelection()) {
        clearTextEditSelection(m_workspace->activeDisplay);
        return;
    }

    if (m_workspace->activeEditor->text().trimmed().isEmpty())
        hideStateLabel();
}

void MainWindow::handleCopyAvailable(bool copyAvailable)
{
    QPlainTextEdit* const textEdit = static_cast<QPlainTextEdit*>(sender());
    if (copyAvailable && textEdit)
        m_workspace->copyWidget = textEdit;
    syncEditMenuActionState();
}

void MainWindow::handleBitsChanged(const QString& str)
{
    Quantity num(CNumber(str.toLatin1().data()));
    auto result = DMath::format(num, Quantity::Format::Fixed() + Quantity::Format::Hexadecimal());
    if (auto* input = m_workspace->plotInput()) {
        input->insert(result);
        input->setSelection(input->cursorPosition() - result.size(), result.size());
        return;
    }
    // Without a selection, the bits show the value of the whole expression.
    if (!m_workspace->activeEditor->textCursor().hasSelection()) {
        // Do not evaluate the text that is about to be replaced.
        const QSignalBlocker blocker(m_workspace->activeEditor);
        m_workspace->activeEditor->selectAll();
    }
    m_workspace->activeEditor->setLiveQuantity(num);
    insertTextIntoEditor(result);
    showStateLabel(QString("Current value: %1").arg(NumberFormatter::format(num)));

    auto cursor = m_workspace->activeEditor->textCursor();
    if (cursor.hasSelection())
        cursor.removeSelectedText();
    cursor.movePosition(QTextCursor::Left, QTextCursor::MoveAnchor, result.length());
    cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, result.length());
    m_workspace->activeEditor->setTextCursor(cursor);
}

void MainWindow::handleEditorTextChange()
{
    if (m_dockLayout->docks.expressionPreview)
        m_dockLayout->docks.expressionPreview->scheduleRefresh();
    m_currentResultPreviewDismissed = false;
    m_workspace->captureEditorTextInCurrentSession();
    m_workspace->activeDisplay->clearHoverFeedback();
    clearTextEditSelection(m_workspace->activeDisplay);
    if (m_workspace->activeEditor->text().trimmed().isEmpty()) {
        hideStateLabel();
        if (m_widgets.bitField)
            m_widgets.bitField->clear();
        return;
    }

    if (m_conditions.autoAns && m_settings->autoAns) {
        QString expr = m_evaluator->autoFix(m_workspace->activeEditor->text());
        if (expr.isEmpty())
            return;

        Tokens tokens = m_evaluator->scan(expr);
        if (tokens.count() == 1) {
            const auto mode = EditorUtils::autoAnsRewriteModeForLeadingOperator(tokens.at(0).text());
            if (mode != EditorUtils::AutoAnsNoRewrite) {
                m_conditions.autoAns = false;
                expr = EditorUtils::applyAutoAnsRewrite(expr, mode, m_settings->automaticInputAdjustments);
                m_workspace->activeEditor->setText(expr);
                m_workspace->activeEditor->setCursorPosition(expr.length());
            }
        }
    }
}

void MainWindow::handleDockWidgetVisibilityChanged(bool visible)
{
    QDockWidget* dock = qobject_cast<QDockWidget*>(sender());
    if (!dock)
        return;
    if (visible)
        applyPendingDockAppearance(dock);

    // Pass the focus back to the editor if the dock that is being hidden has the focus.
    QWidget* focusWidget = dock->focusWidget();
    if (focusWidget && !visible && focusWidget->hasFocus())
        m_workspace->activeEditor->setFocus();

    if (activeMainWindowForMenuAction(nullptr) == this)
        syncViewMenuActionState();

    if (m_dockVisibilityRefreshPending)
        return;

    m_dockVisibilityRefreshPending = true;
    QTimer::singleShot(0, this, [this]() {
        // Changes during the refresh can schedule another pass.
        m_dockVisibilityRefreshPending = false;
        StartupDiagnostics::AppearanceContext context("Deferred dock visibility refresh");
        StartupDiagnostics::AppearanceScope timing("Refresh deferred dock visibility appearance", this);
        updateSplitterStyleSheet();
        applyDockTabBarAppearance();
    });
}

void MainWindow::insertVariableIntoEditor(const QString& v)
{
    insertTextIntoEditor(v);
}

void MainWindow::insertUserFunctionIntoEditor(const QString& v)
{
    insertTextIntoEditor(v);
}

void MainWindow::insertUserUnitIntoEditor(const QString& v)
{
    insertTextIntoEditor(v);
}

void MainWindow::setRadixCharacterAutomatic()
{
    setRadixCharacter(0);
}

void MainWindow::setRadixCharacterDot()
{
    setRadixCharacter(MathDsl::DotSep.toLatin1());
}

void MainWindow::setRadixCharacterComma()
{
    setRadixCharacter(MathDsl::CommaSep.toLatin1());
}

void MainWindow::setRadixCharacterBoth()
{
    setRadixCharacter(MathDsl::MulOpAl1.toLatin1());
}

void MainWindow::closeEvent(QCloseEvent* e)
{
    if (applicationShutdownInProgress()) {
        // The app is quitting and Qt closes all windows. One window, the
        // primary window, saves all windows. The other windows do nothing.
        if (primaryMainWindow() == this)
            persistSessionAndSettingsForShutdown();
    } else if (otherMainWindowIsOpen(this)) {
        // Other windows are open, so close only this window. Save the session
        // now, because the save timer is deleted with this window. If this was
        // the primary window, the next open window becomes the primary window.
        flushPendingSessionSave();
        allMainWindows().removeAll(QPointer<MainWindow>(this));
        if (primaryMainWindow() == this) {
            for (const QPointer<MainWindow>& window : allMainWindows()) {
                if (window != nullptr) {
                    primaryMainWindow() = window;
                    break;
                }
            }
        }
        updatePaneEditorCursorVisibility();
        saveSessionLayout(false);
        handOverSettingsDialog();
    } else {
        // This is the last open window, so quit. Mark the shutdown first.
        // Then the close events that quit() sends do not save the layout
        // again as if the user closed each window.
        primaryMainWindow() = this;
        qApp->setProperty("speedcrunchShutdownInProgress", true);
        appShutdownInProgress() = true;
        persistSessionAndSettingsForShutdown();
        closeSettingsDialog();
        qApp->quit();
    }
    e->accept();
}

void MainWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    updateStatusBarSectionVisibility();

    m_dockLayout->handleWindowResize(event);

    if (m_widgets.state->isVisible())
        layoutStateLabel();
}

void MainWindow::persistSessionAndSettingsForShutdown()
{
    if (m_shutdownStateSaved)
        return;

    m_shutdownStateSaved = true;

    if (m_widgets.manual)
        m_settings->manualWindowGeometry = m_settings->windowPositionSave ? m_widgets.manual->saveGeometry() : QByteArray();
    SessionStore::ensureSessionsPath();
    QSet<Session*> savedSessions;
    // Shutdown has to persist every restored window, not just the primary one.
    // Saving by Session* avoids duplicate writes when a session is referenced
    // by more than one pane or window during layout transitions.
    for (const QPointer<MainWindow>& ptr : allMainWindows()) {
        MainWindow* window = ptr.data();
        if (window == nullptr)
            continue;

        window->m_workspace->pendingPlotSaves.clear();
        window->cancelPendingSessionSave();
        window->m_workspace->captureEditorTextInCurrentSession();
        for (auto it = window->m_workspace->loadedSessions.constBegin(); it != window->m_workspace->loadedSessions.constEnd(); ++it) {
            Session* session = it.value();
            if (session == nullptr || savedSessions.contains(session))
                continue;
            savedSessions.insert(session);

            const QString filePath = SessionStore::sessionFilePath(it.key());
            // A session whose file was never read has not changed since.
            if (session->hasDeferredFile() && SessionStore::sameSessionFile(session->deferredFilePath(), filePath))
                continue;
            queueSessionSave(*session, filePath);
        }
    }
    SessionStore::waitForAsyncSessionIo();
    saveSessionLayout();
    saveSettings();
}

void MainWindow::saveSessionToDefaultPath(Session* session)
{
    if (!session)
        session = m_workspace->activeSession;
    if (!session || session->isPrivate() || m_shutdownStateSaved || applicationShutdownInProgress())
        return;

    if (session == m_workspace->activeSession)
        m_sessionSavePending = true;
    else if (session->isPlot())
        m_workspace->pendingPlotSaves.insert(session);
    m_deferredSessionSaveTimer->start();
}

void MainWindow::cancelPendingSessionSave()
{
    m_workspace->pendingPlotSaves.remove(m_workspace->activeSession);
    if (m_workspace->pendingPlotSaves.isEmpty())
        m_deferredSessionSaveTimer->stop();
    m_sessionSavePending = false;
}

void MainWindow::flushPendingSessionSave()
{
    // A chart can resize or zoom while a different pane has keyboard focus.
    for (Session* plot : std::as_const(m_workspace->pendingPlotSaves)) {
        if (!m_sessionSavePending || plot != m_workspace->activeSession)
            queueSessionSave(*plot, SessionStore::sessionFilePath(plot->key()));
    }
    m_workspace->pendingPlotSaves.clear();
    if (!m_sessionSavePending)
        return;

    cancelPendingSessionSave();
    if (m_workspace->activeSession == nullptr || m_workspace->activeSession->isPrivate())
        return;
    SessionStore::ensureSessionsPath();
    m_workspace->captureEditorTextInCurrentSession();

    const QString sessionName = m_workspace->activeSession->key().isEmpty()
        ? QLatin1String(SessionJsonKeys::SessionValueMain)
        : m_workspace->activeSession->key();
    QString dataPath = SessionStore::sessionFilePath(sessionName);
    queueSessionSave(*m_workspace->activeSession, dataPath);
}

void MainWindow::setUnitNegativeExponentStyle(QAction* action)
{
    const Settings::UnitNegativeExponentStyle style =
        static_cast<Settings::UnitNegativeExponentStyle>(action->data().toInt());
    if (style != Settings::UnitNegativeExponentSuperscript
            && style != Settings::UnitNegativeExponentFraction) {
        return;
    }
    if (m_settings->unitNegativeExponentStyle == style)
        return;

    m_settings->unitNegativeExponentStyle = style;
    setRuntimeUnitNegativeExponentStyle(style);
    refreshLivePreviewsInAllWindows();
}

void MainWindow::setRemoveTrailingZeroesEnabled(bool enabled)
{
    m_settings->removeTrailingZeroes = enabled;
    QList<QPointer<MainWindow>> windows = allMainWindows();
    if (!windows.contains(QPointer<MainWindow>(this)))
        windows.append(QPointer<MainWindow>(this));
    for (const QPointer<MainWindow>& window : windows) {
        if (!window)
            continue;
        const QSignalBlocker blocker(window->m_controls->actions.settingsRemoveTrailingZeroes);
        window->m_controls->actions.settingsRemoveTrailingZeroes->setChecked(enabled);
    }
    refreshLivePreviewsInAllWindows();
}

void MainWindow::setAutoScaleUnitPrefixesEnabled(bool enabled)
{
    // The setting never changes the unit that calculations use.
    m_settings->autoScaleUnitPrefixes = enabled;
    setRuntimeAutoScaleUnitPrefixes(enabled);
    QList<QPointer<MainWindow>> windows = allMainWindows();
    if (!windows.contains(QPointer<MainWindow>(this)))
        windows.append(QPointer<MainWindow>(this));
    for (const QPointer<MainWindow>& window : windows) {
        if (!window)
            continue;
        const QSignalBlocker blocker(window->m_controls->actions.settingsAutoScaleUnitPrefixes);
        window->m_controls->actions.settingsAutoScaleUnitPrefixes->setChecked(enabled);
    }
    refreshLivePreviewsInAllWindows();
}

void MainWindow::setResultUnits(QAction* action)
{
    // Like the prefix setting, this only changes how new results look.
    const char mode = char(action->data().toInt());
    if (!isValidResultUnits(mode))
        return;
    m_settings->resultUnits = mode;
    setRuntimeResultUnits(mode);
    QList<QPointer<MainWindow>> windows = allMainWindows();
    if (!windows.contains(QPointer<MainWindow>(this)))
        windows.append(QPointer<MainWindow>(this));
    for (const QPointer<MainWindow>& window : windows) {
        if (!window)
            continue;
        for (QAction* windowAction : window->m_controls->actionGroups.resultUnits->actions()) {
            const QSignalBlocker blocker(windowAction);
            windowAction->setChecked(windowAction->data().toInt() == mode);
        }
    }
    refreshLivePreviewsInAllWindows();
}

void MainWindow::setResultRoundingMode(QAction* action)
{
    const Settings::ResultRoundingMode mode =
        static_cast<Settings::ResultRoundingMode>(action->data().toInt());
    if (mode != Settings::ResultRoundingHalfAwayFromZero
            && mode != Settings::ResultRoundingHalfEven
            && mode != Settings::ResultRoundingTowardZero
            && mode != Settings::ResultRoundingTowardPositiveInfinity
            && mode != Settings::ResultRoundingTowardNegativeInfinity) {
        return;
    }
    if (m_settings->resultRoundingMode == mode)
        return;

    m_settings->resultRoundingMode = mode;
    setRuntimeResultRoundingMode(mode);
    refreshLivePreviewsInAllWindows();
    emit resultRoundingModeChanged();
}

void MainWindow::refreshLivePreviewsInAllWindows()
{
    // Display settings are shared, so every window shows its live previews
    // with the new setting. The history keeps the lines that each calculation
    // was saved with.
    QList<QPointer<MainWindow>> windows = allMainWindows();
    if (!windows.contains(QPointer<MainWindow>(this)))
        windows.append(QPointer<MainWindow>(this));
    for (const QPointer<MainWindow>& window : windows) {
        if (!window)
            continue;
        for (Editor* editor : window->findChildren<Editor*>())
            editor->refreshAutoCalc();
    }
}

void MainWindow::setRadixCharacter(char c)
{
    m_settings->setRadixCharacter(c);
    emit radixCharacterChanged();
}

void MainWindow::setNumberFormatStyle(Settings::NumberFormatStyle style)
{
    if (m_settings->numberFormatStyle == style)
        return;

    m_settings->numberFormatStyle = style;
    m_settings->applyNumberFormatStyle();
    // Keep saved results as shown and refresh the live editor previews.
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (!window)
            continue;
        emit window->syntaxHighlightingChanged();
        for (Editor* editor : window->findChildren<Editor*>())
            editor->refreshAutoCalc();
    }
}

void MainWindow::setDigitGroupSpacing(Settings::DigitGroupSpacing spacing)
{
    if (m_settings->digitGroupSpacing == spacing)
        return;

    m_settings->digitGroupSpacing = spacing;
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (!window)
            continue;
        emit window->syntaxHighlightingChanged();
        window->refreshStateResult();
    }
}

void MainWindow::setMultiplicationSign(char style)
{
    if (!MultiplicationSign::isValidStyle(style) || m_settings->multiplicationSign == style)
        return;

    m_settings->multiplicationSign = style;
    MultiplicationSign::setRuntimeStyle(style);
    refreshLivePreviewsInAllWindows();
}

void MainWindow::increaseDisplayFontPointSize()
{
    if (m_workspace->activeDisplay == nullptr)
        return;
    m_workspace->activeDisplay->increaseFontPointSize();
    setDisplayFont(m_workspace->activeDisplay->font());
}

void MainWindow::decreaseDisplayFontPointSize()
{
    if (m_workspace->activeDisplay == nullptr)
        return;
    m_workspace->activeDisplay->decreaseFontPointSize();
    setDisplayFont(m_workspace->activeDisplay->font());
}

void MainWindow::showLanguageChooserDialog()
{
    const QList<QPair<QString, QString>> languages = availableLanguages();
    QString defaultKey = tr("System Default");
    QStringList keys(defaultKey);
    int current = 0;
    for (int i = 0; i < languages.size(); ++i) {
        keys.append(languages.at(i).first);
        if (languages.at(i).second == m_settings->language)
            current = i + 1;
    }

    bool ok;
    QString langName = QInputDialog::getItem(this, tr("Language"), tr("Select the language:"),
        keys, current, false, &ok);
    if (ok && !langName.isEmpty()) {
        const int index = keys.indexOf(langName);
        setLanguage(index > 0 ? languages.at(index - 1).second : QStringLiteral("C"));
    }
}

void MainWindow::setLanguage(const QString& language)
{
    if (m_settings->language == language)
        return;
    m_settings->language = language;
    emit languageChanged();
}
