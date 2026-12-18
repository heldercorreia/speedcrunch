// SPDX-FileCopyrightText: 2014, 2016, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_MANUALWIDGET_H
#define GUI_MANUALWIDGET_H

#include <QColor>
#include <QHash>
#include <QJsonObject>
#include <QTextCursor>
#include <QWidget>

class QEvent;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class QTextBrowser;
class QUrl;
class ManualBrowser;
class ReadingBrowser;

class ManualWidget : public QWidget {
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

    explicit ManualWidget(QWidget* parent = nullptr);

    QTextBrowser* browser() const;
    QLineEdit* searchField() const { return m_searchField; }
    void openPage(const QUrl& url);
    void searchManual(const QString& query);
    void reset();

    // The open page, the reading position and the search of this manual.
    QJsonObject state() const;
    void restoreState(const QJsonObject& state);

    void setThemeColors(const ThemeColors& colors);
    const ThemeColors& themeColors() const { return m_themeColors; }
    // Returns how many more pixels the page needs for a comfortable line length.
    int missingContentWidth() const;
    // The main window has its own actions for some of the keys used here.
    static bool reservesKey(const QKeyEvent* event);

    static QHash<QString, QString> styleVariables(const ThemeColors& colors, const QFont& font);
    static QString resolveStyleVariables(const QString& styleSheet,
                                         const QHash<QString, QString>& variables);

signals:
    void closeRequested();

protected:
    bool event(QEvent* event) override;
    void changeEvent(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void retranslateText();
    void updateSearchResults();
    void showFind();
    void hideFind();
    void findInPage(bool backward, bool restart = false);

    ManualBrowser* m_browser;
    ReadingBrowser* m_results;
    QStackedWidget* m_pages;
    QLineEdit* m_searchField;
    QString m_shownQuery;
    QWidget* m_findBar;
    QLineEdit* m_findField;
    QPushButton* m_findPrevious;
    QPushButton* m_findNext;
    QPushButton* m_findDone;
    QLabel* m_findStatus;
    QTextCursor m_findMatch;
    ThemeColors m_themeColors;
};

#endif // GUI_MANUALWIDGET_H
