// SPDX-FileCopyrightText: 2007-2020, 2022, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/mainwindow/mainwindowworkspace.h"

#include "core/session/session.h"
#include "base/startupdiagnostics.h"
#include "gui/docks/bookdock.h"
#include "gui/docks/dockappearance.h"
#include "gui/editor/editor.h"
#include "gui/docks/expressionpreviewdock.h"
#include "gui/docks/genericdock.h"
#include "gui/docks/manualwidget.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/mainwindow/mainwindowcontrols.h"
#include "gui/mainwindow/mainwindowdocklayout.h"
#include "gui/mainwindow/mainwindowregistry.h"
#include "gui/theme/menustyleutils.h"
#include "gui/plots/plotcanvas.h"
#include "gui/plots/plotswidget.h"
#include "gui/display/resultdisplay.h"
#include "gui/docks/sessionpanewidgets.h"
#include "gui/docks/splittertreeutils.h"
#include "gui/theme/themeappearance.h"
#include "gui/theme/tooltipstyleutils.h"
#include "gui/theme/uiconfig.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

#include <limits>
#include <utility>

using MainWindowRegistry::allMainWindows;
using SessionPaneWidgets::SessionPane;
using SessionPaneWidgets::SessionTabBar;
using SessionPaneWidgets::deletePaneAfterSessionTabDrag;
using SessionPaneWidgets::paneWidgetForDisplay;
using ThemeAppearance::GeneratedThemeSurfaces;
using ThemeAppearance::ThemeSurfaceColors;
using ThemeAppearance::applyEditorCompletionAppearance;
using ThemeAppearance::applyThemeBackgroundRoleToWidget;
using ThemeAppearance::generatedSurfaceColors;
using ThemeAppearance::resultToolTipTheme;
using ThemeAppearance::themeSurfaceForShadeIndex;
using WorkspaceFocus::windowFocus;

namespace WorkspaceFocus {

WindowFocusState& windowFocus()
{
    static WindowFocusState state;
    return state;
}

bool WindowFocusState::dockTextInputFocusTransferInProgress() const
{
    return dockTextInputFocusTransferDepth > 0;
}

int WindowFocusState::setPendingDockTextInputFocusTarget(QWidget* target)
{
    pendingDockTextInputFocusTarget = target;
    return ++pendingDockTextInputGeneration;
}

int WindowFocusState::setPendingDockFocusTarget(QWidget* target)
{
    pendingDockFocusTarget = target;
    return ++pendingDockFocusGeneration;
}

void WindowFocusState::cancelWindowActivationRestore()
{
    pendingActivationEditor = nullptr;
    pendingActivationFocus = nullptr;
    ++activationGeneration;
}

} // namespace WorkspaceFocus

