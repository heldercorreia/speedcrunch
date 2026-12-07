// SPDX-FileCopyrightText: 2007-2020, 2022, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/mainwindowdocklayout.h"

#include "core/session.h"
#include "core/numberformatter.h"
#include "core/startupdiagnostics.h"
#include "gui/bitfieldwidget.h"
#include "gui/bookdock.h"
#include "gui/constantswidget.h"
#include "gui/dockappearance.h"
#include "gui/dockliststyle.h"
#include "gui/editor.h"
#include "gui/expressionpreviewdock.h"
#include "gui/functionswidget.h"
#include "gui/genericdock.h"
#include "gui/historywidget.h"
#include "gui/mainwindow.h"
#include "gui/mainwindowcontrols.h"
#include "gui/mainwindowregistry.h"
#include "gui/mainwindowworkspace.h"
#include "gui/plotswidget.h"
#include "gui/menustyleutils.h"
#include "gui/startupappearance.h"
#include "gui/themeappearance.h"
#include "gui/uiconfig.h"
#include "gui/unitswidget.h"
#include "gui/userfunctionlistwidget.h"
#include "gui/userunitlistwidget.h"
#include "gui/variablelistwidget.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDockWidget>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLayout>
#include <QResizeEvent>
#include <QScrollBar>
#include <QTimer>
#include <QTreeWidget>

using ThemeAppearance::GeneratedThemeSurfaces;
using ThemeAppearance::generatedSurfaceColors;

namespace {

QStringList allDockNames()
{
    return {QStringLiteral("BookDock"), QStringLiteral("ConstantsDock"),
        QStringLiteral("FunctionsDock"), QStringLiteral("UnitsDock"), QStringLiteral("HistoryDock"),
        QStringLiteral("VariablesDock"), QStringLiteral("UserFunctionsDock"),
        QStringLiteral("UserUnitsDock"), QStringLiteral("BitfieldDock"),
        QStringLiteral("ExpressionPreviewDock"), QStringLiteral("PlotsDock")};
}

QStringList legacyOpenDockNames(const QByteArray& state, bool* valid)
{
    StartupDiagnostics::Scope timing("Read legacy dock layout visibility");
    // Let Qt read its own layout format using empty docks, without building
    // formula pages, lists, search controls, or other application dock contents.
    QMainWindow probe;
    probe.setAttribute(Qt::WA_DontShowOnScreen);
    QList<QDockWidget*> docks;
    for (const QString& name : allDockNames()) {
        auto* dock = new QDockWidget(&probe);
        dock->setObjectName(name);
        dock->setAttribute(Qt::WA_DontShowOnScreen);
        probe.addDockWidget(Qt::RightDockWidgetArea, dock);
        dock->hide();
        docks.append(dock);
    }
    *valid = probe.restoreState(state, MainWindowDockLayout::StateVersion);
    QStringList names;
    if (*valid) {
        for (QDockWidget* dock : docks) {
            if (!dock->isHidden())
                names.append(dock->objectName());
        }
    }
    return names;
}

} // namespace

void MainWindowDockLayout::applyDockCornerLayout()
{
    m_window.setCorner(Qt::TopLeftCorner, Qt::LeftDockWidgetArea);
    m_window.setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
    m_window.setCorner(Qt::TopRightCorner, Qt::RightDockWidgetArea);
    m_window.setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);
}

QJsonObject MainWindowDockLayout::dockColumnOrders() const
{
    // Keep unopened docks too. Their widgets may not exist yet on this launch.
    QJsonObject orders = savedColumnOrders;
    for (QDockWidget* dock : allDocks) {
        const QTreeWidget* table = dock->findChild<QTreeWidget*>();
        if (!table)
            continue;
        const QHeaderView* header = table->header();
        QJsonArray order;
        for (int visual = 0; visual < header->count(); ++visual)
            order.append(header->logicalIndex(visual));
        orders.insert(dock->objectName(), order);
    }
    return orders;
}

void MainWindowDockLayout::restoreDockColumnOrders(const QJsonObject& orders)
{
    savedColumnOrders = orders;
    for (QDockWidget* dock : allDocks)
        restoreDockColumnOrder(dock);
}

void MainWindowDockLayout::restoreDockColumnOrder(QDockWidget* dock)
{
    QTreeWidget* table = dock->findChild<QTreeWidget*>();
    if (!table)
        return;
    QHeaderView* header = table->header();
    const QJsonArray order = savedColumnOrders.value(dock->objectName()).toArray();
    QSet<int> columns;
    bool valid = order.size() == header->count();
    for (const QJsonValue& value : order) {
        const int column = value.toInt(-1);
        if (column < 0 || column >= header->count() || columns.contains(column)) {
            valid = false;
            break;
        }
        columns.insert(column);
    }
    // Ignore stale or malformed orders instead of applying a partial layout.
    for (int visual = 0; visual < header->count(); ++visual) {
        const int logical = valid ? order.at(visual).toInt() : visual;
        header->moveSection(header->visualIndex(logical), visual);
    }
}

QStringList MainWindowDockLayout::openDockNames() const
{
    QStringList names;
    for (const QDockWidget* dock : allDocks) {
        // A panel behind another tab is open even when it is not exposed.
        if (!dock->isHidden())
            names.append(dock->objectName());
    }
    return names;
}

QStringList MainWindowDockLayout::configuredOpenDockNames() const
{
    const Settings& settings = *m_window.m_settings;
    const bool enabled[] = {settings.formulaBookDockVisible, settings.constantsDockVisible,
        settings.functionsDockVisible, settings.unitsDockVisible, settings.historyDockVisible,
        settings.variablesDockVisible, settings.userFunctionsDockVisible,
        settings.userUnitsDockVisible, settings.bitfieldVisible,
        settings.expressionPreviewDockVisible, settings.plotsDockVisible};
    QStringList names;
    const QStringList available = allDockNames();
    for (int i = 0; i < available.size(); ++i) {
        if (enabled[i])
            names.append(available.at(i));
    }
    return names;
}

