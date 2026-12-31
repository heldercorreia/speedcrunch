// SPDX-FileCopyrightText: 2007-2011, 2013-2016, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef GUI_RESULTDISPLAY_H
#define GUI_RESULTDISPLAY_H

#include "gui/theme/uiconfig.h"

#include <QBasicTimer>
#include <QColor>
#include <QPageLayout>
#include <QPlainTextEdit>
#include <QPair>
#include <QVector>

class Quantity;
class SyntaxHighlighter;
class HistoryEntry;
class Session;
class QContextMenuEvent;
class QMenu;
class QPainter;
class QPoint;
class QMouseEvent;
class QEvent;
class QFrame;
class QIODevice;
class QLabel;
class QPaintEvent;
class QRect;
class QResizeEvent;
class QToolButton;

class ResultDisplay : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit ResultDisplay(QWidget* parent = 0);

    void append(const QString& expr, Quantity& value,
                const QString& interpretedExpression = QString());
    void appendHistory(const QStringList& expressions, const QStringList& results);
    int count() const;
    bool isEmpty() const { return m_count==0; }
    QString exportHtml() const;
    QString exportMathMl(bool useCurrentTheme) const;
    QString exportLatex() const;
    // Writes the session as a PDF document with typeset math to an open
    // device. Returns false when the document cannot be written.
    bool exportPdf(QIODevice* device, const QPageSize& pageSize, QPageLayout::Orientation orientation,
                   int resolution) const;
    void setHoverHighlightEnabled(bool enabled);
    // Show short history just above the editor instead of at the top.
    void setBottomAligned(bool enabled);
    bool isBottomAligned() const { return m_bottomAligned; }
    // Show each calculation on one row: the expression, its results, then
    // the expression's comment. Rows keep a blank line between them.
    void setInlineResults(bool enabled);
    bool hasInlineResults() const { return m_inlineResults; }
    // Show the comment of an expression on its own line above the
    // calculation, instead of after the expression.
    void setCommentsAbove(bool enabled);
    bool hasCommentsAbove() const { return m_commentsAbove; }
    // The selected text, with a line break between the parts of an inline
    // calculation, as if each part had its own line.
    QString selectedTextByLine() const;
    void setEditingHistoryIndex(int index);
    void focusHistoryEntry(int index);
    void invalidateHistoryAppend();
    void setLoadedSessionCount(int count);
    void setCloseSessionEnabled(bool enabled);
    // With deferred rendering, call refresh() before restoring the viewport.
    void setSession(const Session* session, bool renderHistory = true);
    void setThemeSurfaceColor(const QColor& color);
    void applyEditorDisplayStyle();
    void setThemeToolTipColors(const QColor& background,
                               const QColor& foreground,
                               const QColor& outline,
                               int cornerRadius = UiConfig::ResultTooltipCornerRadius);
    void setThemeInteractionColors(const QColor& hoverBackground,
                                   const QColor& primaryColor,
                                   const QColor& menuBackground,
                                   const QColor& menuForeground,
                                   const QColor& menuHoverBackground,
                                   const QColor& menuHoverForeground);
    const Session* session() const { return m_session; }
    bool closeSessionEnabled() const { return m_closeSessionEnabled; }
    int loadedSessionCount() const { return m_loadedSessionCount; }
    QPair<int, int> viewportTopAnchor() const;
    void restoreViewportTopAnchor(const QPair<int, int>& anchor);
    void restoreScrollValue(int value);

