// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef GUI_CUSTOMKEYPADPAGE_H
#define GUI_CUSTOMKEYPADPAGE_H

#include "core/settings/settings.h"
#include "gui/settings/settingsdialog.h"

#include <QList>

#include <functional>

class QComboBox;
class QSpinBox;
class QTableWidget;

// The custom keypad on the Keypad page of the Settings dialog: the size of the
// grid and the label, behavior and text of each button. All windows share the
// layout. Like the other settings, changes wait for OK or Apply.
class CustomKeypadPage : public SettingsPageWidget {
    Q_OBJECT

public:
    // Shows the saved custom keypad.
    explicit CustomKeypadPage(QWidget* parent = nullptr);

    // Runs on Apply with the new layout. Without it, Apply only saves the
    // layout in the settings.
    void setApply(std::function<void(const Settings::CustomKeypad&)> apply);
    // The layout that the table shows, without its empty buttons.
    Settings::CustomKeypad customKeypad() const;

    bool hasPendingChanges() const override;
    bool applyChanges() override;
    void discardChanges() override;
    void refresh() override;
    bool search(const QStringList& words, const QString& context) override;
    void focusFirstMatch() override;

private:
    enum PresetLayout {
        PresetLayoutBasicWide = 0,
        PresetLayoutScientificWide = 1,
        PresetLayoutScientificNarrow = 2
    };

    struct Cell {
        QString label;
        QString text;
        Settings::CustomKeypadButtonAction action = Settings::CustomKeypadActionInsertText;
    };

    void load(const Settings::CustomKeypad& keypad);
    void setCells(const Settings::CustomKeypad& keypad);
    int cellIndex(int row, int column) const;
    void buildTableFromCells();
    void rebuildCellStorage(int rows, int columns);
    void applyPresetLayout(PresetLayout presetLayout);
    QList<Cell> readCellsFromTable() const;

    QSpinBox* m_rowsSpin;
    QSpinBox* m_columnsSpin;
    QComboBox* m_presetCombo;
    QTableWidget* m_table;
    QList<Cell> m_cells;
    int m_currentRows = 1;
    int m_currentColumns = 1;
    // The saved layout, and the same layout as the table shows it.
    Settings::CustomKeypad m_saved;
    Settings::CustomKeypad m_loaded;
    std::function<void(const Settings::CustomKeypad&)> m_apply;
};

#endif