void MainWindowDockLayout::applyOpenDocks(const QStringList& names)
{
    StartupDiagnostics::Scope timing("Create and configure open docks (total)");
    m_window.setFormulaBookDockVisible(names.contains(QStringLiteral("BookDock")), false);
    m_window.setConstantsDockVisible(names.contains(QStringLiteral("ConstantsDock")), false);
    m_window.setFunctionsDockVisible(names.contains(QStringLiteral("FunctionsDock")), false);
    m_window.setUnitsDockVisible(names.contains(QStringLiteral("UnitsDock")), false);
    m_window.setHistoryDockVisible(names.contains(QStringLiteral("HistoryDock")), false);
    m_window.setVariablesDockVisible(names.contains(QStringLiteral("VariablesDock")), false);
    m_window.setUserFunctionsDockVisible(names.contains(QStringLiteral("UserFunctionsDock")), false);
    m_window.setUserUnitsDockVisible(names.contains(QStringLiteral("UserUnitsDock")), false);
    m_window.setBitfieldVisible(names.contains(QStringLiteral("BitfieldDock")));
    m_window.setExpressionPreviewDockVisible(names.contains(QStringLiteral("ExpressionPreviewDock")));
    m_window.setPlotsDockVisible(names.contains(QStringLiteral("PlotsDock")));
    m_window.syncViewMenuActionState();
}

void MainWindowDockLayout::restoreDockLayout(const QByteArray& state, const QStringList& names)
{
    hasRestoredLayout = m_window.restoreState(state, StateVersion);
    applyOpenDocks(names);
    // Reapply the final sizes and selected tabs after adding the required docks.
    if (hasRestoredLayout)
        m_window.restoreState(state, StateVersion);
    const bool sizedBySystem = m_window.windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen);
    if (m_window.m_initializingUi && hasRestoredLayout && sizedBySystem)
        keepRestoredDockLayoutUntilFinalSize();
    // A pending geometry restore reapplies this layout once the size is final.
    else if (hasRestoredLayout && !sizedBySystem)
        layoutAwaitingFinalGeometry = state;
    for (QDockWidget* dock : allDocks) {
        if (!names.contains(dock->objectName()))
            dock->hide();
    }
    // Saved layouts include corner ownership. Keep side docks at full height
    // even when restoring a layout saved with top or bottom corners.
    applyDockCornerLayout();
    m_window.syncViewMenuActionState();
    if (m_window.m_initializingUi && state.isEmpty() && docks.constants != nullptr) {
        QPointer<QDockWidget> constantsDock(docks.constants);
        QTimer::singleShot(0, &m_window, [this, constantsDock]() {
            if (constantsDock && !constantsDock->isHidden())
                m_window.resizeDocks({constantsDock}, {UiConfig::ConstantsDockDefaultWidth}, Qt::Horizontal);
        });
    }
}

void MainWindowDockLayout::keepRestoredDockLayoutUntilFinalSize()
{
    // A hidden maximized or fullscreen window still has its normal size. Qt keeps
    // a restored dock layout that does not fit yet and applies it on a later
    // layout pass, once the window is large enough. It drops that layout 150 ms
    // after the last pass, though. Session I/O, window managers and the macOS
    // fullscreen animation can take longer, so keep requesting layout passes.
    // Calling restoreState() again instead would delete layout items that Qt's
    // pending layout still references.
    if (restoreTimer == nullptr) {
        restoreTimer = new QTimer(&m_window);
        restoreTimer->setInterval(100);
        QObject::connect(restoreTimer, &QTimer::timeout, &m_window, [this]() {
            if (restoreDeadline.hasExpired()
                || !(m_window.windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen))) {
                stopKeepingRestoredDockLayout();
                return;
            }
            if (QLayout* windowLayout = m_window.layout()) {
                windowLayout->invalidate();
                windowLayout->activate();
            }
        });
    }
    // Showing the window shortens this limit. It may wait for session files first.
    restoreDeadline = QDeadlineTimer(10000);
    restoreTimer->start();
}

void MainWindowDockLayout::stopKeepingRestoredDockLayout()
{
    if (restoreTimer != nullptr)
        restoreTimer->stop();
}

void MainWindowDockLayout::keepWindowSize(KeptWindowSize kept)
{
    keptWindowSize = m_window.size();
    replacedWindowSizes.clear();
    // Showing a panel can make the window larger. Undo only a return to an
    // older size, so that the user can still resize the window right away.
    if (kept == KeptWindowSize::UndoOlderSizes)
        replacedWindowSizes.append(m_window.size());
    keptWindowSizeDeadline = QDeadlineTimer(2000);
}

bool MainWindowDockLayout::shouldRestoreKeptWindowSize(const QSize& newSize) const
{
    if (keptWindowSizeDeadline.hasExpired() || newSize == keptWindowSize)
        return false;
    if (replacedWindowSizes.isEmpty())
        return true;
    const QSize minimum = m_window.minimumSize();
    // A late startup size can predate the sizes recorded here. Restore the
    // kept size if that request is too small for the panels now on screen.
    if (newSize.width() < minimum.width() || newSize.height() < minimum.height())
        return true;
    // The window system can raise an older size to the current minimum size.
    return std::any_of(replacedWindowSizes.cbegin(), replacedWindowSizes.cend(),
                       [&](const QSize& older) { return older.expandedTo(minimum) == newSize; });
}