namespace {

QIcon privateSessionIcon(const QColor& color)
{
    QPixmap pixmap(32, 32);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(color, 2.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    QPainterPath shield;
    shield.moveTo(16, 3);
    shield.lineTo(27, 7);
    shield.lineTo(26, 17);
    shield.cubicTo(25, 23, 20, 27, 16, 29);
    shield.cubicTo(12, 27, 7, 23, 6, 17);
    shield.lineTo(5, 7);
    shield.closeSubpath();
    painter.drawPath(shield);
    return QIcon(pixmap);
}

class DockTextInputFocusTransferGuard {
public:
    DockTextInputFocusTransferGuard()
    {
        ++windowFocus().dockTextInputFocusTransferDepth;
    }

    ~DockTextInputFocusTransferGuard()
    {
        --windowFocus().dockTextInputFocusTransferDepth;
    }
};

} // namespace

MainWindowWorkspace::~MainWindowWorkspace()
{
    qDeleteAll(loadedSessions);
}

void MainWindowWorkspace::bindActivePane(ResultDisplay* display, Editor* editor, bool preserveCopySource)
{
    activeDisplay = display;
    activeEditor = editor;
    // Selection signals may choose a copy source before activating the pane.
    if (!preserveCopySource || (copyWidget != display && copyWidget != editor))
        copyWidget = editor;
    m_window.showActiveEditorValueInBitfield();
}

QList<ResultDisplay*> MainWindowWorkspace::splitPaneDisplays() const
{
    QList<ResultDisplay*> displays;
    if (splitContainer == nullptr)
        return displays;

    const auto collectDisplays = [&displays](QWidget* widget, const auto& collectDisplaysRef) -> void {
        if (widget == nullptr)
            return;
        if (ResultDisplay* display = qobject_cast<ResultDisplay*>(widget)) {
            displays.append(display);
            return;
        }
        if (QSplitter* splitter = qobject_cast<QSplitter*>(widget)) {
            for (int i = 0; i < splitter->count(); ++i)
                collectDisplaysRef(splitter->widget(i), collectDisplaysRef);
            return;
        }
        const QList<ResultDisplay*> childDisplays = widget->findChildren<ResultDisplay*>();
        for (ResultDisplay* display : childDisplays)
            displays.append(display);
    };
    collectDisplays(splitContainer, collectDisplays);
    return displays;
}

QList<Editor*> MainWindowWorkspace::splitPaneEditors() const
{
    QList<Editor*> editors;
    for (ResultDisplay* display : splitPaneDisplays()) {
        QWidget* pane = display->parentWidget();
        if (Editor* editor = pane ? pane->findChild<Editor*>() : nullptr)
            editors.append(editor);
    }
    return editors;
}

QStringList MainWindowWorkspace::paneSessionNames(ResultDisplay* display) const
{
    QStringList names = paneTabs.value(display);
    if (names.isEmpty()) {
        const QString activeName = currentTabs.value(display);
        if (!activeName.isEmpty())
            names.append(activeName);
    }
    return names;
}

ResultDisplay* MainWindowWorkspace::tabBarDisplay(QTabBar* tabBar) const
{
    return tabBarDisplays.value(tabBar, nullptr);
}

QTabBar* MainWindowWorkspace::displayTabBar(ResultDisplay* display) const
{
    return paneTabBars.value(display, nullptr);
}

void MainWindowWorkspace::normalizeSplitContainerTree()
{
    normalizeSplitterTree(splitContainer);
}

void MainWindowWorkspace::captureVisibleSessionViewports()
{
    for (ResultDisplay* display : splitPaneDisplays()) {
        if (display == nullptr)
            continue;

        QString sessionName = currentTabs.value(display);
        if (sessionName.isEmpty() && display->session() != nullptr)
            sessionName = display->session()->key();
        if (sessionName.isEmpty())
            continue;

        viewportAnchors.insert(sessionName, display->viewportTopAnchor());
        QScrollBar* bar = display->verticalScrollBar();
        const int scrollValue = bar->value() == bar->maximum()
            ? (std::numeric_limits<int>::max)()
            : bar->value();
        scrollValues.insert(sessionName, scrollValue);
    }
}

void MainWindowWorkspace::restoreVisibleSessionViewports()
{
    StartupDiagnostics::Scope timing("Restore visible history viewports");
    for (ResultDisplay* display : splitPaneDisplays()) {
        if (display == nullptr)
            continue;

        QString sessionName = currentTabs.value(display);
        if (sessionName.isEmpty() && display->session() != nullptr)
            sessionName = display->session()->key();
        if (sessionName.isEmpty())
            continue;

        const QPair<int, int> anchor = viewportAnchors.value(sessionName, qMakePair(-1, 0));
        const int scrollValue = scrollValues.value(sessionName, -1);
        if (anchor.first >= 0)
            display->restoreViewportTopAnchor(anchor);
        if (scrollValue >= 0)
            display->restoreScrollValue(scrollValue);
    }
}

void MainWindowWorkspace::captureEditorTextInCurrentSession()
{
    if (activeEditor == nullptr)
        return;

    Session* session = nullptr;
    if (activeDisplay != nullptr) {
        const QString paneSessionName = currentTabs.value(activeDisplay);
        session = loadedSessions.value(paneSessionName, nullptr);
    }
    if (session == nullptr)
        session = activeSession;
    if (session == nullptr || session->isPlot())
        return;

    session->setEditorText(activeEditor->text());
}

QWidget* MainWindowWorkspace::createEditorDisplayPane(ResultDisplay* display, Editor* editor)
{
    QObject::connect(editor, &Editor::constantSearchVisibilityChanged,
            &m_window, &MainWindow::updatePaneEditorCursorVisibility);
    QObject::connect(editor, &Editor::constantSearchFocusRequested, &m_window, [this, display, editor]() {
        // Finishing the picker is explicit pane-selection intent. Native focus
        // restoration may have briefly activated a dock input while it was open.
        windowFocus().setPendingDockFocusTarget(nullptr);
        setActiveEditorDisplayPane(display, editor, true);
    });

    const GeneratedThemeSurfaces surfaces = generatedSurfaceColors(m_window.m_settings);
    SessionPane* pane = new SessionPane(splitContainer);
    applyThemeBackgroundRoleToWidget(pane, surfaces.result.background);
    QVBoxLayout* layout = new QVBoxLayout(pane);
    layout->setSpacing(0);
    layout->setContentsMargins(0, 0, 0, 0);

    QWidget* tabBarRow = new QWidget(pane);
    tabBarRow->setObjectName(QStringLiteral("SessionTabBarRow"));
    // The tab strip styles its parent. Give it the final row immediately so
    // construction does not install a temporary stylesheet on the whole pane.
    SessionTabBar* tabBar = new SessionTabBar(tabBarRow);
    tabBar->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    // Let tab labels elide to make room for the new tab button in narrow panes.
    tabBar->setMinimumWidth(1);

    QHBoxLayout* tabBarRowLayout = new QHBoxLayout(tabBarRow);
    tabBarRowLayout->setSpacing(0);
    tabBarRowLayout->setContentsMargins(0, 0, 0, 0);
    tabBarRowLayout->addWidget(tabBar);
    auto* addTab = new QToolButton(tabBarRow);
    addTab->setObjectName(QStringLiteral("NewSessionButton"));
    addTab->setText(QStringLiteral("+"));
    addTab->setAutoRaise(true);
    addTab->setFixedSize(26, 26);
    addTab->setFocusPolicy(Qt::TabFocus);
    QObject::connect(addTab, &QToolButton::clicked, &m_window, [this, display, editor]() {
        windowFocus().setPendingDockFocusTarget(nullptr);
        setActiveEditorDisplayPane(display, editor, true);
        m_window.showNewSessionDialog();
    });
    tabBarRowLayout->addWidget(addTab);
    tabBarRowLayout->addStretch(1);

    QStackedWidget* stack = new QStackedWidget(pane);
    applyThemeBackgroundRoleToWidget(stack, surfaces.result.background);
    QWidget* page = new QWidget(stack);
    applyThemeBackgroundRoleToWidget(page, surfaces.result.background);
    display->setThemeSurfaceColor(surfaces.result.background);
    const ToolTipStyleUtils::PopupTheme resultToolTip = resultToolTipTheme(surfaces);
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
    editor->setThemeSurfaceColor(surfaces.editorAndLists.background,
                                 surfaces.result.background);
    applyEditorCompletionAppearance(editor, surfaces);
    editor->rehighlight();
    QVBoxLayout* pageLayout = new QVBoxLayout(page);
    pageLayout->setSpacing(0);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->addWidget(display);
    pageLayout->addWidget(editor);
    stack->addWidget(page);

    layout->addWidget(tabBarRow);
    layout->addWidget(stack, 1);

    paneTabBars.insert(display, tabBar);
    tabBarDisplays.insert(tabBar, display);

    QObject::connect(tabBar, &QTabBar::currentChanged, &m_window, [this, tabBar, display, editor](int index) {
        if (index < 0)
            return;
        windowFocus().pendingTabDisplay = display;
        windowFocus().pendingTabEditor = editor;
        setActiveEditorDisplayPane(display, editor, true);
        switchPaneToSession(display, tabBar->sessionKey(index));
        QPointer<ResultDisplay> pendingDisplay(display);
        QPointer<Editor> pendingEditor(editor);
        QTimer::singleShot(0, &m_window, [pendingDisplay, pendingEditor]() {
            if (windowFocus().pendingTabDisplay == pendingDisplay
                && windowFocus().pendingTabEditor == pendingEditor) {
                windowFocus().pendingTabDisplay = nullptr;
                windowFocus().pendingTabEditor = nullptr;
            }
        });
        tabBar->refreshCloseButtons();
    });
    tabBar->tabActivated = [this, display, editor](const QString& sessionName) {
        windowFocus().pendingTabDisplay = display;
        windowFocus().pendingTabEditor = editor;
        setActiveEditorDisplayPane(display, editor, true);
        switchPaneToSession(display, sessionName);
        QPointer<ResultDisplay> pendingDisplay(display);
        QPointer<Editor> pendingEditor(editor);
        QTimer::singleShot(0, &m_window, [pendingDisplay, pendingEditor]() {
            if (windowFocus().pendingTabDisplay == pendingDisplay
                && windowFocus().pendingTabEditor == pendingEditor) {
                windowFocus().pendingTabDisplay = nullptr;
                windowFocus().pendingTabEditor = nullptr;
            }
        });
    };
    QObject::connect(tabBar, &QTabBar::tabMoved, &m_window, [this, tabBar, display](int, int) {
        QStringList names;
        for (int i = 0; i < tabBar->count(); ++i)
            names.append(tabBar->sessionKey(i));
        paneTabs.insert(display, names);
        m_window.saveSessionLayout(false);
    });
    QObject::connect(tabBar, &QTabBar::tabBarDoubleClicked, &m_window, [this, tabBar, display, editor](int index) {
        if (index < 0 || index >= tabBar->count())
            return;
        setActiveEditorDisplayPane(display, editor);
        switchPaneToSession(display, tabBar->sessionKey(index));
        m_window.showRenameSessionDialog();
    });
    tabBar->tabContextMenuRequested = [this, display, editor](const QString& sessionName, const QPoint& globalPos) {
        if (!switchPaneToSession(display, sessionName))
            return;

        QMenu menu(&m_window);
        QAction* renameSessionAction = menu.addAction(MainWindow::tr("Rename..."));
        QAction* duplicateSessionAction = menu.addAction(MainWindow::tr("Clone..."));
        QAction* convertPrivacyAction = activeSession->isPlot() ? nullptr : menu.addAction(activeSession->isPrivate()
            ? MainWindow::tr("Keep") : MainWindow::tr("Make Private..."));
        QAction* closeSessionAction = menu.addAction(MainWindow::tr("Close Tab"));
        menu.addSeparator();
        QAction* newSessionAction = menu.addAction(MainWindow::tr("New Tab"));
        QAction* newPlotAction = menu.addAction(MainWindow::tr("New Plot Tab"));
        QAction* newPrivateAction = menu.addAction(MainWindow::tr("New Private Tab"));
        QAction* openSessionAction = menu.addAction(MainWindow::tr("Open..."));
        QAction* reopenSessionAction = menu.addAction(MainWindow::tr("Reopen Closed Tab"));
        reopenSessionAction->setEnabled(!closedSessionTabs.isEmpty());
        menu.addSeparator();
        menu.addAction(m_window.m_controls->actions.sessionImport);
        QMenu* exportMenu = menu.addMenu(m_window.m_controls->menus.sessionExport->title());
        exportMenu->addAction(m_window.m_controls->actions.sessionExportJson);
        exportMenu->addAction(m_window.m_controls->actions.sessionExportPlainText);
        exportMenu->addAction(m_window.m_controls->actions.sessionExportHtml);
        QMenu* mathMlMenu = exportMenu->addMenu(m_window.m_controls->menus.sessionExportMathMl->title());
        mathMlMenu->addAction(m_window.m_controls->actions.sessionExportMathMlPrint);
        mathMlMenu->addAction(m_window.m_controls->actions.sessionExportMathMlTheme);
        exportMenu->addAction(m_window.m_controls->actions.sessionExportLatex);
        exportMenu->addAction(m_window.m_controls->actions.sessionExportPdf);
        menu.addSeparator();
        QMenu* splitMenu = menu.addMenu(MainWindow::tr("Split"));
        QAction* splitLeftAction = splitMenu->addAction(MainWindow::tr("Left"));
        QAction* splitRightAction = splitMenu->addAction(MainWindow::tr("Right"));
        QAction* splitUpAction = splitMenu->addAction(MainWindow::tr("Up"));
        QAction* splitDownAction = splitMenu->addAction(MainWindow::tr("Down"));
        QAction* closePaneAction = menu.addAction(MainWindow::tr("Close Pane"));
        menu.addSeparator();
        QAction* clearSessionAction = menu.addAction(activeSession->isPlot()
            ? MainWindow::tr("Clear Expressions") : MainWindow::tr("Clear History"));
        QAction* deleteSessionAction = menu.addAction(MainWindow::tr("Delete"));

        MenuStyle::apply(&menu);
        QAction* selectedAction = menu.exec(globalPos);
        if (selectedAction == nullptr)
            return;

        setActiveEditorDisplayPane(display, editor);
        if (selectedAction == newSessionAction)
            m_window.showNewSessionDialog();
        else if (selectedAction == newPlotAction)
            m_window.newPlotTab();
        else if (selectedAction == newPrivateAction)
            m_window.showNewPrivateSession();
        else if (selectedAction == convertPrivacyAction)
            m_window.convertSessionPrivacy();
        else if (selectedAction == openSessionAction)
            m_window.showOpenSessionDialog();
        else if (selectedAction == reopenSessionAction)
            m_window.restoreClosedSessionTab();
        else if (selectedAction == duplicateSessionAction)
            m_window.showDuplicateSessionDialog();
        else if (selectedAction == splitLeftAction)
            m_window.splitActivePaneLeft();
        else if (selectedAction == splitRightAction)
            m_window.splitActivePaneRight();
        else if (selectedAction == splitUpAction)
            m_window.splitActivePaneUp();
        else if (selectedAction == splitDownAction)
            m_window.splitActivePaneDown();
        else if (selectedAction == renameSessionAction)
            m_window.showRenameSessionDialog();
        else if (selectedAction == clearSessionAction)
            m_window.clearHistory();
        else if (selectedAction == closeSessionAction && switchPaneToSession(display, sessionName))
            m_window.closeCurrentSession();
        else if (selectedAction == closePaneAction)
            m_window.closeCurrentPane();
        else if (selectedAction == deleteSessionAction && switchPaneToSession(display, sessionName))
            m_window.deleteCurrentSession();
    };
    tabBar->sessionTabDropped = [this, tabBar](SessionTabBar* sourceTabBar, const QString& sessionName, int targetIndex) {
        m_window.moveSessionTab(sourceTabBar, tabBar, sessionName, targetIndex);
    };
    tabBar->sourceMainWindow = [this]() { return &m_window; };
    tabBar->sessionTabDetached = [this, tabBar](const QString& sessionName, const QPoint& globalPos) {
        m_window.detachSessionTab(tabBar, sessionName, globalPos);
    };
    tabBar->tabCloseRequested = [this, display](const QString& sessionName) {
        if (switchPaneToSession(display, sessionName))
            m_window.closeCurrentSession();
    };
    pane->sessionTabDroppedOnPane = [this, display](SessionTabBar* sourceTabBar, const QString& sessionName, const QPoint& panePos) {
        m_window.moveSessionTabToPane(sourceTabBar, display, sessionName, panePos);
    };
    pane->shouldShowOverlayForDrag = [this, display](SessionTabBar* sourceTabBar) {
        ResultDisplay* sourceDisplay = tabBarDisplay(sourceTabBar);
        if (sourceDisplay == nullptr || sourceDisplay != display)
            return true;
        return paneSessionNames(sourceDisplay).size() > 1;
    };
    pane->paneActivated = [this, display, editor]() {
        setActiveEditorDisplayPane(display, editor);
    };
    pane->watchDropTarget(stack);
    pane->setOverlayAreaWidget(stack);
    pane->watchDropTarget(page);
    pane->watchDropTarget(display);
    pane->watchDropTarget(display->viewport());
    pane->watchDropTarget(editor);
    pane->watchDropTarget(editor->viewport());

    return pane;
}

void MainWindowWorkspace::configureEditorDisplayPane(ResultDisplay* display, Editor* editor)
{
    if (display == nullptr || editor == nullptr)
        return;

    editor->installEventFilter(&m_window);
    editor->viewport()->installEventFilter(&m_window);

    QObject::connect(editor, &Editor::textChanged, &m_window, [this, display, editor]() {
        // Programmatic text changes in an inactive pane must not make that pane
        // active. Real editor input activates the pane through the mouse/key/input
        // event path before the text changes.
        if (editor == activeEditor
            || editor->hasFocus()
            || editor->viewport()->hasFocus()) {
            setActiveEditorDisplayPane(display, editor);
        }
    });
    QObject::connect(editor, &Editor::returnPressed, &m_window, [this, display, editor]() {
        setActiveEditorDisplayPane(display, editor);
        m_window.evaluateEditorExpression();
    });
    QObject::connect(editor, &Editor::bulkEvaluationStarted, &m_window, &MainWindow::handleBulkEvaluationStarted);
    QObject::connect(editor, &Editor::bulkEvaluationFinished, &m_window, &MainWindow::handleBulkEvaluationFinished);
    QObject::connect(editor, &Editor::escapePressed, &m_window, [this, display, editor]() {
        setActiveEditorDisplayPane(display, editor);
        m_window.handleEditorEscapePressed();
    });
    QObject::connect(editor, &Editor::selectionChanged, &m_window, [this, display, editor]() {
        setActiveEditorDisplayPane(display, editor);
        m_window.handleEditorSelectionChange();
    });
    QObject::connect(editor, &Editor::autoCalcDisabled, &m_window, [this, editor]() {
        if (editor == activeEditor)
            m_window.hideStateLabel();
    });
    QObject::connect(editor, &Editor::autoCalcMessageAvailable, &m_window, &MainWindow::handleAutoCalcMessageAvailable);
    QObject::connect(editor, &Editor::autoCalcQuantityAvailable, &m_window, &MainWindow::handleAutoCalcQuantityAvailable);
    QObject::connect(editor, &Editor::shiftDownPressed, &m_window, &MainWindow::decreaseDisplayFontPointSize);
    QObject::connect(editor, &Editor::shiftUpPressed, &m_window, &MainWindow::increaseDisplayFontPointSize);
    QObject::connect(editor, &Editor::controlPageUpPressed, display, &ResultDisplay::scrollToTop);
    QObject::connect(editor, &Editor::controlPageDownPressed, display, &ResultDisplay::scrollToBottom);
    QObject::connect(editor, &Editor::shiftPageUpPressed, display, &ResultDisplay::scrollLineUp);
    QObject::connect(editor, &Editor::shiftPageDownPressed, display, &ResultDisplay::scrollLineDown);
    QObject::connect(editor, &Editor::pageUpPressed, display, &ResultDisplay::scrollPageUp);
    QObject::connect(editor, &Editor::pageDownPressed, display, &ResultDisplay::scrollPageDown);
    QObject::connect(editor, &Editor::textChanged, &m_window, [this, editor]() {
        if (editor == activeEditor
            || editor->hasFocus()
            || editor->viewport()->hasFocus()) {
            m_window.handleEditorTextChange();
        }
    });
    QObject::connect(editor, &Editor::copyAvailable, &m_window, &MainWindow::handleCopyAvailable);
    QObject::connect(editor, &Editor::undoAvailable, &m_window, &MainWindow::syncEditMenuActionState);
    QObject::connect(editor, &Editor::redoAvailable, &m_window, &MainWindow::syncEditMenuActionState);
    QObject::connect(editor, &Editor::copySequencePressed, &m_window, &MainWindow::copy);
    QObject::connect(&m_window, &MainWindow::historyChanged, editor, &Editor::updateHistory);

    QObject::connect(display, &ResultDisplay::clicked, &m_window, [this, display, editor]() {
        setActiveEditorDisplayPane(display, editor, true);
        m_window.hideStateLabel();
    });
    QObject::connect(display, &ResultDisplay::copyAvailable, &m_window, &MainWindow::handleCopyAvailable);
    QObject::connect(display, &ResultDisplay::expressionSelected, &m_window, [this, display, editor](const QString& text) {
        setActiveEditorDisplayPane(display, editor, true);
        m_window.insertHistoryExpressionIntoEditor(text);
    });
    QObject::connect(display, &ResultDisplay::editHistoryEntryRequested, &m_window, &MainWindow::startHistoryEntryEdit);
    QObject::connect(display, &ResultDisplay::insertHistoryExpressionRequested, &m_window, &MainWindow::insertHistoryExpressionAbove);
    QObject::connect(display, &ResultDisplay::moveHistoryEntryRequested, &m_window, &MainWindow::moveHistoryEntry);
    QObject::connect(display, &ResultDisplay::editorFocusRequested, editor, [editor]() {
        editor->setFocus(Qt::ShortcutFocusReason);
    });
    QObject::connect(display, &ResultDisplay::editHistoryEntryContextRequested, &m_window, &MainWindow::editHistoryEntryContext);
    QObject::connect(display, &ResultDisplay::cancelHistoryEditRequested, &m_window, &MainWindow::cancelHistoryEntryEdit);
    QObject::connect(display, &ResultDisplay::removeHistoryEntryRequested, &m_window, &MainWindow::removeHistoryEntryAt);
    QObject::connect(display, &ResultDisplay::removeHistoryEntriesAboveRequested, &m_window, &MainWindow::removeHistoryEntriesAbove);
    QObject::connect(display, &ResultDisplay::removeHistoryEntriesBelowRequested, &m_window, &MainWindow::removeHistoryEntriesBelow);
    QObject::connect(display, &ResultDisplay::newSessionRequested, &m_window, &MainWindow::showNewSessionDialog);
    QObject::connect(display, &ResultDisplay::newPlotRequested, &m_window, &MainWindow::newPlotTab);
    QObject::connect(display, &ResultDisplay::newPrivateSessionRequested, &m_window, &MainWindow::showNewPrivateSession);
    QObject::connect(display, &ResultDisplay::convertSessionPrivacyRequested, &m_window, &MainWindow::convertSessionPrivacy);
    QObject::connect(display, &ResultDisplay::openSessionRequested, &m_window, &MainWindow::showOpenSessionDialog);
    QObject::connect(display, &ResultDisplay::importSessionRequested, &m_window, &MainWindow::showSessionImportDialog);
    QObject::connect(display, &ResultDisplay::exportSessionJsonRequested, &m_window, &MainWindow::exportJson);
    QObject::connect(display, &ResultDisplay::exportSessionPlainTextRequested, &m_window, &MainWindow::exportPlainText);
    QObject::connect(display, &ResultDisplay::exportSessionHtmlRequested, &m_window, &MainWindow::exportHtml);
    QObject::connect(display, &ResultDisplay::exportSessionMathMlRequested, &m_window, [this, display](bool useCurrentTheme) {
        m_window.exportMathMl(display, useCurrentTheme);
    });
    QObject::connect(display, &ResultDisplay::exportSessionLatexRequested, &m_window, [this, display]() {
        m_window.exportDocument(display, MainWindow::DocumentExport::Latex);
    });
    QObject::connect(display, &ResultDisplay::exportSessionPdfRequested, &m_window, [this, display]() {
        m_window.exportDocument(display, MainWindow::DocumentExport::Pdf);
    });
    QObject::connect(display, &ResultDisplay::duplicateSessionRequested, &m_window, &MainWindow::showDuplicateSessionDialog);
    QObject::connect(display, &ResultDisplay::splitLeftRequested, &m_window, &MainWindow::splitActivePaneLeft);
    QObject::connect(display, &ResultDisplay::splitRightRequested, &m_window, &MainWindow::splitActivePaneRight);
    QObject::connect(display, &ResultDisplay::splitUpRequested, &m_window, &MainWindow::splitActivePaneUp);
    QObject::connect(display, &ResultDisplay::splitDownRequested, &m_window, &MainWindow::splitActivePaneDown);
    QObject::connect(display, &ResultDisplay::renameSessionRequested, &m_window, &MainWindow::showRenameSessionDialog);
    QObject::connect(display, &ResultDisplay::clearSessionRequested, &m_window, &MainWindow::clearHistory);
    QObject::connect(display, &ResultDisplay::closeSessionRequested, &m_window, &MainWindow::closeCurrentSession);
    QObject::connect(display, &ResultDisplay::closePaneRequested, &m_window, &MainWindow::closeCurrentPane);
    QObject::connect(display, &ResultDisplay::deleteSessionRequested, &m_window, &MainWindow::deleteCurrentSession);
    QObject::connect(display, &ResultDisplay::loadedSessionsMenuRequested, &m_window, &MainWindow::showLoadedSessionsMenu);
    QObject::connect(display, &ResultDisplay::selectionChanged, &m_window, [this, display, editor]() {
        setActiveEditorDisplayPane(display, editor, true);
        m_window.handleDisplaySelectionChange();
    });
    QObject::connect(display, &ResultDisplay::shiftWheelUp, &m_window, &MainWindow::increaseDisplayFontPointSize);
    QObject::connect(display, &ResultDisplay::shiftWheelDown, &m_window, &MainWindow::decreaseDisplayFontPointSize);
    QObject::connect(display, &ResultDisplay::controlWheelUp, &m_window, &MainWindow::increaseDisplayFontPointSize);
    QObject::connect(display, &ResultDisplay::controlWheelDown, &m_window, &MainWindow::decreaseDisplayFontPointSize);
    QObject::connect(display, &ResultDisplay::shiftControlWheelDown, &m_window, &MainWindow::decreaseOpacity);
    QObject::connect(display, &ResultDisplay::shiftControlWheelUp, &m_window, &MainWindow::increaseOpacity);
    QObject::connect(&m_window, &MainWindow::historyChanged, display, &ResultDisplay::refresh);
    QObject::connect(&m_window, &MainWindow::radixCharacterChanged, display, &ResultDisplay::refresh);
    QObject::connect(&m_window, &MainWindow::radixCharacterChanged, editor, &Editor::refreshAutoCalc);
    QObject::connect(&m_window, &MainWindow::angleUnitChanged, editor, &Editor::refreshAutoCalc);
    QObject::connect(&m_window, &MainWindow::complexNumbersChanged, display, &ResultDisplay::refreshLastHistoryEntry);
    QObject::connect(&m_window, &MainWindow::complexNumbersChanged, editor, &Editor::refreshAutoCalc);
    QObject::connect(&m_window, &MainWindow::resultFormatChanged, display, &ResultDisplay::refreshLastHistoryEntry);
    QObject::connect(&m_window, &MainWindow::resultFormatChanged, editor, &Editor::refreshAutoCalc);
    QObject::connect(&m_window, &MainWindow::resultPrecisionChanged, display, &ResultDisplay::refreshLastHistoryEntry);
    QObject::connect(&m_window, &MainWindow::resultPrecisionChanged, editor, &Editor::refreshAutoCalc);
    QObject::connect(&m_window, &MainWindow::colorSchemeChanged, display, &ResultDisplay::rehighlight);
    QObject::connect(&m_window, &MainWindow::colorSchemeChanged, editor, &Editor::rehighlight);
    QObject::connect(&m_window, &MainWindow::syntaxHighlightingChanged, display, &ResultDisplay::rehighlight);
    QObject::connect(&m_window, &MainWindow::syntaxHighlightingChanged, editor, &Editor::rehighlight);
}

void MainWindowWorkspace::setActiveEditorDisplayPane(ResultDisplay* display, Editor* editor, bool forceEditorFocus)
{
    if (display == nullptr || editor == nullptr || !paneTabBars.contains(display))
        return;

    if (forceEditorFocus) {
        windowFocus().cancelWindowActivationRestore();
        windowFocus().setPendingDockTextInputFocusTarget(nullptr);
    }

    const bool dockWidgetHasFocus = !forceEditorFocus
        && windowFocus().pendingDockFocusTarget != nullptr;
    const bool dockTextInputHasFocus = !forceEditorFocus
        && (m_window.isDockTextInput(QApplication::focusWidget())
            || windowFocus().pendingDockTextInputFocusTarget != nullptr);
    if (dockWidgetHasFocus || dockTextInputHasFocus) {
        windowFocus().activeDisplay = nullptr;
        windowFocus().activeEditor = nullptr;
        return;
    } else {
        windowFocus().activeDisplay = display;
        windowFocus().activeEditor = editor;
    }
    if (windowFocus().activatingPane)
        return;

    windowFocus().activatingPane = true;
    struct ActivationGuard {
        ~ActivationGuard()
        {
            windowFocus().activatingPane = false;
        }
    } activationGuard;

    if (activeDisplay != display || activeEditor != editor) {
        const QString sessionName = currentTabs.value(display);
        Session* paneSession = loadedSessions.value(sessionName, nullptr);
        const bool switchingSession = paneSession != nullptr && paneSession != activeSession;
        const bool previousSessionIsLoaded =
            activeSession != nullptr && loadedSessions.values().contains(activeSession);
        if (previousSessionIsLoaded) {
            if (m_window.m_sessionSavePending)
                m_window.flushPendingSessionSave();
            captureEditorTextInCurrentSession();
            if (!activeSession->isPlot() && activeDisplay != nullptr
                    && currentTabs.value(activeDisplay) == activeSession->key()) {
                viewportAnchors.insert(activeSession->key(), activeDisplay->viewportTopAnchor());
                QScrollBar* bar = activeDisplay->verticalScrollBar();
                const int scrollValue = bar->value() == bar->maximum()
                    ? (std::numeric_limits<int>::max)()
                    : bar->value();
                scrollValues.insert(activeSession->key(), scrollValue);
            }
        } else {
            captureEditorTextInCurrentSession();
        }
        if (switchingSession)
            activeSession = nullptr;

        bindActivePane(display, editor, true);

        if (paneSession != nullptr && paneSession != activeSession)
            m_window.activateSession(paneSession);
        if (m_window.m_dockLayout->docks.expressionPreview)
            m_window.m_dockLayout->docks.expressionPreview->scheduleRefresh();
    }
    if (auto* plot = plotPages.value(activeSession).data()) {
        if (forceEditorFocus || !plot->isAncestorOf(QApplication::focusWidget()))
            plot->currentExpression()->setFocus(Qt::OtherFocusReason);
    } else if (!dockWidgetHasFocus && !dockTextInputHasFocus
        && QApplication::activePopupWidget() == nullptr) {
        editor->setFocus(Qt::OtherFocusReason);
        QPointer<Editor> editorGuard(editor);
        QTimer::singleShot(0, &m_window, [this, editorGuard]() {
            if (editorGuard != nullptr
                && activeEditor == editorGuard && !plotInput()
                && (activeDisplay == nullptr || !activeDisplay->hasFocus())
                && windowFocus().activeEditor == editorGuard
                && windowFocus().pendingDockFocusTarget == nullptr
                && windowFocus().pendingDockTextInputFocusTarget == nullptr
                && QApplication::activePopupWidget() == nullptr) {
                editorGuard->setFocus(Qt::OtherFocusReason);
            }
        });
    }
    m_window.updatePaneEditorCursorVisibility();
    m_window.updateActiveSessionPaneTabColor();
    m_window.syncEditMenuActionState();
    if (!dockWidgetHasFocus && !dockTextInputHasFocus && m_window.m_widgets.state != nullptr && m_window.m_widgets.state->isVisible())
        m_window.layoutStateLabel();
}

bool MainWindowWorkspace::switchPaneToSession(ResultDisplay* display, const QString& name)
{
    if (m_window.m_shutdownStateSaved)
        return false;
    if (display == nullptr || name.isEmpty())
        return false;
    if (!paneTabBars.contains(display) || !paneSessionNames(display).contains(name))
        return false;

    Session* session = loadedSessions.value(name, nullptr);
    if (session == nullptr)
        return false;

    QWidget* page = display->parentWidget();
    Editor* editor = page ? page->findChild<Editor*>(QString(), Qt::FindDirectChildrenOnly) : nullptr;
    if (editor == nullptr)
        return false;

    const QString currentName = currentTabs.value(display);
    if (!currentName.isEmpty()
        && currentName.compare(name, Qt::CaseInsensitive) != 0) {
        if (Session* currentSession = loadedSessions.value(currentName); currentSession && !currentSession->isPlot())
            currentSession->setEditorText(editor->text());
    }

    const bool paneAlreadyShowsSession =
        display->session() == session
        && currentTabs.value(display).compare(name, Qt::CaseInsensitive) == 0;

    setActiveEditorDisplayPane(display, editor);
    if (activeDisplay != display)
        return false;
    m_window.activateSession(session);
    if (!paneAlreadyShowsSession && !session->isPlot()) {
        editor->setText(session->editorText());
        editor->setCursorPosition(editor->text().size());
    }
    if (!paneAlreadyShowsSession)
        m_window.updatePaneTabBars();
    return true;
}

bool MainWindowWorkspace::filterFocusNavigation(QObject* o, QEvent* e)
{
    if (e != nullptr && e->type() == QEvent::KeyPress) {
        if (QWidget* widget = qobject_cast<QWidget*>(o);
            widget != nullptr
            && (widget->window() == &m_window || m_window.isDockWidgetDescendant(widget))) {
            QKeyEvent* keyEvent = static_cast<QKeyEvent*>(e);
            if ((m_window.matchesKeyBinding(QStringLiteral("navigationNextFocus"), keyEvent)
                 || m_window.matchesKeyBinding(QStringLiteral("navigationPreviousFocus"), keyEvent))
                && qApp->activeModalWidget() == nullptr
                && qApp->activePopupWidget() == nullptr) {
                if (m_window.matchesKeyBinding(QStringLiteral("navigationPreviousFocus"), keyEvent))
                    m_window.cycleFocusBackward();
                else
                    m_window.cycleFocusForward();
                keyEvent->accept();
                return true;
            }
        }
    }

    return false;
}

bool MainWindowWorkspace::filterSplitterEvent(QObject* o, QEvent* e)
{
    if (qobject_cast<QSplitterHandle*>(o) != nullptr) {
        if (e->type() == QEvent::MouseButtonPress) {
            const QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(e);
            if (mouseEvent->button() == Qt::LeftButton)
                m_window.hideCurrentResultPreview();
        } else if (e->type() == QEvent::MouseMove) {
            const QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(e);
            if (mouseEvent->buttons() & Qt::LeftButton)
                m_window.hideCurrentResultPreview();
        }
        return true;
    }

    return false;
}

std::optional<bool> MainWindowWorkspace::filterInput(QObject* o, QEvent* e)
{
    if (QWidget* widget = qobject_cast<QWidget*>(o); m_window.isDockTextInput(widget)) {
        if (e->type() == QEvent::MouseButtonPress) {
            const int textInputGeneration = windowFocus().setPendingDockTextInputFocusTarget(widget);
            widget->setFocus(Qt::MouseFocusReason);
            m_window.deactivateActiveEditorForTextInputFocus();
            QPointer<QWidget> textInput(widget);
            QTimer::singleShot(0, widget, [textInput, textInputGeneration]() {
                if (textInput != nullptr
                    && windowFocus().pendingDockTextInputGeneration == textInputGeneration
                    && windowFocus().pendingDockTextInputFocusTarget == textInput)
                    textInput->setFocus(Qt::MouseFocusReason);
            });
            QTimer::singleShot(100, widget, [textInput, textInputGeneration]() {
                if (windowFocus().pendingDockTextInputGeneration == textInputGeneration
                    && windowFocus().pendingDockTextInputFocusTarget == textInput) {
                    windowFocus().setPendingDockTextInputFocusTarget(nullptr);
                }
            });
        } else if (e->type() == QEvent::FocusIn && widget->hasFocus()) {
            // Native activation can replay FocusIn for an unfocused dock input.
            // Only real dock focus should clear the active editor and outline.
            m_window.deactivateActiveEditorForTextInputFocus();
            if (QLineEdit* lineEdit = qobject_cast<QLineEdit*>(widget);
                lineEdit && m_window.m_settings->dockAppearance == Settings::DockAppearanceSpeedCrunch)
                DockAppearance::applyDockSearchClearButtonIcon(lineEdit, generatedSurfaceColors(m_window.m_settings), true);
        } else if (e->type() == QEvent::FocusOut) {
            if (QLineEdit* lineEdit = qobject_cast<QLineEdit*>(widget);
                lineEdit && m_window.m_settings->dockAppearance == Settings::DockAppearanceSpeedCrunch)
                DockAppearance::applyDockSearchClearButtonIcon(lineEdit, generatedSurfaceColors(m_window.m_settings), false);
        }
        return false;
    }

    if ((e->type() == QEvent::FocusIn || e->type() == QEvent::MouseButtonPress) && !plotPages.isEmpty()) {
        auto* widget = qobject_cast<QWidget*>(o);
        if (widget && widget->window() == &m_window) {
            for (const auto& plot : std::as_const(plotPages)) {
                if (!plot || !plot->isVisible() || !(plot == widget || plot->isAncestorOf(widget)))
                    continue;
                auto* display = plot->parentWidget()->findChild<ResultDisplay*>();
                if (e->type() == QEvent::MouseButtonPress)
                    windowFocus().cancelWindowActivationRestore();
                if (display && display != activeDisplay) {
                    windowFocus().setPendingDockFocusTarget(nullptr);
                    windowFocus().setPendingDockTextInputFocusTarget(nullptr);
                    setActiveEditorDisplayPane(display, display->parentWidget()->findChild<Editor*>());
                }
                break;
            }
        }
    }
    if (e->type() == QEvent::MouseButtonPress) {
        if (QWidget* widget = qobject_cast<QWidget*>(o)) {
            QDockWidget* dock = m_window.dockWidgetForDescendant(widget);
            if (dock != nullptr) {
                QWidget* focusTarget = dock;
                QLineEdit* search = nullptr;
                QTextBrowser* page = nullptr;
                if (auto* book = m_window.m_dockLayout->docks.book; dock == book) {
                    search = book->searchField();
                    page = book->browser();
                } else if (dock == m_window.m_dockLayout->docks.manual) {
                    auto* manual = m_window.m_dockLayout->docks.manual->widget();
                    search = manual->searchField();
                    page = qobject_cast<QTextBrowser*>(manual->focusProxy());
                }

                const auto* mouse = static_cast<QMouseEvent*>(e);
                if (page != nullptr && mouse->button() == Qt::LeftButton) {
                    windowFocus().cancelWindowActivationRestore();
                    QWidget* viewport = page->viewport();
                    const QPoint pos = viewport->mapFromGlobal(mouse->globalPosition().toPoint());
                    const bool onLink = viewport->rect().contains(pos) && !page->anchorAt(pos).isEmpty();
                    if (onLink || qobject_cast<QAbstractButton*>(widget)) {
                        // Let the link or button decide where focus goes next.
                        windowFocus().setPendingDockFocusTarget(nullptr);
                        windowFocus().setPendingDockTextInputFocusTarget(nullptr);
                        return false;
                    }
                    focusTarget = search;
                } else if (QAbstractItemView* view = m_window.dockItemViewFocusTarget(widget)) {
                    view->setFocusPolicy(Qt::StrongFocus);
                    focusTarget = view;
                } else {
                    dock->setFocusPolicy(Qt::StrongFocus);
                }
                const int focusGeneration = windowFocus().setPendingDockFocusTarget(focusTarget);
                m_window.deactivateActiveEditorForTextInputFocus();
                m_window.hideStateLabel();
                windowFocus().setPendingDockTextInputFocusTarget(nullptr);
                const QColor inactivePrimary = generatedSurfaceColors(m_window.m_settings).primary.background;
                for (Editor* paneEditor : splitPaneEditors()) {
                    if (paneEditor == nullptr)
                        continue;
                    paneEditor->clearFocus();
                    paneEditor->setCustomCursorVisible(false);
                    paneEditor->setThemePrimaryColor(inactivePrimary, false);
                }
                focusTarget->setFocus(Qt::MouseFocusReason);
                QPointer<QWidget> focusTargetGuard(focusTarget);
                const auto restoreDockFocus = [focusTargetGuard, focusGeneration]() {
                    if (focusTargetGuard != nullptr
                        && windowFocus().pendingDockFocusGeneration == focusGeneration
                        && windowFocus().pendingDockFocusTarget == focusTargetGuard)
                        focusTargetGuard->setFocus(Qt::MouseFocusReason);
                };
                QTimer::singleShot(0, focusTarget, restoreDockFocus);
                QTimer::singleShot(50, focusTarget, restoreDockFocus);
                QTimer::singleShot(250, focusTarget, [focusTargetGuard, focusGeneration]() {
                    if (windowFocus().pendingDockFocusGeneration == focusGeneration
                        && windowFocus().pendingDockFocusTarget == focusTargetGuard) {
                        windowFocus().setPendingDockFocusTarget(nullptr);
                    }
                });
            }
        }
    }

    Editor* filteredEditor = qobject_cast<Editor*>(o);
    if (filteredEditor == nullptr) {
        if (QWidget* widget = qobject_cast<QWidget*>(o))
            filteredEditor = qobject_cast<Editor*>(widget->parentWidget());
    }
    if (Editor* editor = filteredEditor) {
        // Every main window filters application-wide events. Input in another
        // window must not replace this window's active editor/display pointers.
        if (editor->window() != &m_window)
            return false;

        // Recalling wrapped input can move the editor after its result appears.
        // Keep the preview above the editor as the pane layout catches up.
        if (o == editor && editor == activeEditor
            && (e->type() == QEvent::Move || e->type() == QEvent::Resize)
            && m_window.m_widgets.state != nullptr && m_window.m_widgets.state->isVisible()) {
            m_window.layoutStateLabel();
        }

        if (e->type() == QEvent::FocusIn && windowFocus().pendingDockFocusTarget != nullptr) {
            // A dock click is explicit focus intent. Handle it before editor
            // completion focus recovery, otherwise a pending completion owner can
            // pull focus back to an editor and make dock selection use stale pane
            // state.
            QPointer<QWidget> focusTarget(windowFocus().pendingDockFocusTarget);
            editor->clearFocus();
            QTimer::singleShot(0, focusTarget, [focusTarget]() {
                if (focusTarget != nullptr)
                    focusTarget->setFocus(Qt::MouseFocusReason);
            });
            return true;
        }
        if (e->type() == QEvent::FocusIn && windowFocus().pendingDockTextInputFocusTarget != nullptr) {
            QPointer<QWidget> textInput(windowFocus().pendingDockTextInputFocusTarget);
            QTimer::singleShot(0, textInput, [textInput]() {
                if (textInput != nullptr)
                    textInput->setFocus(Qt::MouseFocusReason);
            });
            return true;
        }
        if (Editor* completionOwner = Editor::completionMouseSelectionOwner()) {
            if (editor != completionOwner
                && (e->type() == QEvent::FocusIn || e->type() == QEvent::MouseButtonPress)) {
                QPointer<Editor> owner(completionOwner);
                QTimer::singleShot(0, completionOwner, [owner]() {
                    if (owner != nullptr) {
                        owner->window()->activateWindow();
                        owner->setFocus(Qt::OtherFocusReason);
                        owner->viewport()->setFocus(Qt::OtherFocusReason);
                    }
                });
                return true;
            }
        }
        if (windowFocus().dockTextInputFocusTransferInProgress() && e->type() == QEvent::FocusIn)
            return false;
        if (e->type() == QEvent::KeyPress) {
            QKeyEvent* keyEvent = static_cast<QKeyEvent*>(e);
            if (keyEvent->key() == Qt::Key_Escape
                && m_window.m_widgets.state->isVisible()
                && m_window.m_stateShowsCurrentResult) {
                m_window.m_currentResultPreviewDismissed = true;
                editor->dismissCurrentAutoCalc();
            }
        }
        // A bare FocusIn is not pane-selection intent. Window activation can
        // replay FocusIn through every editor viewport in layout order, which
        // used to make the last pane active after each app switch. Only input
        // events that originate from the editor path below may select a pane.
        if (e->type() == QEvent::MouseButtonPress
            || e->type() == QEvent::KeyPress
            || e->type() == QEvent::InputMethod) {
            if (windowFocus().pendingActivationEditor != nullptr
                && (e->type() == QEvent::MouseButtonPress
                    || e->type() == QEvent::KeyPress)) {
                windowFocus().cancelWindowActivationRestore();
            }
            if (windowFocus().pendingActivationEditor != nullptr
                && editor != windowFocus().pendingActivationEditor) {
                // Input method events can still arrive while the activation
                // restore is settling. Until mouse/key intent cancels the
                // guard above, keep the previously active editor selected.
                QPointer<Editor> previousEditor(windowFocus().pendingActivationEditor);
                QPointer<MainWindow> window(&m_window);
                QTimer::singleShot(0, &m_window, [window, previousEditor]() {
                    if (previousEditor != nullptr
                        && window != nullptr
                        && windowFocus().pendingActivationEditor == previousEditor) {
                        QWidget* pane = previousEditor->parentWidget();
                        ResultDisplay* display = pane
                            ? pane->findChild<ResultDisplay*>(QString(), Qt::FindDirectChildrenOnly)
                            : nullptr;
                        if (display != nullptr)
                            window->m_workspace->setActiveEditorDisplayPane(display, previousEditor);
                    }
                });
                return true;
            }
            if (windowFocus().pendingTabEditor != nullptr
                && editor != windowFocus().pendingTabEditor) {
                QPointer<Editor> targetEditor(windowFocus().pendingTabEditor);
                QTimer::singleShot(0, targetEditor, [targetEditor]() {
                    if (targetEditor != nullptr)
                        targetEditor->setFocus(Qt::MouseFocusReason);
                });
                return true;
            }
            QWidget* pane = editor->parentWidget();
            ResultDisplay* display = pane ? pane->findChild<ResultDisplay*>(QString(), Qt::FindDirectChildrenOnly) : nullptr;
            // A click selects the editor even before Qt moves focus away
            // from a dock's text input.
            if (display != nullptr)
                setActiveEditorDisplayPane(display, editor, e->type() == QEvent::MouseButtonPress);
        }
        return false;
    }

    return std::nullopt;
}
bool MainWindow::isDockTextInput(QWidget* widget) const
{
    QLineEdit* lineEdit = qobject_cast<QLineEdit*>(widget);
    if (lineEdit == nullptr)
        return false;
    if (lineEdit->property("speedcrunchDockTextInput").toBool())
        return true;

    for (QObject* ancestor = widget; ancestor != nullptr; ancestor = ancestor->parent()) {
        QDockWidget* dock = qobject_cast<QDockWidget*>(ancestor);
        if (dock != nullptr && m_dockLayout->allDocks.contains(dock))
            return true;
    }

    for (QDockWidget* dock : m_dockLayout->allDocks) {
        if (dock != nullptr && dock->findChildren<QLineEdit*>().contains(lineEdit))
            return true;
    }

    return false;
}

bool MainWindow::isDockWidgetDescendant(QWidget* widget) const
{
    return dockWidgetForDescendant(widget) != nullptr;
}

QDockWidget* MainWindow::dockWidgetForDescendant(QWidget* widget) const
{
    if (widget == nullptr)
        return nullptr;
    for (QObject* ancestor = widget; ancestor != nullptr; ancestor = ancestor->parent()) {
        QDockWidget* dock = qobject_cast<QDockWidget*>(ancestor);
        if (dock != nullptr && m_dockLayout->allDocks.contains(dock))
            return dock;
    }

    return nullptr;
}

QAbstractItemView* MainWindow::dockItemViewFocusTarget(QWidget* widget) const
{
    if (widget == nullptr)
        return nullptr;

    const auto usableDockView = [this](QAbstractItemView* view) -> QAbstractItemView* {
        if (view == nullptr)
            return nullptr;
        if (!isDockWidgetDescendant(view))
            return nullptr;
        if (view->model() == nullptr || view->model()->rowCount() <= 0)
            return nullptr;
        return view;
    };

    for (QWidget* candidate = widget; candidate != nullptr; candidate = candidate->parentWidget()) {
        if (QAbstractItemView* view = usableDockView(qobject_cast<QAbstractItemView*>(candidate)))
            return view;
    }

    const QPoint globalPos = QCursor::pos();
    for (QDockWidget* dock : m_dockLayout->allDocks) {
        if (dock == nullptr || !dock->isVisible())
            continue;
        if (!dock->rect().contains(dock->mapFromGlobal(globalPos)))
            continue;
        for (QAbstractItemView* view : dock->findChildren<QAbstractItemView*>()) {
            if (!view->isVisible())
                continue;
            if (!view->rect().contains(view->mapFromGlobal(globalPos)))
                continue;
            if (QAbstractItemView* usableView = usableDockView(view))
                return usableView;
        }
    }

    return nullptr;
}

QList<QWidget*> MainWindow::focusCycleTargets() const
{
    QList<QWidget*> targets;
    QSet<QWidget*> seen;

    const auto addTarget = [&targets, &seen, this](QWidget* widget) {
        if (widget == nullptr || seen.contains(widget))
            return;
        if (!widget->isEnabled() || !widget->isVisibleTo(const_cast<MainWindow*>(this)))
            return;
        if (widget->focusPolicy() == Qt::NoFocus)
            return;
        targets.append(widget);
        seen.insert(widget);
    };

    for (ResultDisplay* display : m_workspace->splitPaneDisplays()) {
        if (auto* plot = m_workspace->plotPages.value(m_workspace->loadedSessions.value(m_workspace->currentTabs.value(display))).data()) {
            addTarget(plot->findChild<PlotCanvas*>());
            for (auto* line : plot->findChildren<QLineEdit*>(QStringLiteral("plotExpression")))
                addTarget(line);
        } else {
            addTarget(display->parentWidget()->findChild<Editor*>());
        }
    }

    for (QDockWidget* dock : m_dockLayout->allDocks) {
        if (dock == nullptr || !dock->isEnabled() || !dock->isVisibleTo(const_cast<MainWindow*>(this)))
            continue;
        QWidget* dockWidget = dock->widget();
        if (dockWidget == nullptr || !dockWidget->isEnabled() || !dockWidget->isVisibleTo(const_cast<MainWindow*>(this)))
            continue;

        const QList<QLineEdit*> textInputs = dockWidget->findChildren<QLineEdit*>();
        for (QLineEdit* textInput : textInputs)
            addTarget(textInput);

        const QList<QAbstractItemView*> itemViews = dockWidget->findChildren<QAbstractItemView*>();
        for (QAbstractItemView* itemView : itemViews)
            addTarget(itemView);
    }

    return targets;
}

bool MainWindow::focusWidgetMatchesCycleTarget(QWidget* focusWidget, QWidget* target) const
{
    if (focusWidget == nullptr || target == nullptr)
        return false;
    if (focusWidget == target)
        return true;
    if (target->isAncestorOf(focusWidget))
        return true;

    if (QAbstractItemView* itemView = qobject_cast<QAbstractItemView*>(target)) {
        QWidget* viewport = itemView->viewport();
        return focusWidget == viewport
            || (viewport != nullptr && viewport->isAncestorOf(focusWidget));
    }

    return false;
}

void MainWindow::prepareDockFocus(QWidget* target)
{
    const int focusGeneration = windowFocus().setPendingDockFocusTarget(target);
    int textInputGeneration = windowFocus().pendingDockTextInputGeneration;
    if (isDockTextInput(target))
        textInputGeneration = windowFocus().setPendingDockTextInputFocusTarget(target);
    deactivateActiveEditorForTextInputFocus();
    hideStateLabel();
    QPointer<QWidget> focusTarget(target);
    QTimer::singleShot(100, target, [focusTarget, focusGeneration, textInputGeneration]() {
        if (windowFocus().pendingDockFocusGeneration == focusGeneration
            && windowFocus().pendingDockFocusTarget == focusTarget) {
            windowFocus().setPendingDockFocusTarget(nullptr);
        }
        if (windowFocus().pendingDockTextInputGeneration == textInputGeneration
            && windowFocus().pendingDockTextInputFocusTarget == focusTarget) {
            windowFocus().setPendingDockTextInputFocusTarget(nullptr);
        }
    });
}

void MainWindow::focusManual()
{
    QWidget* page = m_dockLayout->docks.manual->widget()->focusProxy();
    windowFocus().cancelWindowActivationRestore();
    windowFocus().setPendingDockTextInputFocusTarget(nullptr);
    prepareDockFocus(page);
    page->setFocus(Qt::OtherFocusReason);
}

void MainWindow::closeManual()
{
    windowFocus().setPendingDockFocusTarget(nullptr);
    windowFocus().setPendingDockTextInputFocusTarget(nullptr);
    setManualDockVisible(false);
    // Return to the calculation that the reader came from.
    Editor* editor = m_workspace->activeEditor;
    if (editor == nullptr || !editor->isVisible())
        return;
    if (!isActiveWindow())
        activateWindow();
    editor->setFocus(Qt::OtherFocusReason);
    m_workspace->setActiveEditorDisplayPane(m_workspace->activeDisplay, editor, true);
}

void MainWindow::cycleFocusRegion(int direction)
{
    const QList<QWidget*> targets = focusCycleTargets();
    if (targets.size() <= 1)
        return;

    // F6 expresses a newer focus choice than the delayed replay scheduled by
    // window activation. Do not let that replay pull focus back to the editor.
    windowFocus().cancelWindowActivationRestore();

    QWidget* focused = QApplication::focusWidget();
    if (focused == nullptr
        || (focused->window() != this && !isDockWidgetDescendant(focused)))
        focused = focusWidget();

    int currentIndex = -1;
    for (int i = 0; i < targets.size(); ++i) {
        if (focusWidgetMatchesCycleTarget(focused, targets.at(i))) {
            currentIndex = i;
            break;
        }
    }

    const int targetIndex = currentIndex < 0
        ? (direction >= 0 ? 0 : targets.size() - 1)
        : (currentIndex + direction + targets.size()) % targets.size();
    QWidget* target = targets.at(targetIndex);

    windowFocus().setPendingDockFocusTarget(nullptr);
    windowFocus().setPendingDockTextInputFocusTarget(nullptr);
    if (isDockWidgetDescendant(target))
        prepareDockFocus(target);
    // Floating docks are separate top-level windows; activate the destination
    // before asking one of its children to take focus.
    if (!target->window()->isActiveWindow())
        target->window()->activateWindow();
    target->setFocus(Qt::ShortcutFocusReason);

    if (Editor* editor = qobject_cast<Editor*>(target)) {
        QWidget* page = editor->parentWidget();
        ResultDisplay* display = page
            ? page->findChild<ResultDisplay*>(QString(), Qt::FindDirectChildrenOnly) : nullptr;
        m_workspace->setActiveEditorDisplayPane(display, editor, true);
    }
}

void MainWindow::cycleFocusForward()
{
    cycleFocusRegion(1);
}

void MainWindow::cycleFocusBackward()
{
    cycleFocusRegion(-1);
}

void MainWindow::deactivateActiveEditorForTextInputFocus()
{
    // Dock search fields and other dock text inputs are peers of the expression
    // editor. The focus event is already moving to the dock input here, so this
    // clears only the app-level active-editor state and repaint flags. Calling
    // clearFocus() on the previous editor during the transfer can make Qt fall
    // back to that editor, which would leave two text inputs competing for the
    // primary outline.
    QPointer<Editor> previousActiveEditor = windowFocus().activeEditor;
    if (previousActiveEditor == nullptr)
        previousActiveEditor = m_workspace->activeEditor;
    if (previousActiveEditor == nullptr && windowFocus().activeDisplay == nullptr)
        return;

    DockTextInputFocusTransferGuard focusTransferGuard;

    windowFocus().activeEditor = nullptr;
    windowFocus().activeDisplay = nullptr;

    if (previousActiveEditor != nullptr) {
        previousActiveEditor->setCustomCursorVisible(false);
        previousActiveEditor->setThemePrimaryColor(
            generatedSurfaceColors(m_settings).primary.background,
            false);
    }
}

void MainWindow::handleApplicationFocusChanged(QWidget* previous, QWidget* focused)
{
    if (!allMainWindows().contains(QPointer<MainWindow>(this)))
        return;
    if (focused != nullptr) {
        if (focused->window() == this || isDockWidgetDescendant(focused))
            windowFocus().lastFocusInActiveWindow = focused;
    } else if (previous != nullptr
               && (previous->window() == this || isDockWidgetDescendant(previous))) {
        windowFocus().lastFocusInActiveWindow = previous;
    }

    syncEditMenuActionState();
    syncSessionMenuActionState();
    if (!isDockTextInput(focused))
        return;

    const int textInputGeneration = windowFocus().setPendingDockTextInputFocusTarget(focused);
    QPointer<QWidget> textInput(focused);
    QTimer::singleShot(100, focused, [textInput, textInputGeneration]() {
        if (windowFocus().pendingDockTextInputGeneration == textInputGeneration
            && windowFocus().pendingDockTextInputFocusTarget == textInput) {
            windowFocus().setPendingDockTextInputFocusTarget(nullptr);
        }
    });
    deactivateActiveEditorForTextInputFocus();
}

void MainWindow::splitActivePane(Qt::Orientation orientation, bool insertAfter)
{
    if (m_workspace->splitContainer == nullptr || m_workspace->activeDisplay == nullptr || m_workspace->activeEditor == nullptr)
        return;

    QWidget* activePane = paneWidgetForDisplay(m_workspace->activeDisplay);
    QSplitter* parentSplitter = qobject_cast<QSplitter*>(activePane ? activePane->parentWidget() : nullptr);
    if (parentSplitter == nullptr)
        return;

    const int activeIndex = parentSplitter->indexOf(activePane);
    if (activeIndex < 0)
        return;
    const QList<int> parentSizesBefore = parentSplitter->sizes();
    const int activeSize = activeIndex < parentSizesBefore.size()
        ? parentSizesBefore.at(activeIndex)
        : qMax(1, orientation == Qt::Horizontal ? activePane->width() : activePane->height());

    ResultDisplay* display = new ResultDisplay();
    display->setFrameStyle(QFrame::NoFrame);
    display->setFont(m_workspace->activeDisplay->font());
    display->setHoverHighlightEnabled(m_settings->hoverHighlightResults);
    display->setLoadedSessionCount(1);
    display->rehighlight();

    Editor* editor = new Editor();
    editor->setFrameStyle(QFrame::NoFrame);
    editor->setFont(m_workspace->activeEditor->font());
    editor->setAutoCalcEnabled(m_settings->autoCalc);
    editor->setAutoCompletionEnabled(m_settings->autoCompletion);
    editor->rehighlight();

    Session* newSession = createUntitledSession(false);
    editor->setText(QString());
    editor->setCursorPosition(editor->text().size());

    QWidget* pane = m_workspace->createEditorDisplayPane(display, editor);
    m_workspace->configureEditorDisplayPane(display, editor);

    QSplitter* targetSplitter = parentSplitter;
    if (parentSplitter->orientation() != orientation) {
        QSplitter* nestedSplitter = new QSplitter(orientation);
        nestedSplitter->setChildrenCollapsible(false);
        nestedSplitter->setHandleWidth(UiConfig::SessionPaneSplitterWidth);
        nestedSplitter->setStyleSheet(m_workspace->splitContainer->styleSheet());
        activePane->setParent(nullptr);
        parentSplitter->insertWidget(activeIndex, nestedSplitter);
        if (insertAfter) {
            nestedSplitter->addWidget(activePane);
            nestedSplitter->addWidget(pane);
        } else {
            nestedSplitter->addWidget(pane);
            nestedSplitter->addWidget(activePane);
        }
        targetSplitter = nestedSplitter;
        if (parentSizesBefore.size() == parentSplitter->count())
            parentSplitter->setSizes(parentSizesBefore);
    } else {
        const int insertIndex = insertAfter ? activeIndex + 1 : activeIndex;
        parentSplitter->insertWidget(insertIndex, pane);
    }
    if (newSession != nullptr)
        m_workspace->currentTabs.insert(display, newSession->name());
    if (newSession != nullptr)
        m_workspace->paneTabs.insert(display, QStringList(newSession->name()));
    display->setSession(newSession);
    if (newSession != nullptr)
        editor->setSession(newSession);

    const int firstHalf = qMax(1, activeSize / 2);
    const int secondHalf = qMax(1, activeSize - firstHalf);
    if (targetSplitter == parentSplitter) {
        QList<int> sizes = parentSizesBefore;
        if (activeIndex < sizes.size()) {
            sizes[activeIndex] = insertAfter ? firstHalf : secondHalf;
            sizes.insert(insertAfter ? activeIndex + 1 : activeIndex,
                         insertAfter ? secondHalf : firstHalf);
            if (sizes.size() == targetSplitter->count())
                targetSplitter->setSizes(sizes);
        }
    } else {
        targetSplitter->setSizes(insertAfter
            ? QList<int>({ firstHalf, secondHalf })
            : QList<int>({ firstHalf, secondHalf }));
    }

    display->refresh();
    editor->updateHistory();
    editor->refreshAutoCalc();
    updateSplitterStyleSheet();
    updatePaneLoadedSessionCounts();
    windowFocus().cancelWindowActivationRestore();
    m_workspace->setActiveEditorDisplayPane(display, editor);
    saveSessionLayout();
}

void MainWindow::splitActivePaneLeft()
{
    splitActivePane(Qt::Horizontal, false);
}

void MainWindow::splitActivePaneRight()
{
    splitActivePane(Qt::Horizontal, true);
}

void MainWindow::splitActivePaneUp()
{
    splitActivePane(Qt::Vertical, false);
}

void MainWindow::splitActivePaneDown()
{
    splitActivePane(Qt::Vertical, true);
}

void MainWindow::activateNextChild()
{
    if (m_workspace->activeDisplay == nullptr)
        return;

    QTabBar* currentTabBar = m_workspace->displayTabBar(m_workspace->activeDisplay);
    if (currentTabBar != nullptr && currentTabBar->count() > 0) {
        const int currentIndex = currentTabBar->currentIndex();
        if (currentIndex >= 0 && currentIndex + 1 < currentTabBar->count()) {
            currentTabBar->setCurrentIndex(currentIndex + 1);
            return;
        }
    }

    const QList<ResultDisplay*> displays = m_workspace->splitPaneDisplays();
    const int currentPaneIndex = displays.indexOf(m_workspace->activeDisplay);
    if (currentPaneIndex < 0 || currentPaneIndex + 1 >= displays.size())
        return;

    ResultDisplay* nextDisplay = displays.at(currentPaneIndex + 1);
    QWidget* page = nextDisplay->parentWidget();
    Editor* nextEditor = page ? page->findChild<Editor*>(QString(), Qt::FindDirectChildrenOnly) : nullptr;
    if (nextEditor == nullptr)
        return;

    m_workspace->setActiveEditorDisplayPane(nextDisplay, nextEditor);
    const QString sessionName = m_workspace->currentTabs.value(nextDisplay);
    if (!sessionName.isEmpty())
        m_workspace->switchPaneToSession(nextDisplay, sessionName);
}

void MainWindow::activatePreviousChild()
{
    if (m_workspace->activeDisplay == nullptr)
        return;

    QTabBar* currentTabBar = m_workspace->displayTabBar(m_workspace->activeDisplay);
    if (currentTabBar != nullptr && currentTabBar->count() > 0) {
        const int currentIndex = currentTabBar->currentIndex();
        if (currentIndex > 0) {
            currentTabBar->setCurrentIndex(currentIndex - 1);
            return;
        }
    }

    const QList<ResultDisplay*> displays = m_workspace->splitPaneDisplays();
    const int currentPaneIndex = displays.indexOf(m_workspace->activeDisplay);
    if (currentPaneIndex <= 0)
        return;

    ResultDisplay* previousDisplay = displays.at(currentPaneIndex - 1);
    QWidget* page = previousDisplay->parentWidget();
    Editor* previousEditor = page ? page->findChild<Editor*>(QString(), Qt::FindDirectChildrenOnly) : nullptr;
    if (previousEditor == nullptr)
        return;

    m_workspace->setActiveEditorDisplayPane(previousDisplay, previousEditor);
    const QString sessionName = m_workspace->currentTabs.value(previousDisplay);
    if (!sessionName.isEmpty())
        m_workspace->switchPaneToSession(previousDisplay, sessionName);
}

void MainWindow::addSessionToActivePane(const QString& name)
{
    if (m_workspace->activeDisplay == nullptr || name.isEmpty())
        return;

    QStringList names = m_workspace->paneSessionNames(m_workspace->activeDisplay);
    const bool tabAdded = !names.contains(name, Qt::CaseInsensitive);
    const bool activeChanged = m_workspace->currentTabs.value(m_workspace->activeDisplay).compare(name, Qt::CaseInsensitive) != 0;
    if (tabAdded)
        names.append(name);
    if (!tabAdded && !activeChanged)
        return;

    m_workspace->paneTabs.insert(m_workspace->activeDisplay, names);
    m_workspace->currentTabs.insert(m_workspace->activeDisplay, name);
    updatePaneLoadedSessionCounts();
}

bool MainWindow::focusOpenSession(const QString& name)
{
    if (name.isEmpty())
        return false;

    QList<QPointer<MainWindow>> candidateWindows;
    candidateWindows.append(QPointer<MainWindow>(this));
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (window != nullptr && window != this)
            candidateWindows.append(window);
    }

