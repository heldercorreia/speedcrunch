// SPDX-FileCopyrightText: 2007-2020, 2022, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/mainwindow/mainwindow.h"
#include "gui/mainwindow/mainwindowcontrols.h"
#include "gui/mainwindow/mainwindowdocklayout.h"
#include "gui/mainwindow/mainwindowworkspace.h"

#include "base/startupdiagnostics.h"
#include "gui/docks/genericdock.h"
#include "gui/docks/manualwidget.h"
#include "gui/editor/editor.h"
#include "gui/mainwindow/mainwindowregistry.h"
#include "gui/display/resultdisplay.h"

#include <QAction>
#include <QApplication>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMenu>
#include <QMenuBar>
#include <QSet>

using MainWindowRegistry::allMainWindows;

void MainWindow::createActionShortcuts()
{
    StartupDiagnostics::Scope timing("Create shortcuts");
    QList<QKeySequence> newTabBindings = QKeySequence::keyBindings(QKeySequence::AddTab);
    for (const QKeySequence& binding : QKeySequence::keyBindings(QKeySequence::New)) {
        if (!newTabBindings.contains(binding))
            newTabBindings.append(binding);
    }
    m_controls->actions.sessionNewTab->setShortcuts(newTabBindings);
    m_controls->actions.sessionOpen->setShortcuts(QKeySequence::Open);
    m_controls->actions.sessionClose->setShortcuts(QKeySequence::Close);
    m_controls->actions.sessionClear->setShortcut(Qt::CTRL | Qt::Key_L);
    m_controls->actions.sessionReopen->setShortcut(Qt::CTRL | Qt::SHIFT | Qt::Key_T);
    m_controls->actions.editUndo->setShortcuts(QKeySequence::Undo);
    m_controls->actions.editRedo->setShortcuts(QKeySequence::Redo);
    m_controls->actions.editCut->setShortcuts(QKeySequence::Cut);
    m_controls->actions.sessionNewPrivate->setShortcut(Qt::CTRL | Qt::SHIFT | Qt::Key_N);
    // Let this QAction own Quit; a separate standard-key QShortcut would
    // duplicate Ctrl+Q on Linux and make the shortcut ambiguous.
    m_controls->actions.sessionQuit->setShortcut(Qt::CTRL | Qt::Key_Q);
    m_controls->actions.editCopyLastResult->setShortcut(Qt::CTRL | Qt::Key_R);
    m_controls->actions.editCopy->setShortcut(Qt::CTRL | Qt::Key_C);
    m_controls->actions.editPaste->setShortcut(Qt::CTRL | Qt::Key_V);
    m_controls->actions.editSelectExpression->setShortcut(Qt::CTRL | Qt::Key_A);
    m_controls->actions.editWrapSelection->setShortcuts({
        QKeySequence(Qt::CTRL | Qt::Key_ParenLeft),
        QKeySequence(Qt::CTRL | Qt::Key_ParenRight)
    });
    m_controls->actions.viewBitfield->setShortcut(Qt::CTRL | Qt::Key_8);
    m_controls->actions.viewConstants->setShortcut(Qt::CTRL | Qt::Key_2);
    m_controls->actions.viewFullScreenMode->setShortcut(Qt::Key_F11);
    m_controls->actions.viewFunctions->setShortcut(Qt::CTRL | Qt::Key_3);
    m_controls->actions.viewUnits->setShortcut(Qt::CTRL | Qt::Key_9);
    m_controls->actions.viewHistory->setShortcut(Qt::CTRL | Qt::Key_7);
    m_controls->actions.viewFormulaBook->setShortcut(Qt::CTRL | Qt::Key_1);
    m_controls->actions.viewStatusBar->setShortcut(Qt::CTRL | Qt::Key_B);
    m_controls->actions.viewVariables->setShortcut(Qt::CTRL | Qt::Key_4);
    m_controls->actions.viewUserFunctions->setShortcut(Qt::CTRL | Qt::Key_5);
    m_controls->actions.viewUserUnits->setShortcut(Qt::CTRL | Qt::Key_6);
    m_controls->actions.settingsResultFormatGeneral->setShortcut(Qt::Key_F2);
    m_controls->actions.settingsResultFormatFixed->setShortcut(Qt::Key_F3);
    m_controls->actions.settingsResultFormatEngineering->setShortcut(Qt::Key_F4);
    m_controls->actions.settingsResultFormatScientific->setShortcut(Qt::Key_F5);
    m_controls->actions.settingsResultFormatOctal->setShortcut(Qt::Key_F7);
    m_controls->actions.settingsResultFormatHexadecimal->setShortcut(Qt::Key_F8);
    m_controls->actions.settingsResultFormatSexagesimal->setShortcut(Qt::Key_F9);
    m_controls->actions.settingsResultFormatBinary->setShortcut(Qt::Key_F10);
    m_controls->actions.contextHelp->setShortcut(Qt::Key_F1);
    // Cmd+, on macOS, as in other apps there.
    m_controls->actions.settingsDialog->setShortcut(Qt::CTRL | Qt::Key_Comma);

    m_controls->actions.viewSplitRight->setShortcut(QKeySequence(QStringLiteral("Ctrl+\\")));
    m_controls->actions.viewSplitDown->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+\\")));
#if defined(Q_OS_MACOS)
    m_controls->actions.navigationNextTab->setShortcut(Qt::CTRL | Qt::ALT | Qt::Key_Right);
    m_controls->actions.navigationPreviousTab->setShortcut(Qt::CTRL | Qt::ALT | Qt::Key_Left);
#else
    m_controls->actions.navigationNextTab->setShortcut(Qt::CTRL | Qt::Key_PageDown);
    m_controls->actions.navigationPreviousTab->setShortcut(Qt::CTRL | Qt::Key_PageUp);
#endif
    m_controls->actions.navigationNextFocus->setShortcut(Qt::Key_F6);
    m_controls->actions.navigationPreviousFocus->setShortcut(Qt::SHIFT | Qt::Key_F6);
    for (const KeyBindings::Action& definition : KeyBindings::editorActions()) {
        if (QAction* action = m_controls->keyBindingActions.value(definition.id)) {
            // The editor owns these bindings. Menus still show the same keys.
            action->setShortcutContext(Qt::WidgetShortcut);
            action->setShortcuts(definition.defaults);
        }
    }
    for (QAction* action : m_controls->keyBindingActions) {
        action->setProperty("defaultShortcuts", QVariant::fromValue(action->shortcuts()));
        if (action->shortcutContext() == Qt::WindowShortcut)
            addAction(action);
    }
    applyKeyBindings();

    // The notation menus are standalone popups, so register their shortcuts
    // with the window even when those menus and the status bar are hidden.
    addActions({m_controls->actions.settingsResultFormatGeneral,
                m_controls->actions.settingsResultFormatFixed,
                m_controls->actions.settingsResultFormatEngineering,
                m_controls->actions.settingsResultFormatScientific,
                m_controls->actions.settingsResultFormatOctal,
                m_controls->actions.settingsResultFormatHexadecimal,
                m_controls->actions.settingsResultFormatSexagesimal,
                m_controls->actions.settingsResultFormatBinary});
}