void MainWindowDockLayout::rememberKeptDockSizes()
{
    keptDockSizes.clear();
    for (QDockWidget* dock : std::as_const(allDocks)) {
        // Qt moves the other tabs of a tab group above and left of the window,
        // with the size they had before, so only the shown tab has the right
        // size.
        const QRect geometry = dock->geometry();
        if (!dock->isHidden() && !dock->isFloating() && geometry.right() >= 0 && geometry.bottom() >= 0)
            keptDockSizes.append({dock, dock->size()});
    }
}

void MainWindowDockLayout::restoreKeptDockSizes()
{
    QList<QDockWidget*> docks;
    QList<int> widths;
    QList<int> heights;
    for (const auto& [dock, dockSize] : std::as_const(keptDockSizes)) {
        if (dock && !dock->isHidden() && !dock->isFloating()) {
            docks.append(dock);
            widths.append(dockSize.width());
            heights.append(dockSize.height());
        }
    }
    keptDockSizes.clear();
    if (docks.isEmpty())
        return;
    m_window.resizeDocks(docks, widths, Qt::Horizontal);
    m_window.resizeDocks(docks, heights, Qt::Vertical);
    applyPendingDockSizes();
}

void MainWindowDockLayout::applyPendingDockSizes()
{
    // resizeDocks() stores the new sizes until the next layout pass. An
    // older window size can come from the window system before that pass. The
    // docks then still have their old sizes, and those sizes would return with
    // the kept window size. So apply the new sizes now.
    if (QLayout* mainLayout = m_window.layout())
        mainLayout->activate();
}

void MainWindowDockLayout::restoreWindowLayoutState(const QByteArray& state)
{
    bool valid = false;
    const QStringList names = state.isEmpty() ? QStringList() : legacyOpenDockNames(state, &valid);
    restoreDockLayout(state, valid ? names : configuredOpenDockNames());
}

void MainWindowDockLayout::handleWindowResize(QResizeEvent* event)
{
    // Keep the size the application chose. On Wayland, the compositor can send
    // an older size afterwards, and Qt applies it. A size change made by the
    // application itself, such as fitting a dock, becomes the new size.
    if (!keptWindowSizeDeadline.hasExpired()) {
        if (!event->spontaneous()) {
            if (!replacedWindowSizes.isEmpty() && event->oldSize().isValid())
                replacedWindowSizes.append(event->oldSize());
            keptWindowSize = m_window.size();
        } else if (!keptWindowSizeRestorePending && shouldRestoreKeptWindowSize(m_window.size())) {
            keptWindowSizeRestorePending = true;
            QTimer::singleShot(0, &m_window, [this]() {
                keptWindowSizeRestorePending = false;
                static constexpr Qt::WindowStates sizedBySystem = Qt::WindowMaximized | Qt::WindowFullScreen;
                if (!keptWindowSizeDeadline.hasExpired() && !(m_window.windowState() & sizedBySystem)) {
                    if (m_window.size() != keptWindowSize)
                        m_window.resize(keptWindowSize);
                    restoreKeptDockSizes();
                }
                keptDockSizes.clear();
            });
        }
    }
}

void MainWindow::createBookDock(bool)
{
    StartupDiagnostics::Scope timing("Create formula book dock");
    if (m_dockLayout->docks.book) {
        m_dockLayout->docks.book->show();
        m_dockLayout->docks.book->raise();
        m_settings->formulaBookDockVisible = true;
        return;
    }

    m_dockLayout->docks.book = new BookDock(this);
    m_dockLayout->docks.book->setObjectName("BookDock");
    m_dockLayout->docks.book->installEventFilter(this);
    m_dockLayout->docks.book->setAllowedAreas(Qt::AllDockWidgetAreas);

    connect(m_dockLayout->docks.book, &BookDock::expressionSelected, this, &MainWindow::insertTextIntoEditor);
    connect(m_dockLayout->docks.book, &BookDock::functionSelected, this, &MainWindow::insertFunctionIntoEditor);

    // No focus for this dock.
    addTabifiedDock(m_dockLayout->docks.book, false);
    if (!m_settings->formulaBookActivePage.isEmpty())
        m_dockLayout->docks.book->openPage(QUrl(m_settings->formulaBookActivePage));
    m_settings->formulaBookDockVisible = true;
}

void MainWindow::createConstantsDock(bool takeFocus)
{
    StartupDiagnostics::Scope timing("Create constants dock");
    if (m_dockLayout->docks.constants) {
        m_dockLayout->docks.constants->show();
        m_dockLayout->docks.constants->raise();
        if (takeFocus)
            m_dockLayout->docks.constants->setFocus();
        m_settings->constantsDockVisible = true;
        return;
    }

    const ConstantsWidget::InitialState state {m_settings->constantsDockDomain,
        m_settings->constantsDockSubdomain, m_settings->constantsDockSearchText};
    m_dockLayout->docks.constants = new GenericDock<ConstantsWidget>("MainWindow", QT_TR_NOOP("Constants"), this, state);
    m_dockLayout->docks.constants->setObjectName("ConstantsDock");
    m_dockLayout->docks.constants->setMinimumWidth(UiConfig::ConstantsDockMinimumWidth);
    m_dockLayout->docks.constants->installEventFilter(this);
    m_dockLayout->docks.constants->setAllowedAreas(Qt::AllDockWidgetAreas);

    connect(m_dockLayout->docks.constants->widget(), &ConstantsWidget::constantSelected,
            this, &MainWindow::insertConstantIntoEditor);
    connect(this, &MainWindow::radixCharacterChanged,
            m_dockLayout->docks.constants->widget(), &ConstantsWidget::handleRadixCharacterChange);

    addTabifiedDock(m_dockLayout->docks.constants, takeFocus);
    m_settings->constantsDockVisible = true;
}