    for (const QPointer<MainWindow>& window : candidateWindows) {
        if (window == nullptr)
            continue;

        for (ResultDisplay* display : window->m_workspace->splitPaneDisplays()) {
            if (!window->m_workspace->paneSessionNames(display).contains(name, Qt::CaseInsensitive))
                continue;

            QWidget* page = display->parentWidget();
            Editor* editor = page ? page->findChild<Editor*>(QString(), Qt::FindDirectChildrenOnly) : nullptr;
            if (editor == nullptr)
                continue;

            window->m_workspace->setActiveEditorDisplayPane(display, editor);
            window->m_workspace->switchPaneToSession(display, name);
            if (window->isMinimized())
                window->showNormal();
            window->raise();
            window->activateWindow();
            return true;
        }
    }

    return false;
}

void MainWindow::rememberClosedSessionTab(ResultDisplay* display, const QString& name)
{
    if (display == nullptr || name.isEmpty())
        return;

    Session* session = m_workspace->loadedSessions.value(name, nullptr);
    if (session == nullptr || session->isPrivate())
        return;

    if (display == m_workspace->activeDisplay && session == m_workspace->activeSession)
        m_workspace->captureEditorTextInCurrentSession();

    MainWindowWorkspace::ClosedSessionTab closedTab;
    closedTab.name = name;
    session->serialize(closedTab.sessionJson);
    closedTab.editorText = session->editorText();
    closedTab.display = display;
    closedTab.tabIndex = m_workspace->paneSessionNames(display).indexOf(name);
    m_workspace->closedSessionTabs.append(closedTab);
    syncSessionMenuActionState();
}

