// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_USERDEFINITIONSPAGE_H
#define GUI_USERDEFINITIONSPAGE_H

#include "gui/settingsdialog.h"

class MainWindow;
class QPlainTextEdit;
class SyntaxHighlighter;

// What a check of the user definitions found.
struct UserDefinitionsCheck {
    int variables = 0;
    int functions = 0;
    int units = 0;
    QList<int> errorLines;
};

// The user definitions, a section of the Settings dialog. All sessions load
// them.
class UserDefinitionsPage : public SettingsPageWidget {
public:
    explicit UserDefinitionsPage(QWidget* parent = nullptr);

    // The window gives the theme, and checks and applies the definitions.
    void setBindings(MainWindow* window, std::function<UserDefinitionsCheck(const QString&)> check,
                     std::function<void(const QString&)> apply);
    bool hasPendingChanges() const override;
    bool applyChanges() override;
    void discardChanges() override;
    void refresh() override;
    bool search(const QStringList& words, const QString& context) override;
    void focusFirstMatch() override;

private:
    static QString lineList(const QList<int>& lines);
    void showCheck();

    // Puts the text cursor at the start of a line.
    void showLine(int line);
    void load();
    void updateLineNumbers();
    void updateLineNumberColors();
    void updateTheme();

    QLabel* m_info = nullptr;
    QPlainTextEdit* m_editor = nullptr;
    QPlainTextEdit* m_lineNumbers = nullptr;
    SyntaxHighlighter* m_highlighter = nullptr;
    QString m_loaded;
    std::function<UserDefinitionsCheck(const QString&)> m_check;
    std::function<void(const QString&)> m_apply;
    QList<QMetaObject::Connection> m_windowConnections;
};

#endif