void MainWindow::createFunctionsDock(bool takeFocus)
{
    StartupDiagnostics::Scope timing("Create functions dock");
    if (m_dockLayout->docks.functions) {
        m_dockLayout->docks.functions->show();
        m_dockLayout->docks.functions->raise();
        if (takeFocus)
            m_dockLayout->docks.functions->setFocus();
        m_settings->functionsDockVisible = true;
        return;
    }

    const FunctionsWidget::InitialState state {m_settings->functionsDockDomain,
        m_settings->functionsDockSearchText};
    m_dockLayout->docks.functions = new GenericDock<FunctionsWidget>("MainWindow", QT_TR_NOOP("Functions"), this, state);
    m_dockLayout->docks.functions->setObjectName("FunctionsDock");
    m_dockLayout->docks.functions->installEventFilter(this);
    m_dockLayout->docks.functions->setAllowedAreas(Qt::AllDockWidgetAreas);

    connect(m_dockLayout->docks.functions->widget(), &FunctionsWidget::functionSelected,
            this, &MainWindow::insertFunctionIntoEditor);

    addTabifiedDock(m_dockLayout->docks.functions, takeFocus);
    m_settings->functionsDockVisible = true;
}

void MainWindow::createUnitsDock(bool takeFocus)
{
    StartupDiagnostics::Scope timing("Create units dock");
    if (m_dockLayout->docks.units) {
        m_dockLayout->docks.units->show();
        m_dockLayout->docks.units->raise();
        if (takeFocus)
            m_dockLayout->docks.units->setFocus();
        m_settings->unitsDockVisible = true;
        return;
    }

    const UnitsWidget::InitialState state {m_settings->unitsDockQuantity,
        m_settings->unitsDockSearchText, m_settings->unitsDockShowsPrefixedUnits};
    m_dockLayout->docks.units = new GenericDock<UnitsWidget>("MainWindow", QT_TR_NOOP("Units"), this, state);
    m_dockLayout->docks.units->setObjectName("UnitsDock");
    m_dockLayout->docks.units->installEventFilter(this);
    m_dockLayout->docks.units->setAllowedAreas(Qt::AllDockWidgetAreas);

    connect(m_dockLayout->docks.units->widget(), &UnitsWidget::unitSelected,
            this, &MainWindow::insertTextIntoEditor);

    addTabifiedDock(m_dockLayout->docks.units, takeFocus);
    m_settings->unitsDockVisible = true;
}

void MainWindow::createHistoryDock(bool)
{
    StartupDiagnostics::Scope timing("Create history dock");
    if (m_dockLayout->docks.history) {
        m_dockLayout->docks.history->show();
        m_dockLayout->docks.history->raise();
        m_settings->historyDockVisible = true;
        return;
    }

    m_dockLayout->docks.history = new GenericDock<HistoryWidget>("MainWindow", QT_TR_NOOP("History"), this);
    m_dockLayout->docks.history->setObjectName("HistoryDock");
    m_dockLayout->docks.history->installEventFilter(this);
    m_dockLayout->docks.history->setAllowedAreas(Qt::AllDockWidgetAreas);

    connect(m_dockLayout->docks.history->widget(), &HistoryWidget::expressionSelected,
            this, &MainWindow::insertHistoryExpressionIntoEditor);
    connect(m_dockLayout->docks.history->widget(), &HistoryWidget::removeHistoryEntryRequested,
            this, &MainWindow::removeHistoryEntryAt);
    connect(m_dockLayout->docks.history->widget(), &HistoryWidget::removeHistoryEntriesAboveRequested,
            this, &MainWindow::removeHistoryEntriesAbove);
    connect(m_dockLayout->docks.history->widget(), &HistoryWidget::removeHistoryEntriesBelowRequested,
            this, &MainWindow::removeHistoryEntriesBelow);
    connect(this, &MainWindow::historyChanged,
            m_dockLayout->docks.history->widget(), &HistoryWidget::updateHistory);
    m_dockLayout->docks.history->widget()->setSession(m_workspace->activeSession);

    // No focus for this dock.
    addTabifiedDock(m_dockLayout->docks.history, false);
    m_settings->historyDockVisible = true;
}

void MainWindow::createVariablesDock(bool takeFocus)
{
    StartupDiagnostics::Scope timing("Create variables dock");
    if (m_dockLayout->docks.variables) {
        m_dockLayout->docks.variables->show();
        m_dockLayout->docks.variables->raise();
        if (takeFocus)
            m_dockLayout->docks.variables->setFocus();
        m_settings->variablesDockVisible = true;
        return;
    }

    m_dockLayout->docks.variables = new GenericDock<VariableListWidget>("MainWindow", QT_TR_NOOP("User Variables"), this);
    m_dockLayout->docks.variables->setObjectName("VariablesDock");
    m_dockLayout->docks.variables->installEventFilter(this);
    m_dockLayout->docks.variables->setAllowedAreas(Qt::AllDockWidgetAreas);

    connect(m_dockLayout->docks.variables->widget(), &VariableListWidget::variableSelected,
            this, &MainWindow::insertVariableIntoEditor);
    connect(m_dockLayout->docks.variables->widget(), &VariableListWidget::variableEdited,
            this, &MainWindow::insertTextIntoEditor);
    m_dockLayout->docks.variables->widget()->setEvaluator(m_evaluator);
    const auto updateVariables = [this]() {
        if (m_dockLayout->docks.variables)
            m_dockLayout->docks.variables->widget()->updateList();
    };
    connect(this, &MainWindow::radixCharacterChanged, this, updateVariables);
    connect(this, &MainWindow::variablesChanged, this, updateVariables);
    connect(m_dockLayout->docks.variables, &QDockWidget::visibilityChanged, this, [updateVariables](bool visible) {
        if (visible)
            updateVariables();
    });

    addTabifiedDock(m_dockLayout->docks.variables, takeFocus);
    m_dockLayout->docks.variables->widget()->setSearchText(m_settings->variablesDockSearchText);
    m_settings->variablesDockVisible = true;
}