void MainWindow::restoreClosedSessionTab()
{
    if (qApp->activeModalWidget() != nullptr || qApp->activePopupWidget() != nullptr)
        return;
    if (m_workspace->closedSessionTabs.isEmpty())
        return;

    MainWindowWorkspace::ClosedSessionTab closedTab = m_workspace->closedSessionTabs.last();
    ResultDisplay* targetDisplay = nullptr;
    const QList<ResultDisplay*> displays = m_workspace->splitPaneDisplays();
    if (closedTab.display != nullptr && displays.contains(closedTab.display)
        && m_workspace->displayTabBar(closedTab.display) != nullptr) {
        targetDisplay = closedTab.display;
    } else if (m_workspace->activeDisplay != nullptr && displays.contains(m_workspace->activeDisplay)
               && m_workspace->displayTabBar(m_workspace->activeDisplay) != nullptr) {
        targetDisplay = m_workspace->activeDisplay;
    }
    if (targetDisplay == nullptr)
        return;

    m_workspace->closedSessionTabs.removeLast();
    syncSessionMenuActionState();

    if (SessionKey::isPlot(closedTab.name) && focusOpenSession(closedTab.name))
        return;

    Session* session = m_workspace->loadedSessions.value(closedTab.name, nullptr);
    if (session == nullptr) {
        session = new Session();
        if (!session->deSerialize(closedTab.sessionJson, false)) {
            delete session;
            return;
        }
        session->setName(SessionKey::name(closedTab.name));
        session->setEditorText(closedTab.editorText);
        m_workspace->loadedSessions.insert(closedTab.name, session);
        applyUserDefinitions();
    } else {
        session->setEditorText(closedTab.editorText);
    }

    QStringList targetNames = m_workspace->paneSessionNames(targetDisplay);
    if (targetNames.contains(closedTab.name, Qt::CaseInsensitive)) {
        m_workspace->switchPaneToSession(targetDisplay, closedTab.name);
        return;
    }

    const int insertIndex = qBound(0, closedTab.tabIndex, targetNames.size());
    targetNames.insert(insertIndex, closedTab.name);
    m_workspace->paneTabs.insert(targetDisplay, targetNames);
    m_workspace->switchPaneToSession(targetDisplay, closedTab.name);
    updatePaneLoadedSessionCounts();
    updatePaneTabBars();
    saveSessionLayout(false);
}

