// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_RESULTSLOTSPAGE_H
#define GUI_RESULTSLOTSPAGE_H

#include "gui/settings/notationandprecisiondialog.h"
#include "gui/settings/settingsdialog.h"

// The result lines on the Format tab of the Settings dialog. Only the main
// line belongs to each window. All windows share the extra lines.
class ResultSlotsPage : public SettingsPageWidget {
    Q_OBJECT

public:
    explicit ResultSlotsPage(QWidget* parent = nullptr);
    void setBindings(std::function<ResultSlots()> load, std::function<void(const ResultSlots&)> apply,
                     std::function<void(bool)> applyKeepLargeFixed);
    bool hasPendingChanges() const override;
    bool hasPendingCurrentWindowChanges() const override;
    bool applyChanges() override;
    void discardChanges() override;
    void refresh() override;
    void targetChanged() override;
    bool search(const QStringList& words, const QString& context) override;

private:
    static bool sameMainLine(const ResultSlots& first, const ResultSlots& second);

    // The table can only show some values, so compare with what it shows.
    void show(const ResultSlots& loaded);
    void loadKeepLargeFixed();
    void replaceMainLine(const ResultSlots& current);

    ResultSlotsEditor* m_editor;
    QCheckBox* m_keepLargeFixed;
    ResultSlots m_loaded;
    bool m_loadedKeepLargeFixed = false;
    std::function<ResultSlots()> m_load;
    std::function<void(const ResultSlots&)> m_apply;
    std::function<void(bool)> m_applyKeepLargeFixed;
};

#endif
