// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_SESSIONPANEWIDGETS_H
#define GUI_SESSIONPANEWIDGETS_H

#include <QColor>
#include <QTabBar>

#include <functional>

class MainWindow;
class QFrame;
class QLabel;
class QPainter;
class QPainterPath;
class ResultDisplay;

namespace SessionPaneWidgets {

QIcon plotIcon(const QColor& color);

class SessionTabBar : public QTabBar {
public:
    explicit SessionTabBar(QWidget* parent = nullptr);
    QString sessionKey(int index) const { return tabData(index).toString(); }

    static QColor secondarySurfaceColor(const QColor& surface);
    void applyStyle(const QColor& selectedText,
                    const QColor& selectedSurface = QColor(),
                    const QColor& hoverText = QColor(),
                    const QColor& hoverSurface = QColor(),
                    const QColor& stripSurface = QColor(),
                    const QColor& inactiveText = QColor(),
                    const QColor& closeButtonHoverText = QColor(),
                    const QColor& closeButtonHoverSurface = QColor(),
                    const QColor& toolTipBackground = QColor(),
                    const QColor& toolTipForeground = QColor(),
                    const QColor& toolTipOutline = QColor(),
                    int toolTipCornerRadius = 0);

    std::function<void(const QString&, const QPoint&)> tabContextMenuRequested;
    std::function<void(SessionTabBar*, const QString&, int)> sessionTabDropped;
    std::function<MainWindow*()> sourceMainWindow;
    std::function<void(const QString&, const QPoint&)> sessionTabDetached;
    std::function<void(const QString&)> tabCloseRequested;
    std::function<void(const QString&)> tabActivated;
    void setActivePaneSelectedTabIndicatorColor(const QColor& color);
    void refreshCloseButtons();

protected:
    void contextMenuEvent(QContextMenuEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void leaveEvent(QEvent* event) override;
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    QSize tabSizeHint(int index) const override;

private:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void applyToolTipTheme();
    void ensureToolTipPopup();
    void hideTabToolTip();
    void showTabToolTip(const QPoint& pos, const QPoint& globalPos);
    void showCloseButtonToolTip(const QPoint& globalPos);
    QRect tabTextRect(int index, const QRect& rect) const;
    void updateHoveredTab(const QPoint& pos);
    QRect pillRect(const QRect& tabRect) const;
    QPainterPath topRoundedTabPath(const QRect& rect) const;
    void paintTab(QPainter* painter, int index, const QRect& rect, bool dragged) const;
    void updateDropIndicator(const QPoint& pos);
    bool shouldStartCrossBarDrag(const QPoint& pos, const QPoint& globalPos) const;
    QPoint clampTabDragPos(const QPoint& pos) const;
    QPoint clampDropPos(const QPoint& pos) const;
    int visualTargetIndexForDrag(qreal visualLeft, int draggedWidth) const;
    void updateDraggedTabVisual(const QPoint& pos);
    void commitVisualTabDrag();

    int m_dragTabPressOffsetX = 0;
    int m_dragTabIndex = -1;
    int m_hoveredTabIndex = -1;
    int m_dropIndicatorIndex = -1;
    bool m_visualDragActive = false;
    qreal m_visualDragLeft = 0.0;
    int m_visualTargetIndex = -1;
    QColor m_tabStripColor;
    QColor m_inactiveTabColor;
    QColor m_hoveredTabColor;
    QColor m_selectedTabColor;
    QColor m_activePaneSelectedTabIndicatorColor;
    QColor m_tabTextColor;
    QColor m_hoveredTextColor;
    QColor m_selectedTextColor;
    QColor m_closeButtonHoverColor;
    QColor m_closeButtonHoverTextColor;
    QColor m_toolTipBackgroundColor;
    QColor m_toolTipForegroundColor;
    QColor m_toolTipOutlineColor;
    int m_toolTipCornerRadius = 0;
    QFrame* m_toolTipPopup = nullptr;
    QLabel* m_toolTipPopupLabel = nullptr;
    QString m_dragSessionName;
    int indexOfDragSession() const;
};

enum class PaneDropZone {
    Center,
    Top,
    Bottom,
    Left,
    Right
};

class SessionPane : public QWidget {
public:
    explicit SessionPane(QWidget* parent = nullptr);

    std::function<void(SessionTabBar*, const QString&, const QPoint&)> sessionTabDroppedOnPane;
    std::function<bool(SessionTabBar*)> shouldShowOverlayForDrag;
    std::function<void()> paneActivated;
    void setOverlayAreaWidget(QWidget* widget);
    PaneDropZone dropZoneForPanePosition(const QPoint& panePos) const;
    void watchDropTarget(QWidget* widget);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    bool acceptSessionTabDrag(QDragMoveEvent* event, const QPoint& panePos = QPoint());
    bool handleSessionTabDrop(QDropEvent* event, const QPoint& panePos);
    void updateOverlay(const QPoint& panePos);
    void hideOverlay();
    PaneDropZone dropZoneForPosition(const QPoint& panePos) const;
    QRect overlayRect(PaneDropZone zone) const;
    QRect overlayBounds() const;

    QWidget* m_overlay = nullptr;
    QWidget* m_overlayAreaWidget = nullptr;
};

QWidget* paneWidgetForDisplay(ResultDisplay* display);
void deletePaneAfterSessionTabDrag(QWidget* pane);

} // namespace SessionPaneWidgets

#endif