void MainWindow::removeSessionTabFromPane(ResultDisplay* display, const QString& name, bool closePaneIfEmpty)
{
    if (display == nullptr || name.isEmpty())
        return;

    QStringList names = m_workspace->paneSessionNames(display);
    if (!names.contains(name, Qt::CaseInsensitive))
        return;

    names.removeAll(name);
    if (names.isEmpty()) {
        if (closePaneIfEmpty && m_workspace->paneTabBars.size() > 1) {
            removePaneForDisplay(display);
            return;
        }

        Session* replacement = createUntitledSession(false);
        if (replacement != nullptr)
            names.append(replacement->name());
    }

    m_workspace->paneTabs.insert(display, names);
    if (m_workspace->currentTabs.value(display).compare(name, Qt::CaseInsensitive) == 0) {
        Session* session = m_workspace->loadedSessions.value(names.first(), nullptr);
        QWidget* page = display->parentWidget();
        Editor* editor = page ? page->findChild<Editor*>(QString(), Qt::FindDirectChildrenOnly) : nullptr;
        const bool activatesSession = session != nullptr && editor != nullptr
            && display == m_workspace->activeDisplay && editor == m_workspace->activeEditor;
        // Activating a session first saves the editor text in the current tab.
        // Keep the removed tab current until then, or the next tab gets its text.
        if (!activatesSession)
            m_workspace->currentTabs.insert(display, names.first());
        if (session != nullptr && editor != nullptr) {
            // Removing a tab can switch the visible pane to another
            // session without changing keyboard focus. If this is the
            // active pane, update the active session too. Otherwise the
            // window-level symbol docks keep reading the removed session
            // until the pane receives a click/focus event.
            if (activatesSession) {
                activateSession(session);
            } else {
                display->setSession(session);
                m_workspace->showPage(display, session);
                display->refresh();
                editor->setSession(session);
                editor->setText(session->editorText());
                editor->setCursorPosition(editor->text().size());
                editor->updateHistory();
                editor->refreshAutoCalc();
            }
        }
    }
}