void MainWindow::createUserFunctionsDock(bool takeFocus)
{
    StartupDiagnostics::Scope timing("Create user functions dock");
    if (m_dockLayout->docks.userFunctions) {
        m_dockLayout->docks.userFunctions->show();
        m_dockLayout->docks.userFunctions->raise();
        if (takeFocus)
            m_dockLayout->docks.userFunctions->setFocus();
        m_settings->userFunctionsDockVisible = true;
        return;
    }

    m_dockLayout->docks.userFunctions = new GenericDock<UserFunctionListWidget>("MainWindow", QT_TR_NOOP("User Functions"), this);
    m_dockLayout->docks.userFunctions->setObjectName("UserFunctionsDock");
    m_dockLayout->docks.userFunctions->installEventFilter(this);
    m_dockLayout->docks.userFunctions->setAllowedAreas(Qt::AllDockWidgetAreas);

    connect(m_dockLayout->docks.userFunctions->widget(), &UserFunctionListWidget::userFunctionSelected,
            this, &MainWindow::insertUserFunctionIntoEditor);
    connect(m_dockLayout->docks.userFunctions->widget(), &UserFunctionListWidget::userFunctionEdited,
            this, &MainWindow::insertUserFunctionIntoEditor);
    m_dockLayout->docks.userFunctions->widget()->setEvaluator(m_evaluator);
    const auto updateFunctions = [this]() {
        if (m_dockLayout->docks.userFunctions)
            m_dockLayout->docks.userFunctions->widget()->updateList();
    };
    connect(this, &MainWindow::radixCharacterChanged, this, updateFunctions);
    connect(this, &MainWindow::functionsChanged, this, updateFunctions);
    connect(m_dockLayout->docks.userFunctions, &QDockWidget::visibilityChanged, this, [updateFunctions](bool visible) {
        if (visible)
            updateFunctions();
    });

    addTabifiedDock(m_dockLayout->docks.userFunctions, takeFocus);
    m_dockLayout->docks.userFunctions->widget()->setSearchText(m_settings->userFunctionsDockSearchText);
    m_settings->userFunctionsDockVisible = true;
}

void MainWindow::createUserUnitsDock(bool takeFocus)
{
    StartupDiagnostics::Scope timing("Create user units dock");
    if (m_dockLayout->docks.userUnits) {
        m_dockLayout->docks.userUnits->show();
        m_dockLayout->docks.userUnits->raise();
        if (takeFocus)
            m_dockLayout->docks.userUnits->setFocus();
        m_settings->userUnitsDockVisible = true;
        return;
    }

    m_dockLayout->docks.userUnits = new GenericDock<UserUnitListWidget>("MainWindow", QT_TR_NOOP("User Units"), this);
    m_dockLayout->docks.userUnits->setObjectName("UserUnitsDock");
    m_dockLayout->docks.userUnits->installEventFilter(this);
    m_dockLayout->docks.userUnits->setAllowedAreas(Qt::AllDockWidgetAreas);

    connect(m_dockLayout->docks.userUnits->widget(), &UserUnitListWidget::userUnitSelected,
            this, &MainWindow::insertUserUnitIntoEditor);
    connect(m_dockLayout->docks.userUnits->widget(), &UserUnitListWidget::userUnitEdited,
            this, &MainWindow::insertTextIntoEditor);
    m_dockLayout->docks.userUnits->widget()->setEvaluator(m_evaluator);
    const auto updateUnits = [this]() {
        if (m_dockLayout->docks.userUnits)
            m_dockLayout->docks.userUnits->widget()->updateList();
    };
    connect(this, &MainWindow::radixCharacterChanged, this, updateUnits);
    connect(this, &MainWindow::unitsChanged, this, updateUnits);
    connect(m_dockLayout->docks.userUnits, &QDockWidget::visibilityChanged, this, [updateUnits](bool visible) {
        if (visible)
            updateUnits();
    });

    addTabifiedDock(m_dockLayout->docks.userUnits, takeFocus);
    m_dockLayout->docks.userUnits->widget()->setSearchText(m_settings->userUnitsDockSearchText);
    m_settings->userUnitsDockVisible = true;
}