void MainWindow::applyKeyBindings()
{
    for (auto entry = m_settings->keyBindings.begin(); entry != m_settings->keyBindings.end();) {
        if (!KeyBindings::isConfigurable(entry.key()))
            entry = m_settings->keyBindings.erase(entry);
        else
            ++entry;
    }
    for (auto entry = m_controls->keyBindingActions.cbegin(); entry != m_controls->keyBindingActions.cend(); ++entry) {
        QAction* action = entry.value();
        const KeyBindings::Action definition = {
            entry.key(), {}, {}, action->property("defaultShortcuts").value<QList<QKeySequence>>()
        };
        action->setShortcuts(KeyBindings::shortcuts(definition, m_settings->keyBindings));
    }
    for (Editor* editor : m_workspace->splitPaneEditors())
        editor->refreshKeyBindings();
}

bool MainWindow::matchesKeyBinding(const QString& id, const QKeyEvent* event) const
{
    const QAction* action = m_controls->keyBindingActions.value(id);
    return action && action->isEnabled() && KeyBindings::matchesSingleKey(action->shortcuts(), event);
}

QList<KeyBindings::Action> MainWindow::keyBindingDefinitions() const
{
    QList<KeyBindings::Action> definitions;
    QSet<QString> seen;
    const auto append = [&](QAction* action, const QString& category) {
        const QString id = action->property("keyBindingId").toString();
        if (id.isEmpty() || !KeyBindings::isConfigurable(id)
            || seen.contains(id) || action->text().isEmpty()
            || action == m_controls->actions.settingsAppearancePresetCustom)
            return;
        seen.insert(id);
        const QString label = action == m_controls->actions.viewKeypadDisabled
            ? tr("Disable") : KeyBindings::plainText(action->text());
        definitions.append({id, category, label,
                            action->property("defaultShortcuts").value<QList<QKeySequence>>()});
    };
    std::function<void(QMenu*, const QString&)> visitMenu = [&](QMenu* menu, const QString& parent) {
        const QString title = KeyBindings::plainText(menu->title());
        const QString category = parent.isEmpty() ? title : parent + QStringLiteral(" / ") + title;
        for (QAction* action : menu->actions()) {
            if (QMenu* child = action->menu())
                visitMenu(child, category);
            else
                append(action, category);
        }
    };
    for (QAction* action : menuBar()->actions()) {
        if (action->menu())
            visitMenu(action->menu(), QString());
    }
    // These menus are used by context popups rather than the menu bar.
    const QString settingsCategory = KeyBindings::plainText(MainWindow::tr("Se&ttings"));
    const QString resultsCategory = settingsCategory
        + QStringLiteral(" / ") + KeyBindings::plainText(MainWindow::tr("&Results"));
    visitMenu(m_controls->menus.angleUnit, settingsCategory);
    visitMenu(m_controls->menus.resultFormat, resultsCategory);
    visitMenu(m_controls->menus.precision, resultsCategory);
    for (auto entry = m_controls->keyBindingActions.cbegin(); entry != m_controls->keyBindingActions.cend(); ++entry) {
        // Most settings have no menu now. The Settings dialog shows them.
        const QString category = entry.key().startsWith(QLatin1String("navigation"))
            ? tr("Navigation") : entry.key().startsWith(QLatin1String("view"))
            ? tr("View") : entry.key().startsWith(QLatin1String("settings"))
            ? settingsCategory : tr("Other");
        append(entry.value(), category);
    }
    for (const KeyBindings::Action& definition : KeyBindings::editorActions()) {
        if (!seen.contains(definition.id))
            definitions.append(definition);
    }
    return definitions;
}