void MainWindow::removePaneForDisplay(ResultDisplay* display)
{
    QWidget* pane = paneWidgetForDisplay(display);
    if (display == nullptr || pane == nullptr)
        return;

    const QList<ResultDisplay*> displays = m_workspace->splitPaneDisplays();
    if (displays.size() <= 1)
        return;

    ResultDisplay* nextDisplay = nullptr;
    const int displayIndex = displays.indexOf(display);
    if (displayIndex >= 0 && displayIndex + 1 < displays.size())
        nextDisplay = displays.at(displayIndex + 1);
    else if (displayIndex > 0)
        nextDisplay = displays.at(displayIndex - 1);
    else {
        for (ResultDisplay* candidate : displays) {
            if (candidate != display) {
                nextDisplay = candidate;
                break;
            }
        }
    }
    if (nextDisplay == nullptr)
        return;

    Editor* nextEditor = nextDisplay->parentWidget()
        ? nextDisplay->parentWidget()->findChild<Editor*>(QString(), Qt::FindDirectChildrenOnly)
        : nullptr;
    if (nextEditor == nullptr)
        return;

    QTabBar* tabBar = m_workspace->displayTabBar(display);
    m_workspace->currentTabs.remove(display);
    m_workspace->paneTabs.remove(display);
    m_workspace->paneTabBars.remove(display);
    if (tabBar != nullptr)
        m_workspace->tabBarDisplays.remove(tabBar);

    if (m_workspace->activeDisplay == display) {
        m_workspace->bindActivePane(nextDisplay, nextEditor);
        if (Session* nextSession = m_workspace->loadedSessions.value(m_workspace->currentTabs.value(nextDisplay), nullptr))
            activateSession(nextSession);
    }

    // Tab drags run a nested event loop. Defer physical pane destruction until
    // the drag unwinds so source/target widgets cannot disappear mid-event.
    deletePaneAfterSessionTabDrag(pane);
    m_workspace->normalizeSplitContainerTree();
}

