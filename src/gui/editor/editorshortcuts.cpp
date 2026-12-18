// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/editor/editor.h"

#include "core/settings/settings.h"
#include "gui/editor/editorcompletion.h"
#include "gui/input/keybindings.h"

#include <QAction>
#include <QKeyEvent>

void Editor::refreshKeyBindings()
{
    for (const KeyBindings::Action& definition : KeyBindings::editorActions()) {
        QAction* action = m_keyBindingActions.value(definition.id);
        if (!action) {
            action = new QAction(this);
            action->setObjectName(QStringLiteral("KeyBinding.") + definition.id);
            action->setShortcutContext(Qt::WidgetShortcut);
            addAction(action);
            connect(action, &QAction::triggered, this, [this, id = definition.id]() {
                triggerKeyBinding(id);
            });
            m_keyBindingActions.insert(definition.id, action);
        }
        action->setText(definition.label);
        action->setShortcuts(KeyBindings::shortcuts(definition, Settings::instance()->keyBindings));
    }
    updateHistoryKeyBindings();
}

bool Editor::historyKeyBindingEnabled(const QString& id) const
{
    if (!m_historyArrowNavigationEnabled)
        return false;
    const Settings* settings = Settings::instance();
    return settings->keyBindings.contains(id)
        || settings->upDownArrowBehavior == Settings::UpDownArrowBehaviorAlways
        || (settings->upDownArrowBehavior == Settings::UpDownArrowBehaviorSingleLineOnly
            && height() <= sizeHint().height());
}

void Editor::updateHistoryKeyBindings()
{
    for (const QString& id : {QStringLiteral("editorHistoryPrevious"), QStringLiteral("editorHistoryNext")}) {
        if (QAction* action = m_keyBindingActions.value(id))
            action->setEnabled(historyKeyBindingEnabled(id));
    }
    for (const QString& id : {QStringLiteral("settingsDisplayZoomIn"), QStringLiteral("settingsDisplayZoomOut")}) {
        if (QAction* action = m_keyBindingActions.value(id))
            action->setEnabled(m_historyArrowNavigationEnabled);
    }
}

void Editor::triggerKeyBinding(const QString& id)
{
    if (id == QLatin1String("editorConstants")) {
        showConstantCompletion();
    } else if (id == QLatin1String("editorWrapAsUnit")) {
        toggleUnitBrackets();
    } else if (id == QLatin1String("editorHistoryPrevious")) {
        dismissCurrentAutoCalc();
        historyBack();
    } else if (id == QLatin1String("editorHistoryNext")) {
        dismissCurrentAutoCalc();
        historyForward();
    } else if (id == QLatin1String("settingsDisplayZoomIn")) {
        emit shiftUpPressed();
    } else if (id == QLatin1String("settingsDisplayZoomOut")) {
        emit shiftDownPressed();
    } else if (id == QLatin1String("resultsScrollPageUp")) {
        emit pageUpPressed();
    } else if (id == QLatin1String("resultsScrollPageDown")) {
        emit pageDownPressed();
    } else if (id == QLatin1String("resultsScrollLineUp")) {
        emit shiftPageUpPressed();
    } else if (id == QLatin1String("resultsScrollLineDown")) {
        emit shiftPageDownPressed();
    } else if (id == QLatin1String("resultsScrollTop")) {
        emit controlPageUpPressed();
    } else if (id == QLatin1String("resultsScrollBottom")) {
        emit controlPageDownPressed();
    }
}

bool Editor::event(QEvent* event)
{
    if (event->type() == QEvent::ShortcutOverride) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        updateHistoryKeyBindings();
        if (reservesCompletionKey(keyEvent)) {
            keyEvent->accept();
            return true;
        }
        for (QAction* action : m_keyBindingActions) {
            if (!action->isEnabled())
                continue;
            for (const QKeySequence& sequence : action->shortcuts()) {
                if (KeyBindings::startsWith(sequence, keyEvent)) {
                    keyEvent->ignore();
                    return true;
                }
            }
        }
    }
    if (event->type() == QEvent::KeyPress) {
        QKeyEvent* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Tab && m_completion->handleEditorKeyPress(keyEvent))
            return true;
    }

    return QPlainTextEdit::event(event);
}

bool Editor::dispatchKeyShortcut(QKeyEvent* event)
{
    // Commands run before opening an edit block, so a popup cannot emit an
    // unrelated textChanged signal and lose focus to the active pane.
    updateHistoryKeyBindings();
    for (auto action = m_keyBindingActions.cbegin(); action != m_keyBindingActions.cend(); ++action) {
        if (action.value()->isEnabled()
            && KeyBindings::matchesSingleKey(action.value()->shortcuts(), event)) {
            triggerKeyBinding(action.key());
            event->accept();
            return true;
        }
    }
    if (KeyBindings::suppressStandardKey(Settings::instance()->keyBindings, event)) {
        event->accept();
        return true;
    }

    // Shortcut text can contain control characters or printable letters.
    // Let Qt perform the edit before any expression insertion rules run.
    if (event->matches(QKeySequence::Undo)
        || event->matches(QKeySequence::Redo)
        || event->matches(QKeySequence::Cut)
        || event->matches(QKeySequence::Paste)) {
        QPlainTextEdit::keyPressEvent(event);
        return true;
    }
    if (event->matches(QKeySequence::Copy)) {
        emit copySequencePressed();
        event->accept();
        return true;
    }
    if (event->matches(QKeySequence::SelectAll)) {
        QPlainTextEdit::keyPressEvent(event);
        if (textCursor().hasSelection())
            checkSelectionAutoCalc();
        else
            checkAutoCalc();
        event->accept();
        return true;
    }
    return false;
}

bool Editor::dispatchNavigationKey(QKeyEvent* event)
{
    const int key = event->key();
    switch (key) {
    case Qt::Key_Left:
    case Qt::Key_Right:
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_Home:
    case Qt::Key_End:
        dismissCurrentAutoCalc();
        break;
    default:
        break;
    }
    switch (key) {
    case Qt::Key_Tab:
        // setTabChangesFocus() still allows entering a Tab character when
        // there's no other widgets to change focus to. To avoid that,
        // explicitly consume any Tabs that make it here.
        event->accept();
        return true;

    case Qt::Key_Enter:
    case Qt::Key_Return:
        triggerEnter();
        event->accept();
        return true;

    case Qt::Key_Escape:
        dismissCurrentAutoCalc();
        emit escapePressed();
        event->accept();
        return true;

    case Qt::Key_Up:
    case Qt::Key_Down:
        QPlainTextEdit::keyPressEvent(event);
        event->accept();
        return true;

    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
        QPlainTextEdit::keyPressEvent(event);
        event->accept();
        return true;

    default:
        break;
    }
    return false;
}