void MainWindow::addTabifiedDock(QDockWidget* newDock, bool takeFocus, Qt::DockWidgetArea area)
{
    connect(newDock, &QDockWidget::visibilityChanged, this, &MainWindow::handleDockWidgetVisibilityChanged);
    // Selecting a dock's tab moves it on screen without showing it again.
    connect(this, &QMainWindow::tabifiedDockWidgetActivated,
            this, &MainWindow::applyPendingDockAppearance, Qt::UniqueConnection);
    connect(newDock, &QDockWidget::topLevelChanged, newDock, [this, newDock]() {
        // A floating dock is on screen even when it was behind a tab.
        applyPendingDockAppearance(newDock);
        // Qt replaces title button icons when changing between floating and
        // docked. Restore our themed icons after that reset, before any hover.
        for (QAbstractButton* button : newDock->findChildren<QAbstractButton*>(
                 QString(), Qt::FindDirectChildrenOnly)) {
            if (button->property("speedcrunchDockHeaderButton").toBool())
                DockAppearance::applyDockTitleButtonIcon(button, button->underMouse());
        }
    });
    const bool restored = m_dockLayout->hasRestoredLayout && restoreDockWidget(newDock);
    if (!restored) {
        addDockWidget(area, newDock);
        for (QDockWidget* dock : m_dockLayout->allDocks) {
            // Keep floating panels independent when opening another dock.
            if (!dock->isFloating() && dockWidgetArea(dock) == area)
                tabifyDockWidget(dock, newDock);
        }
    }
    m_dockLayout->allDocks.append(newDock);
    for (QAction* action : m_controls->keyBindingActions) {
        if (action->shortcutContext() == Qt::WindowShortcut)
            newDock->addAction(action);
    }
    m_dockLayout->restoreDockColumnOrder(newDock);
    newDock->show();
    newDock->raise();
    // Startup styles the restored docks together once their layout is ready.
    if (!m_initializingUi) {
        const GeneratedThemeSurfaces surfaces = generatedSurfaceColors(m_settings);
        DockAppearance::applyDockAppearance(this, newDock, surfaces);
        applyDockTabBarAppearance();
        updateSplitterStyleSheet();
        scheduleDockAppearanceRefresh();
    }
    if (takeFocus)
        newDock->setFocus();
}

bool MainWindow::dockIsAloneInArea(QDockWidget* dock)
{
    if (dock == nullptr || dock->isHidden() || dock->isFloating())
        return false;
    const Qt::DockWidgetArea area = dockWidgetArea(dock);
    for (QDockWidget* other : std::as_const(m_dockLayout->allDocks)) {
        if (other != dock && !other->isHidden() && !other->isFloating()
            && dockWidgetArea(other) == area) {
            return false;
        }
    }
    return true;
}

void MainWindow::fitLoneSideDockToColumns(QDockWidget* dock)
{
    // Keep the width the user chose for docks that were already open there.
    if (!dockIsAloneInArea(dock))
        return;
    const Qt::DockWidgetArea area = dockWidgetArea(dock);
    if (area != Qt::LeftDockWidgetArea && area != Qt::RightDockWidgetArea)
        return;
    fitDockToColumns(dock, area, DockFitStep::ResizeDock);
}

void MainWindow::shrinkLoneEdgeDockToMinimumHeight(QDockWidget* dock)
{
    // Keep the height the user chose for docks that were already open there.
    if (!dockIsAloneInArea(dock))
        return;
    const Qt::DockWidgetArea area = dockWidgetArea(dock);
    if (area != Qt::TopDockWidgetArea && area != Qt::BottomDockWidgetArea)
        return;
    // Measure once the dock has its final width, which sets its number of rows.
    QPointer<QDockWidget> target(dock);
    QTimer::singleShot(0, this, [this, target, area]() {
        if (!target || target->isHidden() || target->isFloating() || dockWidgetArea(target) != area)
            return;
        // Wait until an older window size from the window system is undone.
        if (m_dockLayout->keptWindowSizeRestorePending) {
            shrinkLoneEdgeDockToMinimumHeight(target);
            return;
        }
        // The main window keeps the dock at its minimum height.
        resizeDocks({target}, {1}, Qt::Vertical);
        m_dockLayout->applyPendingDockSizes();
    });
}

void MainWindow::fitDockToColumns(QDockWidget* dock, Qt::DockWidgetArea area, DockFitStep step)
{
    // Each step measures again once the previous layout change has settled.
    QPointer<QDockWidget> target(dock);
    QTimer::singleShot(0, this, [this, target, area, step]() {
        // Another dock can open in the same area between layout passes.
        if (!dockIsAloneInArea(target) || dockWidgetArea(target) != area)
            return;
        // Wait until an older window size from the window system is undone.
        if (m_dockLayout->keptWindowSizeRestorePending) {
            fitDockToColumns(target, area, step);
            return;
        }
        int missingWidth = 0;
        if (target == m_dockLayout->docks.constants)
            missingWidth = m_dockLayout->docks.constants->widget()->missingColumnsWidth();
        else if (target == m_dockLayout->docks.functions)
            missingWidth = m_dockLayout->docks.functions->widget()->missingColumnsWidth();
        else if (target == m_dockLayout->docks.units)
            missingWidth = m_dockLayout->docks.units->widget()->missingColumnsWidth();
        else if (target == m_dockLayout->docks.book)
            missingWidth = m_dockLayout->docks.book->missingContentWidth();
        if (missingWidth <= 0)
            return;

        if (step != DockFitStep::GrowWindow) {
            resizeDocks({target}, {target->width() + missingWidth}, Qt::Horizontal);
            m_dockLayout->applyPendingDockSizes();
            if (step == DockFitStep::ResizeDock)
                fitDockToColumns(target, area, DockFitStep::GrowWindow);
            return;
        }

        // The editor and keypad keep their minimum width, so the window may
        // need to grow. Never change a size that the system controls.
        if (windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen))
            return;
        QScreen* currentScreen = screen();
        if (currentScreen == nullptr)
            return;
        const QRect available = currentScreen->availableGeometry();
        const QRect frame = frameGeometry();
        const int growth = qMin(missingWidth, available.width() - frame.width());
        if (growth <= 0)
            return;
        // Keep the window on screen by moving it left when needed.
        const int overflow = frame.right() + growth - available.right();
        if (overflow > 0)
            move(qMax(available.left(), frame.left() - overflow), frame.top());
        resize(width() + growth, height());
        fitDockToColumns(target, area, DockFitStep::FinalResizeDock);
    });
}

void MainWindow::deleteDock(QDockWidget* dock)
{
    // QMainWindow retains internal layout items for dock restoration and tab
    // groups. Keep an attached dock alive and hidden instead of destroying it
    // from its Close event while Qt may still be traversing that layout.
    dock->hide();
}