void MainWindow::updatePaneLoadedSessionCounts()
{
    const bool multiplePanes = m_workspace->splitPaneDisplays().size() > 1;
    for (ResultDisplay* display : m_workspace->splitPaneDisplays()) {
        display->setLoadedSessionCount(m_workspace->paneSessionNames(display).size());
        display->setCloseSessionEnabled(multiplePanes || m_workspace->paneSessionNames(display).size() > 1);
    }
    updatePaneTabBars();
    updatePaneEditorCursorVisibility();
}

void MainWindow::updatePaneEditorCursorVisibility()
{
    const QPointer<ResultDisplay> activeDisplay = windowFocus().activeDisplay;
    const QPointer<Editor> activeEditor = windowFocus().activeEditor;
    const GeneratedThemeSurfaces surfaces = generatedSurfaceColors(m_settings);
    const int windowCount = std::count_if(allMainWindows().cbegin(), allMainWindows().cend(),
        [](const QPointer<MainWindow>& window) { return !window.isNull(); });
    QSet<MainWindow*> updatedWindows;
    for (const QPointer<MainWindow>& ptr : allMainWindows()) {
        MainWindow* window = ptr.data();
        if (window == nullptr || updatedWindows.contains(window))
            continue;

        updatedWindows.insert(window);
        const QList<ResultDisplay*> displays = window->m_workspace->splitPaneDisplays();
        const bool showActiveOutline = m_settings->editorDisplayStyle != Settings::EditorDisplayClassic
            || windowCount != 1 || displays.size() != 1;
        QSet<Editor*> updatedEditors;
        for (ResultDisplay* display : displays) {
            QWidget* page = display->parentWidget();
            Editor* editor = page
                ? page->findChild<Editor*>(QString(), Qt::FindDirectChildrenOnly)
                : nullptr;
            const bool active = activeDisplay != nullptr
                && activeEditor != nullptr
                && display == activeDisplay
                && editor == activeEditor;
            if (editor != nullptr) {
                updatedEditors.insert(editor);
                const bool editorFocused = active && !editor->isConstantSearchVisible();
                editor->setCustomCursorVisible(editorFocused);
                editor->setThemePrimaryColor(surfaces.primary.background, editorFocused && showActiveOutline);
            }
        }
        for (Editor* editor : window->m_workspace->splitPaneEditors()) {
            if (editor == nullptr || updatedEditors.contains(editor))
                continue;
            editor->setCustomCursorVisible(false);
            editor->setThemePrimaryColor(surfaces.primary.background, false);
        }
        window->updateActiveSessionPaneTabColor();
    }
}