signals:
    void clicked();
    void shiftWheelDown();
    void shiftWheelUp();
    void shiftControlWheelDown();
    void shiftControlWheelUp();
    void controlWheelDown();
    void controlWheelUp();
    void expressionSelected(const QString&);
    void editHistoryEntryRequested(int index);
    void editHistoryEntryContextRequested(int index);
    void insertHistoryExpressionRequested(int index);
    void moveHistoryEntryRequested(int index, int direction);
    void editorFocusRequested();
    void cancelHistoryEditRequested();
    void removeHistoryEntryRequested(int index);
    void removeHistoryEntriesAboveRequested(int index);
    void removeHistoryEntriesBelowRequested(int index);
    void newSessionRequested();
    void newPlotRequested();
    void newPrivateSessionRequested();
    void convertSessionPrivacyRequested();
    void openSessionRequested();
    void importSessionRequested();
    void exportSessionJsonRequested();
    void exportSessionPlainTextRequested();
    void exportSessionHtmlRequested();
    void exportSessionMathMlRequested(bool useCurrentTheme);
    void exportSessionLatexRequested();
    void exportSessionPdfRequested();
    void duplicateSessionRequested();
    void splitLeftRequested();
    void splitRightRequested();
    void splitUpRequested();
    void splitDownRequested();
    void renameSessionRequested();
    void clearSessionRequested();
    void closeSessionRequested();
    void closePaneRequested();
    void deleteSessionRequested();
    void loadedSessionsMenuRequested(const QPoint& globalPos);

public slots:
    void clear();
    void clearHoverFeedback();
    void decreaseFontPointSize();
    void increaseFontPointSize();
    void rehighlight();
    void refresh();
    void refreshLastHistoryEntry();
    // Shows the stored results again with the current display settings,
    // keeping the view. It never evaluates or changes them.
    void rerenderHistory();
    void scrollLines(int);
    void scrollLineUp();
    void scrollLineDown();
    void scrollPageUp();
    void scrollPageDown();
    void scrollToBottom();
    void scrollToTop();

protected:
    virtual void contextMenuEvent(QContextMenuEvent*);
    virtual bool event(QEvent* event);
    virtual bool eventFilter(QObject* watched, QEvent* event);
    virtual void leaveEvent(QEvent*);
    virtual void keyPressEvent(QKeyEvent* event);
    virtual void mouseDoubleClickEvent(QMouseEvent*);
    virtual void mousePressEvent(QMouseEvent*);
    virtual void mouseMoveEvent(QMouseEvent*);
    virtual void paintEvent(QPaintEvent*);
    virtual void resizeEvent(QResizeEvent*);
    virtual void scrollContentsBy(int dx, int dy);
    virtual void wheelEvent(QWheelEvent*);
    virtual void timerEvent(QTimerEvent*);
    void fullContentScrollEvent();
    float linesPerPage() const { return static_cast<float>(viewport()->height()) / fontMetrics().height(); }
    void pageScrollEvent();
    void scrollToDirection(int);
    void stopActiveScrollingAnimation();
    int scrollEdgeFadeHeightForCurrentFont() const;
    QMenu* createContextMenu(const QPoint& pos);
    void drawScrollEdgeGradients(QPainter* painter);
    void repositionScrollToBottomButton();
    void updateScrollToBottomButtonVisibility();
    void updateSurfaceStyleSheet();
    void updateScrollToBottomButtonStyle();
    void updateScrollBarStyleSheet();
    void updateViewportMargins();
    void updateBottomAlignment();
    int bottomAlignmentOffset() const;
    bool isInBottomAlignmentOffset(const QPoint& pos) const;
    int historyIndexAtPosition(const QPoint& pos) const;
    int focusedHistoryIndex() const;
    bool blockRangeForHistoryIndex(int historyIndex, int& startBlock, int& endBlock) const;
    QRect removeGlyphRectForHistoryIndex(int historyIndex) const;
    QRect removeGlyphBadgeRectForHistoryIndex(int historyIndex) const;
    QRect editGlyphRectForHistoryIndex(int historyIndex) const;
    QRect editGlyphBadgeRectForHistoryIndex(int historyIndex) const;
    QRect settingsGlyphRectForHistoryIndex(int historyIndex) const;
    QRect settingsGlyphBadgeRectForHistoryIndex(int historyIndex) const;
    QRect copyGlyphRectForHistoryIndex(int historyIndex) const;
    QRect copyGlyphBadgeRectForHistoryIndex(int historyIndex) const;
    QRect moveGlyphBadgeRectForHistoryIndex(int historyIndex, int direction) const;
    bool canMoveHistoryEntry(int historyIndex, int direction) const;
    QRect hoverActionRectForHistoryIndex(int historyIndex) const;
    QRect cancelGlyphBadgeRectForEditingIndex() const;
    bool historyBlockOverlapsSessionBadge(int historyIndex) const;
    bool historyBlockOverlapsScrollToBottomButton(int historyIndex) const;
    void updateHoverHighlightSelection();
    QColor themeSurfaceBackground() const;
    void markHistoryBlockIndexCacheDirty();
    // Store how each displayed history line is highlighted: its parts.
    void markHistoryLineBlocks();
    void markHistoryLineBlocks(const QVector<QStringList>& renderedEntries, bool highlight);
    void rebuildHistoryKeepingView();
    void appendHistoryLines(const QStringList& lines);
    void ensureHistoryBlockIndexCache() const;