void MainWindow::showKeyBindingsDialog()
{
    showSettingsPage(QStringLiteral("shortcuts"));
}

void MainWindow::applyKeyBindingsToAllWindows(const KeyBindings::Overrides& overrides)
{
    Settings* settings = Settings::instance();
    settings->keyBindings = overrides;
    settings->save();
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (window)
            window->applyKeyBindings();
    }
}

bool MainWindowControls::filterConfiguredShortcut(QObject* o, QEvent* e)
{
    if (e && (e->type() == QEvent::ShortcutOverride || e->type() == QEvent::KeyPress)
        && qApp->activeModalWidget() == nullptr && qApp->activePopupWidget() == nullptr) {
        QWidget* widget = qobject_cast<QWidget*>(o);
        if (widget && (widget->window() == &m_window || m_window.isDockWidgetDescendant(widget))) {
            auto* keyEvent = static_cast<QKeyEvent*>(e);
            Editor* editor = qobject_cast<Editor*>(widget);
            if (!editor)
                editor = qobject_cast<Editor*>(widget->parentWidget());
            const bool popupKey = editor && editor->reservesCompletionKey(keyEvent);
            const bool dockEditingKey = m_window.isDockTextInput(widget)
                && (keyEvent->matches(QKeySequence::Undo) || keyEvent->matches(QKeySequence::Redo)
                    || keyEvent->matches(QKeySequence::Cut) || keyEvent->matches(QKeySequence::Copy)
                    || keyEvent->matches(QKeySequence::Paste) || keyEvent->matches(QKeySequence::SelectAll));
            const auto* manualDock = m_window.m_dockLayout->docks.manual;
            const bool manualKey = manualDock && manualDock->isAncestorOf(widget)
                && ManualWidget::reservesKey(keyEvent);
            if (e->type() == QEvent::ShortcutOverride && !popupKey && !dockEditingKey && !manualKey) {
                for (QAction* action : keyBindingActions) {
                    if (!action->isEnabled() || action->shortcutContext() != Qt::WindowShortcut)
                        continue;
                    for (const QKeySequence& sequence : action->shortcuts()) {
                        if (KeyBindings::startsWith(sequence, keyEvent)) {
                            // Let Qt's shortcut map see configured keys before a
                            // text control claims them for its built-in bindings.
                            keyEvent->ignore();
                            return true;
                        }
                    }
                }
            }
            if (e->type() == QEvent::KeyPress
                && (qobject_cast<ResultDisplay*>(widget)
                    || qobject_cast<ResultDisplay*>(widget->parentWidget()))
                && KeyBindings::suppressStandardKey(m_window.m_settings->keyBindings, keyEvent)) {
                keyEvent->accept();
                return true;
            }
        }
    }

    return false;
}
