// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/mainwindow/mainwindow.h"
#include "gui/mainwindow/mainwindowcontrols.h"
#include "gui/mainwindow/mainwindowworkspace.h"

#include "core/evaluator/evaluator.h"
#include "core/session/session.h"
#include "core/session/sessionstore.h"
#include "gui/display/resultdisplay.h"
#include "gui/docks/dockappearance.h"
#include "gui/editor/editor.h"
#include "gui/plots/plotswidget.h"
#include "gui/theme/themeappearance.h"

#include <QLineEdit>
#include <QMessageBox>
#include <QStackedWidget>

#include <utility>

void MainWindow::newPlotTab()
{
    const auto sessions = sessionsAcrossWindows();
    QString name;
    for (int i = 1; ; ++i) {
        name = QStringLiteral("Plots-%1").arg(i);
        const QString key = SessionKey::make(name, true);
        if (!SessionStore::loadedSessionNameExists(sessions, key)
            && !SessionStore::sessionFileExists(SessionStore::sessionFilePath(key)))
            break;
    }

    auto* session = new Session;
    session->setName(name);
    session->createPlot(m_controls->status.selectedAngleUnit);
    m_workspace->loadedSessions.insert(session->key(), session);
    applyUserDefinitions();
    activateSession(session);
    saveSessionToDefaultPath();
    saveSessionLayout(false);
}

void MainWindow::clearPlot(bool reset)
{
    Session* session = m_workspace->activeSession;
    auto* plots = m_workspace->plotPages.value(session).data();
    if (!plots)
        return;

    if (reset || !m_settings->skipClearSessionConfirmation) {
        const auto title = reset ? tr("Reset Plot") : tr("Clear Expressions");
        const auto question = reset ? tr("Clear all expressions and restore the default plot settings?")
                                    : tr("Clear all expressions and keep the current plot settings?");
        if (QMessageBox::question(this, title, question, QMessageBox::Yes | QMessageBox::No,
                                  QMessageBox::No) != QMessageBox::Yes || session != m_workspace->activeSession)
            return;
    }
    if (reset)
        session->createPlot(m_controls->status.selectedAngleUnit);
    PlotSession& state = session->plot();
    state.expressions = {};
    state.focusedExpression = 0;
    plots->setEvaluator(session->evaluator(), state.angleUnit);
    plots->restoreState({}, state.view);
    DockAppearance::applyPlotAppearance(plots, ThemeAppearance::generatedSurfaceColors(m_settings));
    plots->currentExpression()->setFocus();
    saveSessionToDefaultPath();
}

QLineEdit* MainWindowWorkspace::plotInput() const
{
    const auto* plots = plotPages.value(activeSession).data();
    return plots ? plots->currentExpression() : nullptr;
}

void MainWindowWorkspace::refreshPlotAppearance()
{
    if (plotPages.isEmpty())
        return;
    const auto surfaces = ThemeAppearance::generatedSurfaceColors(m_window.m_settings);
    for (const auto& plots : std::as_const(plotPages)) {
        if (plots)
            DockAppearance::applyPlotAppearance(plots, surfaces);
    }
}

void MainWindowWorkspace::refreshPlots()
{
    if (m_window.m_sessionRestorePending || m_window.m_notifyingSessionActivation)
        return;
    for (auto it = plotPages.cbegin(); it != plotPages.cend(); ++it) {
        // The window can still be hidden when startup applies global definitions.
        if (it.value() && !it.value()->isHidden())
            it.value()->setEvaluator(it.key()->evaluator(), it.key()->plot().angleUnit);
    }
}

void MainWindowWorkspace::showPage(ResultDisplay* display, Session* session)
{
    QWidget* calculation = display->parentWidget();
    auto* stack = qobject_cast<QStackedWidget*>(calculation->parentWidget());
    if (!stack)
        return;
    if (!session->isPlot()) {
        if (stack->currentWidget() != calculation) {
            stack->setCurrentWidget(calculation);
            if (display == activeDisplay)
                activeEditor->setFocus();
        }
        return;
    }

    // Create a page only when the tab is shown. Keep its samples and undo
    // history while another tab covers it. The session owns the saved data.
    auto* plots = plotPages.value(session).data();
    PlotSession& state = session->plot();
    if (!plots) {
        plots = new PlotsWidget(stack);
        plotPages.insert(session, plots);
        plots->restoreState(state.expressions, state.view, state.focusedExpression);
        const auto style = [this, plots]() {
            DockAppearance::applyPlotAppearance(plots, ThemeAppearance::generatedSurfaceColors(m_window.m_settings));
        };
        style();
        QObject::connect(plots, &PlotsWidget::expressionRowAdded, plots, style);
        auto* evaluator = session->evaluator();
        QObject::connect(evaluator, &QObject::destroyed, &m_window, [this, session]() {
            pendingPlotSaves.remove(session);
            if (auto page = plotPages.take(session))
                page->deleteLater();
        });
        const auto save = [this, session]() { m_window.saveSessionToDefaultPath(session); };
        QObject::connect(plots, &PlotsWidget::editStateChanged, &m_window, &MainWindow::syncEditMenuActionState);
        QObject::connect(plots, &PlotsWidget::expressionsChanged, evaluator, [plots, session, save]() {
            session->plot().expressions = plots->expressions();
            session->plot().focusedExpression = plots->focusedExpression();
            save();
        });
        QObject::connect(plots, &PlotsWidget::focusedExpressionChanged, evaluator, [plots, session, save]() {
            session->plot().focusedExpression = plots->focusedExpression();
            save();
        });
        QObject::connect(plots, &PlotsWidget::viewChanged, evaluator, [plots, session, save]() {
            session->plot().view = plots->viewState();
            save();
        });
        QObject::connect(plots, &PlotsWidget::angleUnitChanged, evaluator, [session, save](char unit) {
            session->plot().angleUnit = unit;
            save();
        });
    }
    if (stack->indexOf(plots) < 0)
        stack->addWidget(plots);
    const bool switching = stack->currentWidget() != plots;
    plots->setEvaluator(session->evaluator(), state.angleUnit);
    stack->setCurrentWidget(plots);
    if (display == activeDisplay) {
        m_window.hideStateLabel();
        m_window.syncEditMenuActionState();
        if (switching)
            plots->currentExpression()->setFocus(Qt::OtherFocusReason);
    }
}
