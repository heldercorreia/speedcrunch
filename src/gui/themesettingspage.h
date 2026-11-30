// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_THEMESETTINGSPAGE_H
#define GUI_THEMESETTINGSPAGE_H

#include "gui/settingsdialog.h"

#include "core/colorscheme.h"

#include <QMap>
#include <QVector>

class Editor;
class QJsonObject;
class QListWidget;
class QListWidgetItem;
class QPlainTextEdit;
class SyntaxHighlighter;
enum class ThemePolarity;

// The theme page of the Settings dialog: lists of light and dark themes, a
// preview, the colors of a custom theme, and Import and Export. Like the other
// settings, a new theme waits for OK or Apply.
class ThemeSettingsPage : public SettingsPageWidget {
public:
    struct PreviewMetrics {
        int scrollBarWidth = 0;
        // The space around the line of the expression editor.
        int editorPadding = 0;
    };

    ThemeSettingsPage(const PreviewMetrics& metrics, std::function<void()> applyToWindows,
                      QWidget* parent = nullptr);
    bool hasPendingChanges() const override;
    bool applyChanges() override;
    void discardChanges() override;
    void refresh() override;
    void updateFromDialog(const SettingsDialog& dialog) override;
    bool search(const QStringList& words, const QString& context) override;
    void focusFirstMatch() override;

private:
    void loadFromSettings();
    void setColorsFromScheme(const ColorScheme& scheme);
    QJsonObject colorSchemeJsonObject() const;
    void applyColorsToControls();
    void applyPreview();
    void restoreScroll(QListWidget* list, int scrollValue);
    void restorePressedScroll(QListWidget* list);
    void clearSelection(QListWidget* list);
    void populateThemeList(QListWidget* list, ThemePolarity filter, const QStringList& schemeNames);
    bool showSelectedTheme(QListWidget* list);
    void populateThemeLists();
    void handleThemeSelection(QListWidget* currentList, QListWidget* otherList, QListWidgetItem* current);
    void chooseColor(ColorScheme::Role role);

    static QString writableColorSchemesPath();
    void importTheme();
    void exportTheme();

    PreviewMetrics m_metrics;
    std::function<void()> m_applyToWindows;
    QVector<QPair<QString, ColorScheme::Role>> m_roleEntries;
    QMap<ColorScheme::Role, QColor> m_colorsByRole;
    QMap<ColorScheme::Role, QPushButton*> m_roleButtons;
    QHash<QListWidget*, int> m_pressedScrollValues;
    bool m_primaryColorExplicit = false;
    QString m_selectedSchemeName;
    bool m_isCustomScheme = false;
    // The colors changed since the custom theme was loaded or applied.
    bool m_customEdited = false;
    QString m_loadedChoice;
    QString m_loadedCustomJson;
    QString m_previewFontText;
    QListWidget* m_lightList = nullptr;
    QListWidget* m_darkList = nullptr;
    QWidget* m_previewWidget = nullptr;
    QPlainTextEdit* m_preview = nullptr;
    SyntaxHighlighter* m_previewHighlighter = nullptr;
    QWidget* m_previewScrollbarTrack = nullptr;
    QWidget* m_previewScrollbar = nullptr;
    Editor* m_editorPreview = nullptr;
};

#endif
