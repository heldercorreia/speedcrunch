// SPDX-FileCopyrightText: 2014, 2016, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_MANUALWINDOW_H
#define GUI_MANUALWINDOW_H

#include <QColor>
#include <QHash>
#include <QTextCursor>
#include <QWidget>

class QCloseEvent;
class QEvent;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class QTextBrowser;
class QUrl;
class ManualBrowser;

class ManualWindow : public QWidget {
    Q_OBJECT

public:
    struct ThemeColors {
        QColor background;
        QColor foreground;
        QColor link;
        QColor exampleBackground;
        QColor exampleForeground;
        QHash<QString, QColor> syntax;

        bool operator==(const ThemeColors& other) const;
        bool operator!=(const ThemeColors& other) const { return !(*this == other); }
    };

    explicit ManualWindow(QWidget* parent = nullptr);

    QTextBrowser* browser() const;
    void openPage(const QUrl& url);
    void searchManual(const QString& query);

    void setThemeColors(const ThemeColors& colors);
    const ThemeColors& themeColors() const { return m_themeColors; }
    int preferredWidth() const;
    QSize defaultSize() const;
    void fitToTextColumn();

    static QHash<QString, QString> styleVariables(const ThemeColors& colors, const QFont& font);
    static QString resolveStyleVariables(const QString& styleSheet,
                                         const QHash<QString, QString>& variables);

signals:
    void windowClosed();

protected:
    bool event(QEvent* event) override;
    void changeEvent(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    void retranslateText();
    void updateTitle();
    void showDocument();
    void showFind();
    void hideFind();
    void findInPage(bool backward, bool restart = false);

    ManualBrowser* m_browser;
    QTextBrowser* m_results;
    QStackedWidget* m_pages;
    QLineEdit* m_searchField;
    QPushButton* m_searchButton;
    QPushButton* m_backButton;
    QWidget* m_findBar;
    QLineEdit* m_findField;
    QPushButton* m_findPrevious;
    QPushButton* m_findNext;
    QPushButton* m_findDone;
    QLabel* m_findStatus;
    QTextCursor m_findMatch;
    ThemeColors m_themeColors;
};

#endif // GUI_MANUALWINDOW_H