void MainWindow::deleteBookDock()
{
    if (!m_dockLayout->docks.book)
        return;

    deleteDock(m_dockLayout->docks.book);
    m_controls->actions.viewFormulaBook->setChecked(false);
    m_settings->formulaBookDockVisible = false;
}

void MainWindow::deleteConstantsDock()
{
    if (!m_dockLayout->docks.constants)
        return;

    deleteDock(m_dockLayout->docks.constants);
    m_controls->actions.viewConstants->setChecked(false);
    m_settings->constantsDockVisible = false;
}

void MainWindow::deleteFunctionsDock()
{
    if (!m_dockLayout->docks.functions)
        return;

    deleteDock(m_dockLayout->docks.functions);
    m_controls->actions.viewFunctions->setChecked(false);
    m_settings->functionsDockVisible = false;
}

void MainWindow::deleteUnitsDock()
{
    if (!m_dockLayout->docks.units)
        return;

    deleteDock(m_dockLayout->docks.units);
    m_controls->actions.viewUnits->setChecked(false);
    m_settings->unitsDockVisible = false;
}

void MainWindow::deleteHistoryDock()
{
    if (!m_dockLayout->docks.history)
        return;

    deleteDock(m_dockLayout->docks.history);
    m_controls->actions.viewHistory->setChecked(false);
    m_settings->historyDockVisible = false;
}

void MainWindow::deleteVariablesDock()
{
    if (!m_dockLayout->docks.variables)
        return;

    deleteDock(m_dockLayout->docks.variables);
    m_controls->actions.viewVariables->setChecked(false);
    m_settings->variablesDockVisible = false;
}

void MainWindow::deleteUserFunctionsDock()
{
    if (!m_dockLayout->docks.userFunctions)
        return;

    deleteDock(m_dockLayout->docks.userFunctions);
    m_controls->actions.viewUserFunctions->setChecked(false);
    m_settings->userFunctionsDockVisible = false;
}

void MainWindow::deleteUserUnitsDock()
{
    if (!m_dockLayout->docks.userUnits)
        return;

    deleteDock(m_dockLayout->docks.userUnits);
    m_controls->actions.viewUserUnits->setChecked(false);
    m_settings->userUnitsDockVisible = false;
}

void MainWindow::setFunctionsDockVisible(bool b, bool takeFocus)
{
    if (b)
        createFunctionsDock(takeFocus);
    else
        deleteFunctionsDock();
}

void MainWindow::setUnitsDockVisible(bool b, bool takeFocus)
{
    if (b)
        createUnitsDock(takeFocus);
    else
        deleteUnitsDock();
}

void MainWindow::setFormulaBookDockVisible(bool b, bool takeFocus)
{
    if (b)
        createBookDock(takeFocus);
    else
        deleteBookDock();
}

void MainWindow::setExpressionPreviewDockVisible(bool visible)
{
    m_settings->expressionPreviewDockVisible = visible;
    m_controls->actions.viewExpressionPreview->setChecked(visible);
    if (!visible) {
        if (m_dockLayout->docks.expressionPreview)
            deleteDock(m_dockLayout->docks.expressionPreview);
        return;
    }
    if (m_dockLayout->docks.expressionPreview) {
        m_dockLayout->docks.expressionPreview->show();
        m_dockLayout->docks.expressionPreview->raise();
        m_dockLayout->docks.expressionPreview->scheduleRefresh();
        return;
    }

    auto* dock = new ExpressionPreviewDock(this);
    m_dockLayout->docks.expressionPreview = dock;
    dock->installEventFilter(this);
    dock->setAllowedAreas(Qt::AllDockWidgetAreas);
    connect(dock, &ExpressionPreviewDock::refreshRequested, this, [this, dock]() {
        dock->setExpression(m_workspace->activeEditor ? m_workspace->activeEditor->text() : QString(), m_evaluator);
    });
    connect(this, &MainWindow::variablesChanged, dock, &ExpressionPreviewDock::scheduleRefresh);
    connect(this, &MainWindow::functionsChanged, dock, &ExpressionPreviewDock::scheduleRefresh);
    connect(this, &MainWindow::syntaxHighlightingChanged, dock, &ExpressionPreviewDock::scheduleRefresh);
    addTabifiedDock(dock, false, Qt::BottomDockWidgetArea);
    dock->scheduleRefresh();
}

