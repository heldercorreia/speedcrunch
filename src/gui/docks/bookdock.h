// SPDX-FileCopyrightText: 2008-2010, 2013-2014, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef GUI_BOOKDOCK_H
#define GUI_BOOKDOCK_H

#include "core/help/book.h"
#include "gui/docks/dockwidget.h"
#include "gui/theme/tooltipstyleutils.h"

#include <QColor>
#include <QTextBrowser>

class QFrame;
class QLabel;
class QLineEdit;
class QUrl;

class TextBrowser : public QTextBrowser {
    Q_OBJECT
public:
    TextBrowser(QWidget* parent) : QTextBrowser(parent) { }
signals:
    void paletteStyleChanged();
public slots:
    void setSource(const QUrl&) { }
protected:
    void changeEvent(QEvent*) override;
};

class BookDock : public DockWidget {
    Q_OBJECT

public:
    BookDock(QWidget* parent = 0);
    void setContentSurfaceColors(const QColor& background, const QColor& foreground);
    void setToolTipTheme(const ToolTipStyleUtils::PopupTheme& theme);
    int missingContentWidth() const;

    QTextBrowser* browser() const { return m_browser; }
    QLineEdit* searchField() const { return m_search; }

signals:
    void expressionSelected(const QString&);
    void functionSelected(const QString&);

public slots:
    void openPage(const QUrl&);
    void retranslateText();
    QString currentPage() const;

protected:
    void changeEvent(QEvent*) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void handleAnchorClick(const QUrl&);
    void updateSearchResults();
    void schedulePaletteStyleRefresh();
    void refreshCurrentPage();

private:
    QString applyPaletteStyle(const QString& content) const;
    void updatePaletteStyle();
    void updateToolTip(const QPoint& viewportPos, const QPoint& globalPos);
    void hideToolTip();

    Q_DISABLE_COPY(BookDock)
    Book* m_book;
    QLineEdit* m_search;
    TextBrowser* m_browser;
    QString m_currentPage;
    QString m_pageContent;
    QString m_styledContent;
    QColor m_contentBackground;
    QColor m_contentForeground;
    ToolTipStyleUtils::PopupTheme m_toolTipTheme;
    QFrame* m_toolTip = nullptr;
    QLabel* m_toolTipLabel = nullptr;
    bool m_refreshingPaletteStyle = false;
    bool m_clearingSearch = false;
    bool m_paletteStyleRefreshPending = false;
};

#endif // GUI_BOOKDOCK_H
