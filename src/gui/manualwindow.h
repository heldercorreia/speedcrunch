// SPDX-FileCopyrightText: 2014, 2016, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef GUI_MANUALWINDOW_H
#define GUI_MANUALWINDOW_H

#include <QColor>
#include <QHash>
#include <QTextBrowser>

class QCloseEvent;
class QEvent;
class QFont;
class QResizeEvent;
class QUrl;
class ManualServer;

class ManualWindow : public QTextBrowser {
    Q_OBJECT

public:
    // Colors for the manual page. The manual's style sheet names them with
    // var(--name), and the window replaces each name before Qt reads it.
    struct ThemeColors {
        QColor background;
        QColor foreground;
        QColor link;
        QColor exampleBackground;
        QColor exampleForeground;
        // Syntax colors for examples, keyed by role: "number", "function",
        // "variable", "operator", "parens", "separator", "unit", "result"
        // and "comment".
        QHash<QString, QColor> syntax;

        bool operator==(const ThemeColors& other) const;
        bool operator!=(const ThemeColors& other) const { return !(*this == other); }
    };

    ManualWindow(QWidget* parent = 0);

    void setThemeColors(const ThemeColors& colors);
    const ThemeColors& themeColors() const { return m_themeColors; }

    // The window width that fits the text column without empty sides.
    int preferredWidth() const;
    QSize defaultSize() const;
    // Makes a window that is wider than the text column narrower.
    void fitToTextColumn();

    static QHash<QString, QString> styleVariables(const ThemeColors& colors, const QFont& font);
    // Replaces var(--name) with the given value, or else with the value from
    // the style sheet's :root rule, and removes that rule.
    static QString resolveStyleVariables(const QString& styleSheet,
                                         const QHash<QString, QString>& variables);

signals:
    void windowClosed();

public slots:
    void openPage(const QUrl&);
    void retranslateText();

protected:
    bool event(QEvent*) override;
    void changeEvent(QEvent*) override;
    void keyPressEvent(QKeyEvent * ev) override;
    void mouseReleaseEvent(QMouseEvent* ev) override;
    void closeEvent(QCloseEvent*) override;
    void paintEvent(QPaintEvent* e) override;
    void resizeEvent(QResizeEvent* event) override;
private slots:
    void handleAnchorClick(const QUrl&url);
    void handleSourceChanged(const QUrl& url);

private:
    Q_DISABLE_COPY(ManualWindow)

    QVariant loadResource(int type, const QUrl &name) override;
    void applyAppFont();
    void applyThemePalette();
    void updateTextColumn();
    void reloadStyle();

    ManualServer *m_server;
    bool m_scrollUpdated;
    ThemeColors m_themeColors;
    QHash<QString, QString> m_styleVariables;
};

#endif // GUI_MANUALWINDOW_H