void MainWindow::updateActiveSessionPaneTabColor()
{
    const GeneratedThemeSurfaces surfaces = generatedSurfaceColors(m_settings);
    const QList<ResultDisplay*> displays = m_workspace->splitPaneDisplays();
    for (ResultDisplay* display : displays) {
        QTabBar* tabBar = m_workspace->displayTabBar(display);
        SessionTabBar* sessionTabBar = dynamic_cast<SessionTabBar*>(tabBar);
        if (sessionTabBar == nullptr)
            continue;
        sessionTabBar->setActivePaneSelectedTabIndicatorColor(QColor());
    }

    ResultDisplay* activeDisplay = windowFocus().activeDisplay;
    if (activeDisplay == nullptr || activeDisplay->window() != this) {
        if (QApplication::activeWindow() != this)
            return;
        activeDisplay = m_workspace->activeDisplay;
    }
    SessionTabBar* activeTabBar =
        dynamic_cast<SessionTabBar*>(m_workspace->displayTabBar(activeDisplay));
    if (activeTabBar != nullptr)
        activeTabBar->setActivePaneSelectedTabIndicatorColor(surfaces.primary.background);
}

void MainWindow::updatePaneTabBars()
{
    const QList<ResultDisplay*> displays = m_workspace->splitPaneDisplays();
    const bool singlePaneSingleTab = displays.size() == 1 && m_workspace->paneSessionNames(displays.first()).size() == 1;
    const GeneratedThemeSurfaces surfaces = generatedSurfaceColors(m_settings);
    const ThemeSurfaceColors selectedSessionTab =
        themeSurfaceForShadeIndex(surfaces, UiConfig::SelectedSessionTabFillShade);
    const ThemeSurfaceColors hoveredSessionTab =
        themeSurfaceForShadeIndex(surfaces, UiConfig::HoveredSessionTabFillShade);
    const ThemeSurfaceColors closeButtonHover =
        themeSurfaceForShadeIndex(surfaces, UiConfig::SessionTabCloseButtonHoverFillShade);
    const ToolTipStyleUtils::PopupTheme toolTip = popupToolTipTheme(surfaces);
    for (ResultDisplay* display : displays) {
        QTabBar* tabBar = m_workspace->displayTabBar(display);
        if (tabBar == nullptr)
            continue;
        static_cast<SessionTabBar*>(tabBar)->applyStyle(
            selectedSessionTab.foreground,
            selectedSessionTab.background,
            hoveredSessionTab.foreground,
            hoveredSessionTab.background,
            surfaces.window.background,
            surfaces.window.foreground,
            closeButtonHover.foreground,
            closeButtonHover.background,
            toolTip.background,
            toolTip.foreground,
            toolTip.outline,
            toolTip.cornerRadius);

        const QSignalBlocker blocker(tabBar);
        const QStringList names = m_workspace->paneSessionNames(display);
        bool tabsAlreadyMatch = tabBar->count() == names.size();
        for (int i = 0; tabsAlreadyMatch && i < names.size(); ++i)
            tabsAlreadyMatch = tabBar->tabData(i).toString() == names.at(i);
        if (!tabsAlreadyMatch) {
            while (tabBar->count() > 0)
                tabBar->removeTab(0);
            for (const QString& name : names)
                tabBar->setTabData(tabBar->addTab(SessionKey::name(name)), name);
        }
        for (int i = 0; i < names.size(); ++i) {
            const Session* session = m_workspace->loadedSessions.value(names.at(i));
            const bool isPrivate = session && session->isPrivate();
            const bool plot = SessionKey::isPlot(names.at(i));
            tabBar->setTabIcon(i, isPrivate ? privateSessionIcon(selectedSessionTab.foreground)
                                : plot ? SessionPaneWidgets::plotIcon(selectedSessionTab.foreground) : QIcon());
            tabBar->setTabToolTip(i, isPrivate
                ? tr("%1\nPrivate session: contents are discarded when closed.\n"
                     "Choose Session > Keep to turn it into a regular session."
                    ).arg(tabBar->tabText(i)) : plot ? tr("%1\nPlot session").arg(tabBar->tabText(i)) : QString());
        }

        const int activeIndex = names.indexOf(m_workspace->currentTabs.value(display));
        tabBar->setCurrentIndex(activeIndex >= 0 ? activeIndex : 0);
        // tabBar->setUsesScrollButtons(names.size() > 4);
        tabBar->setVisible(!singlePaneSingleTab);
        auto* add = tabBar->parentWidget()->findChild<QToolButton*>(QStringLiteral("NewSessionButton"));
        add->setVisible(!singlePaneSingleTab);
        add->setAccessibleName(tr("New Tab"));
        ThemeAppearance::setStyleSheetIfChanged(add, QStringLiteral(
            "QToolButton { color: %1; background: transparent; padding: 0; border: 0; font-size: 18px; }"
            "QToolButton:hover, QToolButton:focus { color: %2; background: %3; border-radius: %4px; }")
            .arg(surfaces.window.foreground.name(), hoveredSessionTab.foreground.name(),
                 hoveredSessionTab.background.name()).arg(add->width() / 2));
        static_cast<SessionTabBar*>(tabBar)->refreshCloseButtons();
    }
    updateSessionWindowTitle();
    updateActiveSessionPaneTabColor();
}

void MainWindow::updateSessionWindowTitle()
{
    syncSessionMenuActionState();
    if (m_workspace->activeSession && m_workspace->activeSession->isPrivate()) {
        setWindowTitle(tr("SpeedCrunch - %1 [Private]").arg(m_workspace->activeSession->name()));
        return;
    }
    const QList<ResultDisplay*> displays = m_workspace->splitPaneDisplays();
    if (displays.size() == 1) {
        const QStringList names = m_workspace->paneSessionNames(displays.first());
        if (names.size() == 1) {
            setWindowTitle(QStringLiteral("SpeedCrunch - %1").arg(SessionKey::name(names.first())));
            return;
        }
    }

    setWindowTitle(QStringLiteral("SpeedCrunch"));
}