void MainWindow::setPlotsDockVisible(bool visible)
{
    m_settings->plotsDockVisible = visible;
    m_controls->actions.viewPlots->setChecked(visible);
    auto*& dock = m_dockLayout->docks.plots;
    if (!visible) {
        if (dock)
            deleteDock(dock);
        return;
    }
    if (dock) {
        dock->show();
        dock->raise();
        return;
    }

    dock = new GenericDock<PlotsWidget>("MainWindow", QT_TR_NOOP("Plots"), this);
    dock->setObjectName(QStringLiteral("PlotsDock"));
    dock->setAllowedAreas(Qt::AllDockWidgetAreas);
    dock->installEventFilter(this);
    auto* plots = dock->widget();
    const QJsonObject state = QJsonDocument::fromJson(m_settings->plotsStateJson.toUtf8()).object();
    plots->restoreState(state.value(QStringLiteral("expressions")).toArray(),
                        state.value(QStringLiteral("view")).toObject());
    const auto refresh = [this]() { refreshPlotsEvaluator(); };
    const auto savePlotState = [this, plots]() {
        const QJsonArray expressions = plots->expressions();
        const QJsonObject state{{QStringLiteral("expressions"), expressions},
                                {QStringLiteral("view"), plots->viewState()}};
        m_settings->plotsStateJson = QString::fromUtf8(QJsonDocument(state).toJson(QJsonDocument::Compact));
        // All windows show the same plot rows. Give the others these rows,
        // so that a later save there does not bring back older ones. Each
        // window keeps its own view.
        for (const QPointer<MainWindow>& window : MainWindowRegistry::allMainWindows()) {
            if (!window || window == this || !window->m_dockLayout->docks.plots)
                continue;
            PlotsWidget* other = window->m_dockLayout->docks.plots->widget();
            if (other->expressions() != expressions)
                other->restoreState(expressions, other->viewState());
        }
    };
    connect(plots, &PlotsWidget::expressionsChanged, this, savePlotState);
    connect(plots, &PlotsWidget::expressionsChanged, this, refresh);
    connect(plots, &PlotsWidget::expressionRowAdded, this, [this, dock]() {
        DockAppearance::applyDockAppearance(this, dock, generatedSurfaceColors(m_settings), false);
    });
    connect(plots, &PlotsWidget::viewChanged, this, savePlotState);
    connect(this, &MainWindow::variablesChanged, plots, refresh);
    connect(this, &MainWindow::functionsChanged, plots, refresh);
    connect(this, &MainWindow::unitsChanged, plots, refresh);
    connect(this, &MainWindow::historyChanged, plots, refresh);
    connect(this, &MainWindow::angleUnitChanged, plots, refresh);
    connect(this, &MainWindow::complexNumbersChanged, plots, refresh);
    connect(this, &MainWindow::radixCharacterChanged, plots, refresh);
    connect(this, &MainWindow::resultRoundingModeChanged, plots, refresh);
    addTabifiedDock(dock, false, Qt::RightDockWidgetArea);
    DockListStyle::refreshWhenExposed(plots, [plots]() { plots->resumeSampling(); });
    refresh();
}

void MainWindow::refreshPlotsEvaluator()
{
    // Pane focus also sends session notifications to the other docks.
    if (m_sessionRestorePending || m_notifyingSessionActivation)
        return;

    if (auto* dock = m_dockLayout->docks.plots) {
        dock->widget()->setEvaluator(m_workspace->activeSession ? m_evaluator : nullptr,
                                     m_controls->status.selectedAngleUnit);
    }
}

void MainWindow::setConstantsDockVisible(bool b, bool takeFocus)
{
    if (b)
        createConstantsDock(takeFocus);
    else
        deleteConstantsDock();
}

void MainWindow::setHistoryDockVisible(bool b, bool takeFocus)
{
    if (b)
        createHistoryDock(takeFocus);
    else
        deleteHistoryDock();
}

void MainWindow::setVariablesDockVisible(bool b, bool takeFocus)
{
    if (b)
        createVariablesDock(takeFocus);
    else
        deleteVariablesDock();
}

void MainWindow::setUserFunctionsDockVisible(bool b, bool takeFocus)
{
    if (b)
        createUserFunctionsDock(takeFocus);
    else
        deleteUserFunctionsDock();
}

void MainWindow::setUserUnitsDockVisible(bool b, bool takeFocus)
{
    if (b)
        createUserUnitsDock(takeFocus);
    else
        deleteUserUnitsDock();
}

void MainWindow::restoreWindowLayoutState(const QByteArray& state)
{
    m_dockLayout->restoreWindowLayoutState(state);
}

void MainWindowDockLayout::beforeWindowResize(QObject* o, QEvent* e)
{
    // This filter is on the application, so it gets the window's own Resize
    // event before the layout squeezes the docks for an older size.
    if (o == &m_window && e && e->type() == QEvent::Resize && e->spontaneous()
        && !keptWindowSizeRestorePending
        && shouldRestoreKeptWindowSize(static_cast<QResizeEvent*>(e)->size())) {
        rememberKeptDockSizes();
    }
}

std::optional<bool> MainWindowDockLayout::filterDockClose(QObject* o, QEvent* e)
{
    if (o == docks.book) {
        if (e->type() == QEvent::Close) {
            m_window.deleteBookDock();
            return true;
        }
        return false;
    }

    if (o == docks.expressionPreview && e->type() == QEvent::Close) {
        m_window.setExpressionPreviewDockVisible(false);
        return true;
    }

    if (o == docks.plots && e->type() == QEvent::Close) {
        m_window.setPlotsDockVisible(false);
        return true;
    }

    if (o == docks.bitField) {
        if (e->type() == QEvent::Close) {
            m_window.deleteBitField();
            return true;
        }
        return false;
    }

    if (o == docks.constants) {
        if (e->type() == QEvent::Close) {
            m_window.deleteConstantsDock();
            return true;
        }
        return false;
    }

    if (o == docks.functions) {
        if (e->type() == QEvent::Close) {
            m_window.deleteFunctionsDock();
            return true;
        }
        return false;
    }

    if (o == docks.units) {
        if (e->type() == QEvent::Close) {
            m_window.deleteUnitsDock();
            return true;
        }
        return false;
    }

    if (o == docks.history) {
        if (e->type() == QEvent::Close) {
            m_window.deleteHistoryDock();
            return true;
        }
        return false;
    }

    if (o == docks.variables) {
        if (e->type() == QEvent::Close) {
            m_window.deleteVariablesDock();
            return true;
        }
        return false;
    }

    if (o == docks.userFunctions) {
        if (e->type() == QEvent::Close) {
            m_window.deleteUserFunctionsDock();
            return true;
        }
        return false;
    }

    if (o == docks.userUnits) {
        if (e->type() == QEvent::Close) {
            m_window.deleteUserUnitsDock();
            return true;
        }
        return false;
    }

    return std::nullopt;
}