private:
    struct SessionExportEntry {
        QStringList lines;
        QStringList comments;
    };
    QStringList historyLinesForExport(const HistoryEntry&) const;
    SessionExportEntry sessionExportEntry(const HistoryEntry&, bool includeComments) const;
    Q_DISABLE_COPY(ResultDisplay)

    enum HoveredActionBadge {
        NoActionBadge,
        CopyActionBadge,
        EditActionBadge,
        SettingsActionBadge,
        MoveUpActionBadge,
        MoveDownActionBadge,
        RemoveActionBadge,
        CancelActionBadge
    };

    QRect actionBadgeRect(HoveredActionBadge badge) const;
    HoveredActionBadge actionBadgeAtPosition(int historyIndex, const QPoint& pos) const;
    int historyIndexForActionBadgeAtPosition(const QPoint& pos) const;
    void setHoveredActionBadge(HoveredActionBadge badge);
    void setHoverActionToolTip(const QString& text);
    void applyHoverActionPopupTheme();
    void ensureHoverActionPopup();
    void hideHoverActionPopup();
    void showHoverActionPopup(const QString& text);
    void showHoverActionPopup(const QString& text, QWidget* anchor, const QPoint& globalPos);
    void updateHoverActionPopupMask();
    QColor hoverActionBadgeFillColor() const;
    QColor hoverActionIconColor(HoveredActionBadge badge) const;

    SyntaxHighlighter* m_highlighter;
    QBasicTimer m_scrollTimer;
    int m_scrolledLines;
    int m_scrollDirection;
    bool m_isScrollingPageOnly;
    bool m_hoverHighlightEnabled;
    bool m_scrollBarHovered;
    mutable bool m_historyBlockIndexCacheDirty;
    mutable QVector<int> m_blockToHistoryIndex;
    mutable QVector<QPair<int, int>> m_historyBlockRanges;
    int m_hoveredHistoryIndex;
    int m_editingHistoryIndex;
    int m_count;
    int m_firstDisplayedHistoryIndex;
    int m_loadedSessionCount;
    bool m_closeSessionEnabled;
    bool m_bottomAligned;
    bool m_inlineResults;
    bool m_commentsAbove;
    const Session* m_session;
    QColor m_themeSurfaceColor;
    QColor m_toolTipBackgroundColor;
    QColor m_toolTipForegroundColor;
    QColor m_toolTipOutlineColor;
    int m_toolTipCornerRadius = UiConfig::ResultTooltipCornerRadius;
    QFrame* m_hoverActionPopup;
    QLabel* m_hoverActionPopupLabel;
    QColor m_hoverHighlightColor;
    QColor m_primaryColor;
    QColor m_contextMenuBackgroundColor;
    QColor m_contextMenuForegroundColor;
    QColor m_contextMenuHoverBackgroundColor;
    QColor m_contextMenuHoverForegroundColor;
    HoveredActionBadge m_hoveredActionBadge;
    bool m_scrollToBottomButtonHovered;
    QToolButton* m_scrollToBottomButton;
};

#endif
