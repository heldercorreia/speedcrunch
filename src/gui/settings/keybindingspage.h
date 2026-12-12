// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_KEYBINDINGSPAGE_H
#define GUI_KEYBINDINGSPAGE_H

#include "gui/input/keybindings.h"
#include "gui/settings/settingsdialog.h"

#include <functional>

class QAction;
class QKeySequenceEdit;
class QLabel;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

// The keyboard shortcuts page of the Settings dialog. Changes wait for OK or
// Apply of the dialog.
class KeyBindingsPage : public SettingsPageWidget {
    Q_OBJECT

public:
    KeyBindingsPage(const QList<KeyBindings::Action>& actions,
                    const KeyBindings::Overrides& overrides, QWidget* parent = nullptr);
    ~KeyBindingsPage() override;
    KeyBindings::Overrides overrides() const { return m_overrides; }
    // Reads the saved shortcuts when they change outside this page.
    void setSavedOverrides(std::function<KeyBindings::Overrides()> savedOverrides);

    bool hasPendingChanges() const override;
    bool applyChanges() override;
    void discardChanges() override;
    void refresh() override;
    bool search(const QStringList& words, const QString& context) override;
    void focusFirstMatch() override;

signals:
    void shortcutsApplied(const KeyBindings::Overrides& overrides);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct ShortcutEditor {
        QKeySequenceEdit* input;
        QAction* disable;
        QAction* restore;
        QKeySequence original;
    };

    QList<KeyBindings::Action> m_actions;
    KeyBindings::Overrides m_overrides;
    KeyBindings::Overrides m_appliedOverrides;
    std::function<KeyBindings::Overrides()> m_savedOverrides;
    QMap<QString, QTreeWidgetItem*> m_items;
    QMap<QString, ShortcutEditor> m_editors;
    QStringList m_searchWords;
    QString m_searchContext;
    QTreeWidget* m_tree;
    QLabel* m_hint;
    QPushButton* m_restoreAll;
    bool m_committing = false;
    bool m_discarding = false;

    const KeyBindings::Action* definition(const QString& id) const;
    void focusEditor(const QString& id);
    void updateRows(bool discardEdits = false);
    void updatePlaceholder(const QString& id);
    void updateButtons();
    bool hasPendingShortcuts() const;
    void filterActions();
    bool assignShortcut(const QString& id, const QList<QKeySequence>& shortcuts);
    bool commitShortcut(const QString& id);
    bool commitPendingShortcuts();
};

#endif
