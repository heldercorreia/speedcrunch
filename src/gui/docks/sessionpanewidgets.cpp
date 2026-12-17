// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/docks/sessionpanewidgets.h"

#include "core/session/session.h"
#include "gui/editor/editor.h"
#include "gui/mainwindow/mainwindow.h"
#include "gui/mainwindow/mainwindowworkspace.h"
#include "gui/display/resultdisplay.h"
#include "gui/theme/startupappearance.h"
#include "gui/theme/themeappearance.h"
#include "gui/theme/tooltipstyleutils.h"
#include "gui/theme/uiconfig.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QCursor>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QFrame>
#include <QHelpEvent>
#include <QJsonDocument>
#include <QLabel>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPixmap>
#include <QSplitter>
#include <QStyle>
#include <QTimer>
#include <QToolButton>

namespace SessionPaneWidgets {

using ThemeAppearance::setStyleSheetIfChanged;

namespace {

int& activeSessionTabDragCount()
{
    static int count = 0;
    return count;
}

QList<QPointer<QWidget>>& panesPendingSessionTabDragDeletion()
{
    static QList<QPointer<QWidget>> panes;
    return panes;
}

void flushPanesPendingSessionTabDragDeletion()
{
    if (activeSessionTabDragCount() > 0)
        return;

    QList<QPointer<QWidget>> panes = panesPendingSessionTabDragDeletion();
    panesPendingSessionTabDragDeletion().clear();
    for (const QPointer<QWidget>& pane : panes) {
        if (pane != nullptr)
            pane->deleteLater();
    }
}

class SessionTabDragGuard {
public:
    SessionTabDragGuard()
    {
        ++activeSessionTabDragCount();
    }

    ~SessionTabDragGuard()
    {
        --activeSessionTabDragCount();
        flushPanesPendingSessionTabDragDeletion();
    }
};

} // namespace

void deletePaneAfterSessionTabDrag(QWidget* pane)
{
    if (pane == nullptr)
        return;

    pane->hide();
    pane->setParent(nullptr);
    if (activeSessionTabDragCount() > 0) {
        panesPendingSessionTabDragDeletion().append(QPointer<QWidget>(pane));
        return;
    }

    pane->deleteLater();
}

QIcon plotIcon(const QColor& color)
{
    QPixmap pixmap(32, 32);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(color, 2.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPolyline(QPolygonF({{4, 4}, {4, 27}, {29, 27}}));
    QPainterPath curve(QPointF(5, 9));
    curve.cubicTo(12, 27, 21, 27, 28, 4);
    painter.drawPath(curve);
    return QIcon(pixmap);
}

SessionTabBar::SessionTabBar(QWidget* parent)
    : QTabBar(parent)
{
    setAcceptDrops(true);
    setDrawBase(false);
    setElideMode(Qt::ElideRight);
    setExpanding(true);
    setMouseTracking(true);
    setMovable(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setUsesScrollButtons(false);
    setContextMenuPolicy(Qt::DefaultContextMenu);
    applyStyle(QColor());
}

QColor SessionTabBar::secondarySurfaceColor(const QColor& surface)
{
    return surface.lightnessF() < 0.5 ? surface.lighter(118) : surface.darker(108);
}

void SessionTabBar::applyStyle(const QColor& selectedText,
                               const QColor& selectedSurface,
                               const QColor& hoverText,
                               const QColor& hoverSurface,
                               const QColor& stripSurface,
                               const QColor& inactiveText,
                               const QColor& closeButtonHoverText,
                               const QColor& closeButtonHoverSurface,
                               const QColor& toolTipBackground,
                               const QColor& toolTipForeground,
                               const QColor& toolTipOutline,
                               int toolTipCornerRadius)
{
    StartupDiagnostics::AppearanceScope timing("Style session tab bar", this);
    const QColor fg = selectedText.isValid()
        ? selectedText
        : palette().color(QPalette::WindowText);
    const QPalette pal = palette();
    const QColor selected = selectedSurface.isValid() ? selectedSurface : pal.color(QPalette::Window);
    const QColor hovered = hoverSurface.isValid()
        ? hoverSurface
        : secondarySurfaceColor(selected);
    const QColor strip = stripSurface.isValid() ? stripSurface : selected;
    const QColor text = inactiveText.isValid()
        ? inactiveText
        : pal.color(QPalette::WindowText);
    const QColor hoveredText = hoverText.isValid()
        ? hoverText
        : text;
    const QColor closeButtonHovered = closeButtonHoverSurface.isValid()
        ? closeButtonHoverSurface
        : hovered;
    const QColor closeButtonHoveredText = closeButtonHoverText.isValid()
        ? closeButtonHoverText
        : hoveredText;
    m_tabStripColor = strip;
    m_inactiveTabColor = strip;
    m_hoveredTabColor = hovered;
    m_selectedTabColor = selected;
    m_tabTextColor = text;
    m_hoveredTextColor = hoveredText;
    m_selectedTextColor = fg;
    m_closeButtonHoverColor = closeButtonHovered;
    m_closeButtonHoverTextColor = closeButtonHoveredText;
    m_toolTipBackgroundColor = toolTipBackground;
    m_toolTipForegroundColor = toolTipForeground;
    m_toolTipOutlineColor = toolTipOutline;
    m_toolTipCornerRadius = qMax(0, toolTipCornerRadius);
    applyToolTipTheme();

    setStyleSheetIfChanged(this, QStringLiteral(R"(
                QToolButton {
                    background: transparent;
                    border: none;
                    padding: 0px;
                    margin: 0px;
                }

                QToolButton:hover,
                QToolButton:pressed {
                    background: transparent;
                    border: none;
                }
            )"));
    if (QWidget* row = parentWidget()) {
        QPalette rowPalette = row->palette();
        for (const QPalette::ColorGroup group : {QPalette::Active,
                                                 QPalette::Inactive,
                                                 QPalette::Disabled}) {
            rowPalette.setColor(group, QPalette::Window, m_tabStripColor);
            rowPalette.setColor(group, QPalette::Base, m_tabStripColor);
        }
        StartupDiagnostics::setAppearancePalette(row, rowPalette);
        row->setAutoFillBackground(true);
        row->setAttribute(Qt::WA_StyledBackground, true);
        // Scope the rule to the row. An unscoped rule also reaches the tooltip
        // popup, a child of this tab bar, and covers its system style.
        setStyleSheetIfChanged(row, QStringLiteral("QWidget#SessionTabBarRow { background-color: %1; }")
                                        .arg(m_tabStripColor.name()));
    }
    QPalette tabPalette = palette();
    for (const QPalette::ColorGroup group : {QPalette::Active,
                                             QPalette::Inactive,
                                             QPalette::Disabled}) {
        tabPalette.setColor(group, QPalette::Window, m_tabStripColor);
        tabPalette.setColor(group, QPalette::Base, m_tabStripColor);
    }
    StartupDiagnostics::setAppearancePalette(this, tabPalette);
    setAutoFillBackground(true);
    updateGeometry();
    update();
}

void SessionTabBar::setActivePaneSelectedTabIndicatorColor(const QColor& color)
{
    const QColor activeColor = color.isValid() ? color : QColor();
    if (m_activePaneSelectedTabIndicatorColor == activeColor)
        return;
    m_activePaneSelectedTabIndicatorColor = activeColor;
    refreshCloseButtons();
    update();
}

void SessionTabBar::refreshCloseButtons()
{
    bool visibilityChanged = false;
    for (int i = 0; i < count(); ++i) {
        const bool showButton = !m_visualDragActive
            && (i == currentIndex() || i == m_hoveredTabIndex);
        QWidget* existingButton = tabButton(i, QTabBar::RightSide);
        QToolButton* closeButton = qobject_cast<QToolButton*>(existingButton);
        if (closeButton == nullptr) {
            closeButton = new QToolButton(this);
            closeButton->setAutoRaise(false);
            closeButton->setCursor(Qt::PointingHandCursor);
            closeButton->setFocusPolicy(Qt::NoFocus);
            closeButton->setObjectName(QStringLiteral("SessionTabCloseButton"));
            closeButton->setMouseTracking(true);
            closeButton->setAttribute(Qt::WA_Hover, true);
            closeButton->setText(QStringLiteral("×"));
            closeButton->setStyleSheet(QStringLiteral(R"(
                    QToolButton {
                        background: transparent;
                        border: none;
                        margin: 3px 3px 3px 0px;
                        padding: 0px;
                        min-width: 18px;
                        max-width: 18px;
                        min-height: 18px;
                        max-height: 18px;
                        border-radius: 9px;
                        font-weight: 400;
                        text-align: center;
                    }

                    QToolButton:hover {
                        background: rgba(127, 127, 127, 80);
                    }

                    QToolButton:pressed {
                        background: rgba(127, 127, 127, 192);
                    }
                )"));
            closeButton->setToolTip(QString());
            closeButton->installEventFilter(this);
            QFont closeFont = closeButton->font();
            closeFont.setBold(false);
            closeFont.setPixelSize(qMax(11, fontMetrics().height() - 5));
            closeButton->setFont(closeFont);
            const int buttonExtent = qMax(16, fontMetrics().height() + 1);
            closeButton->setFixedSize(buttonExtent, buttonExtent);
            setTabButton(i, QTabBar::RightSide, closeButton);
            connect(closeButton, &QToolButton::clicked, this, [this, closeButton]() {
                int tabIndex = -1;
                for (int i = 0; i < count(); ++i) {
                    if (tabButton(i, QTabBar::RightSide) == closeButton) {
                        tabIndex = i;
                        break;
                    }
                }
                if (tabIndex >= 0 && tabCloseRequested)
                    tabCloseRequested(sessionKey(tabIndex));
            });
        }
        const bool selected = i == currentIndex();
        const bool hovered = i == m_hoveredTabIndex;
        const QColor normalText = selected ? m_selectedTextColor : (hovered ? m_hoveredTextColor : m_tabTextColor);
        const QColor hoveredText = m_closeButtonHoverTextColor.isValid()
            ? m_closeButtonHoverTextColor
            : normalText;
        closeButton->setStyleSheet(QStringLiteral(R"(
                    QToolButton {
                        background: transparent;
                        color: %1;
                        border: none;
                        margin: 3px 3px 3px 0px;
                        padding: 0px;
                        min-width: 18px;
                        max-width: 18px;
                        min-height: 18px;
                        max-height: 18px;
                        border-radius: 9px;
                        font-weight: 400;
                        text-align: center;
                    }

                    QToolButton:hover {
                        background: %2;
                        color: %3;
                    }

                    QToolButton:pressed {
                        background: %2;
                        color: %3;
                    }
                )")
                                       .arg(normalText.name(),
                                            m_closeButtonHoverColor.name(),
                                            hoveredText.name()));
        visibilityChanged = visibilityChanged || closeButton->isVisible() != showButton;
        closeButton->setVisible(showButton);
    }
    if (visibilityChanged)
        update();
}

void SessionTabBar::contextMenuEvent(QContextMenuEvent* event)
{
    const int index = tabAt(event->pos());
    if (index >= 0) {
        setCurrentIndex(index);
        if (tabContextMenuRequested)
            tabContextMenuRequested(sessionKey(index), event->globalPos());
        event->accept();
        return;
    }

    QTabBar::contextMenuEvent(event);
}

void SessionTabBar::mousePressEvent(QMouseEvent* event)
{
    hideTabToolTip();
    if (event->button() == Qt::LeftButton) {
        m_dragTabIndex = tabAt(event->pos());
        m_dragSessionName = m_dragTabIndex >= 0 ? sessionKey(m_dragTabIndex) : QString();
        m_dragTabPressOffsetX = m_dragTabIndex >= 0
            ? event->pos().x() - tabRect(m_dragTabIndex).left()
            : 0;
    }
    const QString pressedSession = m_dragSessionName;

    if (event->button() == Qt::LeftButton && !pressedSession.isEmpty()) {
        if (currentIndex() != m_dragTabIndex)
            setCurrentIndex(m_dragTabIndex);
        else if (tabActivated)
            tabActivated(pressedSession);
        refreshCloseButtons();
        event->accept();
        return;
    }
    QTabBar::mousePressEvent(event);
    refreshCloseButtons();
}

void SessionTabBar::mouseMoveEvent(QMouseEvent* event)
{
    updateHoveredTab(event->pos());
    showTabToolTip(event->pos(), event->globalPosition().toPoint());

    const bool hasPressedTab = (event->buttons() & Qt::LeftButton)
        && m_dragTabIndex >= 0;
    if (!hasPressedTab) {
        QTabBar::mouseMoveEvent(event);
        refreshCloseButtons();
        return;
    }

    if (!shouldStartCrossBarDrag(event->pos(), event->globalPosition().toPoint())) {
        updateDraggedTabVisual(event->pos());
        event->accept();
        refreshCloseButtons();
        return;
    }

    m_visualDragActive = false;
    m_visualTargetIndex = -1;
    refreshCloseButtons();
    repaint();

    QMimeData* mime = new QMimeData();
    QJsonObject payload;
    payload.insert(QStringLiteral("session"), m_dragSessionName);
    if (sourceMainWindow) {
        if (MainWindow* window = sourceMainWindow())
            payload.insert(QStringLiteral("windowId"), window->objectName());
    }
    mime->setData(QStringLiteral("application/x-speedcrunch-session-tab"),
                  QJsonDocument(payload).toJson(QJsonDocument::Compact));

    QDrag* drag = new QDrag(this);
    drag->setMimeData(mime);
    const int currentDragIndex = qMax(0, indexOfDragSession());
    drag->setPixmap(grab(tabRect(currentDragIndex)));
    const QPoint clampedPos = clampTabDragPos(event->pos());
    drag->setHotSpot(clampedPos - tabRect(currentDragIndex).topLeft());
    QPointer<SessionTabBar> self(this);
    SessionTabDragGuard dragGuard;
    const Qt::DropAction dropAction = drag->exec(Qt::MoveAction);
    if (self == nullptr)
        return;
    if (dropAction != Qt::MoveAction && sessionTabDetached && !m_dragSessionName.isEmpty())
        sessionTabDetached(m_dragSessionName, QCursor::pos());
    m_dragTabIndex = -1;
    m_dragSessionName.clear();
    m_dropIndicatorIndex = -1;
    update();
}

void SessionTabBar::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && m_visualDragActive) {
        commitVisualTabDrag();
        m_dragTabIndex = -1;
        m_dragSessionName.clear();
        m_visualDragActive = false;
        m_visualTargetIndex = -1;
        refreshCloseButtons();
        update();
        event->accept();
        return;
    }

    QTabBar::mouseReleaseEvent(event);
    if (event->button() == Qt::LeftButton) {
        m_dragTabIndex = -1;
        m_dragSessionName.clear();
        m_visualDragActive = false;
        m_visualTargetIndex = -1;
        refreshCloseButtons();
        update();
    }
}

void SessionTabBar::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasFormat(QStringLiteral("application/x-speedcrunch-session-tab"))) {
        updateDropIndicator(event->position().toPoint());
        event->acceptProposedAction();
    }
}

void SessionTabBar::dragMoveEvent(QDragMoveEvent* event)
{
    if (event->mimeData()->hasFormat(QStringLiteral("application/x-speedcrunch-session-tab"))) {
        updateDropIndicator(event->position().toPoint());
        event->acceptProposedAction();
    }
}

void SessionTabBar::dragLeaveEvent(QDragLeaveEvent* event)
{
    m_dropIndicatorIndex = -1;
    update();
    QTabBar::dragLeaveEvent(event);
}

void SessionTabBar::dropEvent(QDropEvent* event)
{
    const QMimeData* mime = event->mimeData();
    if (!mime->hasFormat(QStringLiteral("application/x-speedcrunch-session-tab")))
        return;

    QString sessionName;
    const QByteArray payload = mime->data(QStringLiteral("application/x-speedcrunch-session-tab"));
    const QJsonDocument payloadDoc = QJsonDocument::fromJson(payload);
    if (payloadDoc.isObject())
        sessionName = payloadDoc.object().value(QStringLiteral("session")).toString();
    if (sessionName.isEmpty())
        sessionName = QString::fromUtf8(payload);
    SessionTabBar* sourceTabBar = dynamic_cast<SessionTabBar*>(event->source());
    int targetIndex = tabAt(event->position().toPoint());
    if (targetIndex < 0)
        targetIndex = count();

    if (sessionTabDropped)
        sessionTabDropped(sourceTabBar, sessionName, targetIndex);
    m_dropIndicatorIndex = -1;
    update();
    event->acceptProposedAction();
}

void SessionTabBar::leaveEvent(QEvent* event)
{
    m_hoveredTabIndex = -1;
    hideTabToolTip();
    setCursor(Qt::ArrowCursor);
    refreshCloseButtons();
    update();
    QTabBar::leaveEvent(event);
}

bool SessionTabBar::event(QEvent* event)
{
    if (event->type() == QEvent::HoverMove) {
        QHoverEvent* hoverEvent = static_cast<QHoverEvent*>(event);
        const QPoint pos = hoverEvent->position().toPoint();
        updateHoveredTab(pos);
        showTabToolTip(pos, mapToGlobal(pos));
    } else if (event->type() == QEvent::ToolTip) {
        QHelpEvent* helpEvent = static_cast<QHelpEvent*>(event);
        showTabToolTip(helpEvent->pos(), helpEvent->globalPos());
        return true;
    }
    return QTabBar::event(event);
}

void SessionTabBar::paintEvent(QPaintEvent* event)
{
    QPainter tabPainter(this);
    tabPainter.setRenderHint(QPainter::Antialiasing, true);
    tabPainter.fillRect(event->rect(), m_tabStripColor);

    const int visualDragIndex = m_visualDragActive ? indexOfDragSession() : -1;
    const int draggedWidth = visualDragIndex >= 0 ? tabRect(visualDragIndex).width() : 0;
    QVector<QRect> paintedRects(count());
    for (int i = 0; i < count(); ++i) {
        if (i == visualDragIndex)
            continue;

        QRect rect = tabRect(i);
        if (m_visualDragActive && m_visualTargetIndex >= 0) {
            if (m_visualTargetIndex > visualDragIndex && i > visualDragIndex && i <= m_visualTargetIndex)
                rect.translate(-draggedWidth, 0);
            else if (m_visualTargetIndex < visualDragIndex && i >= m_visualTargetIndex && i < visualDragIndex)
                rect.translate(draggedWidth, 0);
        }
        paintedRects[i] = rect;
        paintTab(&tabPainter, i, rect, false);
    }

    for (int i = 0; i + 1 < count(); ++i) {
        if (i == visualDragIndex || i + 1 == visualDragIndex)
            continue;
        if (i == currentIndex() || i + 1 == currentIndex())
            continue;
        if (i == m_hoveredTabIndex || i + 1 == m_hoveredTabIndex)
            continue;
        if (paintedRects[i].isEmpty() || paintedRects[i + 1].isEmpty())
            continue;

        const int x = (paintedRects[i].right() + paintedRects[i + 1].left()) / 2;
        const int top = pillRect(paintedRects[i]).top() + 5;
        const int bottom = pillRect(paintedRects[i]).bottom() - 5;
        tabPainter.setPen(QPen(m_hoveredTabColor, 1));
        tabPainter.drawLine(QPoint(x, top), QPoint(x, bottom));
    }

    if (visualDragIndex >= 0) {
        QRect draggedRect = tabRect(visualDragIndex);
        draggedRect.moveLeft(qRound(m_visualDragLeft));
        paintTab(&tabPainter, visualDragIndex, draggedRect, true);
    }

    if (m_dropIndicatorIndex < 0)
        return;

    int x = width() - 1;
    if (m_dropIndicatorIndex < count())
        x = tabRect(m_dropIndicatorIndex).left();
    else if (count() > 0)
        x = tabRect(count() - 1).right() + 1;

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(palette().highlight().color(), 2));
    painter.drawLine(QPoint(x, 4), QPoint(x, height() - 4));
}

QSize SessionTabBar::tabSizeHint(int index) const
{
    const int closeExtent = qMax(16, fontMetrics().height() + 1);
    const int closeWidth = closeExtent + 8;
    const int width = fontMetrics().horizontalAdvance(tabText(index))
        + UiConfig::SessionTabHorizontalPadding + closeWidth + (tabIcon(index).isNull() ? 0 : 22);
    const int height = qMax(30, fontMetrics().height() + 12);
    return QSize(width, height);
}

bool SessionTabBar::eventFilter(QObject* watched, QEvent* event)
{
    QWidget* watchedWidget = qobject_cast<QWidget*>(watched);
    if (watchedWidget != nullptr
        && watchedWidget->objectName() == QLatin1String("SessionTabCloseButton")) {
        switch (event->type()) {
        case QEvent::Enter:
        case QEvent::HoverEnter:
        case QEvent::MouseMove:
        case QEvent::HoverMove:
            showCloseButtonToolTip(QCursor::pos());
            break;
        case QEvent::Leave:
        case QEvent::HoverLeave:
            hideTabToolTip();
            break;
        case QEvent::ToolTip: {
            const QHelpEvent* helpEvent = static_cast<QHelpEvent*>(event);
            showCloseButtonToolTip(helpEvent->globalPos());
            return true;
        }
        default:
            break;
        }
    }
    return QTabBar::eventFilter(watched, event);
}

void SessionTabBar::applyToolTipTheme()
{
    ToolTipStyleUtils::applyPopupTheme(
        m_toolTipPopup,
        m_toolTipPopupLabel,
        this,
        {m_toolTipBackgroundColor,
         m_toolTipForegroundColor,
         m_toolTipOutlineColor,
         m_toolTipCornerRadius});
}

void SessionTabBar::ensureToolTipPopup()
{
    if (m_toolTipPopup != nullptr)
        return;

    m_toolTipPopup = ToolTipStyleUtils::createPopup(
        this,
        QStringLiteral("sessionTabToolTipPopup"),
        QStringLiteral("sessionTabToolTipPopupLabel"),
        Qt::PlainText,
        &m_toolTipPopupLabel,
        true);
    applyToolTipTheme();
}

void SessionTabBar::hideTabToolTip()
{
    if (m_toolTipPopup != nullptr)
        m_toolTipPopup->hide();
}

void SessionTabBar::showTabToolTip(const QPoint& pos, const QPoint& globalPos)
{
    const int index = tabAt(pos);
    if (index < 0) {
        hideTabToolTip();
        return;
    }

    QWidget* closeButton = tabButton(index, QTabBar::RightSide);
    if (closeButton != nullptr
        && closeButton->rect().contains(closeButton->mapFromGlobal(globalPos))) {
        hideTabToolTip();
        return;
    }

    const QString text = tabToolTip(index).isEmpty() ? tabText(index) : tabToolTip(index);
    if (tabIcon(index).isNull() && fontMetrics().horizontalAdvance(text)
        <= tabTextRect(index, tabRect(index)).width()) {
        hideTabToolTip();
        return;
    }

    ensureToolTipPopup();
    ToolTipStyleUtils::showPopup(m_toolTipPopup,
                                 m_toolTipPopupLabel,
                                 text,
                                 this,
                                 globalPos,
                                 m_toolTipCornerRadius);
}

void SessionTabBar::showCloseButtonToolTip(const QPoint& globalPos)
{
    ensureToolTipPopup();
    ToolTipStyleUtils::showPopup(m_toolTipPopup,
                                 m_toolTipPopupLabel,
                                 MainWindow::tr("Close Session"),
                                 this,
                                 globalPos,
                                 m_toolTipCornerRadius);
}

QRect SessionTabBar::tabTextRect(int index, const QRect& rect) const
{
    const int rightButtonWidth = tabButton(index, QTabBar::RightSide) != nullptr
        && tabButton(index, QTabBar::RightSide)->isVisible()
        ? tabButton(index, QTabBar::RightSide)->width() + 6
        : 0;
    return pillRect(rect).adjusted(12 + (tabIcon(index).isNull() ? 0 : 22), 0, -12 - rightButtonWidth, 0);
}

void SessionTabBar::updateHoveredTab(const QPoint& pos)
{
    const int hoveredTabIndex = tabAt(pos);
    if (m_hoveredTabIndex != hoveredTabIndex) {
        m_hoveredTabIndex = hoveredTabIndex;
        refreshCloseButtons();
        update();
    }
    setCursor(hoveredTabIndex >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

QRect SessionTabBar::pillRect(const QRect& tabRect) const
{
    return tabRect.adjusted(2, 3, -2, 0);
}

QPainterPath SessionTabBar::topRoundedTabPath(const QRect& rect) const
{
    const QRectF tab(rect);
    const qreal radius = qMin(qreal(UiConfig::ControlCornerRadius),
                             qMin(tab.width() / 2.0, tab.height() / 2.0));
    QPainterPath path;
    path.moveTo(tab.left(), tab.bottom());
    path.lineTo(tab.left(), tab.top() + radius);
    path.quadTo(tab.left(), tab.top(), tab.left() + radius, tab.top());
    path.lineTo(tab.right() - radius, tab.top());
    path.quadTo(tab.right(), tab.top(), tab.right(), tab.top() + radius);
    path.lineTo(tab.right(), tab.bottom());
    path.closeSubpath();
    return path;
}

void SessionTabBar::paintTab(QPainter* painter, int index, const QRect& rect, bool dragged) const
{
    if (index < 0 || index >= count() || rect.isEmpty())
        return;

    const bool selected = index == currentIndex();
    const bool hovered = index == m_hoveredTabIndex && !m_visualDragActive;
    const QRect pill = pillRect(rect);
    if (selected || hovered || dragged) {
        const QColor fill = selected
            ? m_selectedTabColor
            : (hovered || dragged ? m_hoveredTabColor : m_inactiveTabColor);
        painter->setPen(Qt::NoPen);
        painter->setBrush(fill);
        painter->drawPath(topRoundedTabPath(pill));
    }
    if (selected && m_activePaneSelectedTabIndicatorColor.isValid()) {
        const int strokeWidth = UiConfig::ActiveSessionTabIndicatorStrokeWidth;
        const qreal y = pill.bottom() - (strokeWidth - 1) / 2.0;
        painter->setPen(QPen(m_activePaneSelectedTabIndicatorColor,
                             strokeWidth,
                             Qt::SolidLine,
                             Qt::SquareCap));
        painter->setBrush(Qt::NoBrush);
        painter->drawLine(QPointF(pill.left(), y), QPointF(pill.right(), y));
    }

    const QRect textRect = tabTextRect(index, rect);
    if (!tabIcon(index).isNull()) {
        const QRect iconRect(textRect.left() - 22, textRect.center().y() - 8, 16, 16);
        tabIcon(index).paint(painter, iconRect);
    }
    painter->setPen(selected ? m_selectedTextColor : (hovered ? m_hoveredTextColor : m_tabTextColor));
    painter->setFont(font());
    painter->drawText(textRect,
                      Qt::AlignVCenter | Qt::AlignLeft,
                      fontMetrics().elidedText(tabText(index), elideMode(), textRect.width()));
}

void SessionTabBar::updateDropIndicator(const QPoint& pos)
{
    int index = tabAt(clampDropPos(pos));
    if (index < 0) {
        if (count() > 0 && pos.x() < tabRect(0).left())
            index = 0;
        else
            index = count();
    }
    if (index < 0)
        index = count();
    else if (clampDropPos(pos).x() > tabRect(index).center().x())
        ++index;

    if (m_dropIndicatorIndex != index) {
        m_dropIndicatorIndex = index;
        update();
    }
}

bool SessionTabBar::shouldStartCrossBarDrag(const QPoint& pos, const QPoint& globalPos) const
{
    if (count() == 0)
        return true;

    const int detachDistance = QApplication::startDragDistance();
    if (pos.y() < -detachDistance || pos.y() >= height() + detachDistance)
        return true;

    QWidget* topLevel = window();
    return topLevel != nullptr && !topLevel->frameGeometry().contains(globalPos);
}

QPoint SessionTabBar::clampTabDragPos(const QPoint& pos) const
{
    if (count() == 0)
        return pos;

    return QPoint(qBound(tabRect(0).left(), pos.x(), tabRect(count() - 1).right()),
                  qBound(0, pos.y(), height() - 1));
}

QPoint SessionTabBar::clampDropPos(const QPoint& pos) const
{
    if (count() == 0)
        return pos;

    return QPoint(qBound(tabRect(0).left(), pos.x(), tabRect(count() - 1).right()),
                  qBound(0, pos.y(), height() - 1));
}

int SessionTabBar::visualTargetIndexForDrag(qreal visualLeft, int draggedWidth) const
{
    const int sourceIndex = indexOfDragSession();
    if (sourceIndex < 0 || sourceIndex >= count())
        return -1;

    int targetIndex = sourceIndex;
    if (visualLeft < tabRect(sourceIndex).left()) {
        while (targetIndex > 0 && visualLeft < tabRect(targetIndex - 1).center().x())
            --targetIndex;
    } else {
        const qreal visualRight = visualLeft + draggedWidth;
        while (targetIndex + 1 < count() && visualRight > tabRect(targetIndex + 1).center().x())
            ++targetIndex;
    }
    return qBound(0, targetIndex, count() - 1);
}

void SessionTabBar::updateDraggedTabVisual(const QPoint& pos)
{
    const int index = indexOfDragSession();
    if (index < 0 || index >= count())
        return;

    const int leftLimit = count() > 0 ? tabRect(0).left() : 0;
    const int rightLimit = count() > 0 ? tabRect(count() - 1).right() - tabRect(index).width() + 1 : width();
    const int clampedRightLimit = qMax(leftLimit, rightLimit);
    m_visualDragActive = true;
    m_visualDragLeft = qBound(leftLimit, pos.x() - m_dragTabPressOffsetX, clampedRightLimit);
    m_visualTargetIndex = visualTargetIndexForDrag(m_visualDragLeft, tabRect(index).width());
    update();
}

void SessionTabBar::commitVisualTabDrag()
{
    int index = indexOfDragSession();
    if (index < 0 || index >= count())
        return;
    if (m_visualTargetIndex < 0 || m_visualTargetIndex == index)
        return;

    moveTab(index, m_visualTargetIndex);
    m_dragTabIndex = m_visualTargetIndex;
    setCurrentIndex(m_visualTargetIndex);
}

int SessionTabBar::indexOfDragSession() const
{
    for (int i = 0; i < count(); ++i) {
        if (sessionKey(i) == m_dragSessionName)
            return i;
    }
    return m_dragTabIndex;
}

SessionPane::SessionPane(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("SessionPane"));
    setAcceptDrops(true);
    m_overlay = new QWidget(this);
    m_overlay->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_overlay->setStyleSheet(QStringLiteral("background: rgba(0, 0, 0, 80);"));
    m_overlay->hide();
}

void SessionPane::setOverlayAreaWidget(QWidget* widget)
{
    m_overlayAreaWidget = widget;
}

PaneDropZone SessionPane::dropZoneForPanePosition(const QPoint& panePos) const
{
    return dropZoneForPosition(panePos);
}

void SessionPane::watchDropTarget(QWidget* widget)
{
    if (widget == nullptr)
        return;
    widget->installEventFilter(this);
    widget->setAcceptDrops(true);
}

void SessionPane::mousePressEvent(QMouseEvent* event)
{
    if (paneActivated)
        paneActivated();
    QWidget::mousePressEvent(event);
}

void SessionPane::dragEnterEvent(QDragEnterEvent* event)
{
    if (acceptSessionTabDrag(event))
        return;
    QWidget::dragEnterEvent(event);
}

void SessionPane::dragMoveEvent(QDragMoveEvent* event)
{
    if (acceptSessionTabDrag(event, event->position().toPoint()))
        return;
    QWidget::dragMoveEvent(event);
}

void SessionPane::dropEvent(QDropEvent* event)
{
    if (handleSessionTabDrop(event, event->position().toPoint()))
        return;
    QWidget::dropEvent(event);
}

void SessionPane::dragLeaveEvent(QDragLeaveEvent* event)
{
    hideOverlay();
    QWidget::dragLeaveEvent(event);
}

void SessionPane::resizeEvent(QResizeEvent* event)
{
    if (m_overlay != nullptr)
        m_overlay->setGeometry(overlayRect(PaneDropZone::Center));
    QWidget::resizeEvent(event);
}

bool SessionPane::eventFilter(QObject* watched, QEvent* event)
{
    QWidget* watchedWidget = qobject_cast<QWidget*>(watched);
    if (watchedWidget == nullptr)
        return QWidget::eventFilter(watched, event);

    if (event->type() == QEvent::DragEnter) {
        QDragEnterEvent* dragEvent = static_cast<QDragEnterEvent*>(event);
        return acceptSessionTabDrag(dragEvent);
    }
    if (event->type() == QEvent::DragMove) {
        QDragMoveEvent* dragEvent = static_cast<QDragMoveEvent*>(event);
        return acceptSessionTabDrag(dragEvent, watchedWidget->mapTo(this, dragEvent->position().toPoint()));
    }
    if (event->type() == QEvent::Drop) {
        QDropEvent* dropEvent = static_cast<QDropEvent*>(event);
        return handleSessionTabDrop(dropEvent, watchedWidget->mapTo(this, dropEvent->position().toPoint()));
    }
    if (event->type() == QEvent::DragLeave) {
        hideOverlay();
        return false;
    }
    if (event->type() == QEvent::MouseButtonPress) {
        if (paneActivated)
            paneActivated();
        return false;
    }

    return QWidget::eventFilter(watched, event);
}

bool SessionPane::acceptSessionTabDrag(QDragMoveEvent* event, const QPoint& panePos)
{
    if (!event->mimeData()->hasFormat(QStringLiteral("application/x-speedcrunch-session-tab")))
        return false;
    SessionTabBar* sourceTabBar = dynamic_cast<SessionTabBar*>(event->source());
    if (shouldShowOverlayForDrag && !shouldShowOverlayForDrag(sourceTabBar)) {
        hideOverlay();
        event->acceptProposedAction();
        return true;
    }
    updateOverlay(panePos.isNull() ? event->position().toPoint() : panePos);
    event->acceptProposedAction();
    return true;
}

bool SessionPane::handleSessionTabDrop(QDropEvent* event, const QPoint& panePos)
{
    const QMimeData* mime = event->mimeData();
    if (!mime->hasFormat(QStringLiteral("application/x-speedcrunch-session-tab")))
        return false;

    QString sessionName;
    const QByteArray payload = mime->data(QStringLiteral("application/x-speedcrunch-session-tab"));
    const QJsonDocument payloadDoc = QJsonDocument::fromJson(payload);
    if (payloadDoc.isObject())
        sessionName = payloadDoc.object().value(QStringLiteral("session")).toString();
    if (sessionName.isEmpty())
        sessionName = QString::fromUtf8(payload);
    SessionTabBar* sourceTabBar = dynamic_cast<SessionTabBar*>(event->source());
    if (sourceTabBar == nullptr || sessionName.isEmpty())
        return false;

    hideOverlay();
    if (sessionTabDroppedOnPane)
        sessionTabDroppedOnPane(sourceTabBar, sessionName, panePos);
    event->acceptProposedAction();
    return true;
}

void SessionPane::updateOverlay(const QPoint& panePos)
{
    if (m_overlay == nullptr)
        return;

    m_overlay->setGeometry(overlayRect(dropZoneForPosition(panePos)));
    m_overlay->raise();
    m_overlay->show();
}

void SessionPane::hideOverlay()
{
    if (m_overlay != nullptr)
        m_overlay->hide();
}

PaneDropZone SessionPane::dropZoneForPosition(const QPoint& panePos) const
{
    const QPointF pos(panePos);
    const QRect rect = overlayBounds();
    const QPointF center(rect.center());
    const QPointF top(rect.left() + rect.width() / 2.0, rect.top());
    const QPointF bottom(rect.left() + rect.width() / 2.0, rect.bottom());
    const QPointF left(rect.left(), rect.top() + rect.height() / 2.0);
    const QPointF right(rect.right(), rect.top() + rect.height() / 2.0);

    const auto distanceSquared = [&pos](const QPointF& point) {
        const QPointF delta = pos - point;
        return delta.x() * delta.x() + delta.y() * delta.y();
    };

    PaneDropZone zone = PaneDropZone::Center;
    qreal bestDistance = distanceSquared(center);
    const auto consider = [&bestDistance, &zone, &distanceSquared](PaneDropZone candidate, const QPointF& point) {
        const qreal distance = distanceSquared(point);
        if (distance < bestDistance) {
            bestDistance = distance;
            zone = candidate;
        }
    };
    consider(PaneDropZone::Top, top);
    consider(PaneDropZone::Bottom, bottom);
    consider(PaneDropZone::Left, left);
    consider(PaneDropZone::Right, right);
    return zone;
}

QRect SessionPane::overlayRect(PaneDropZone zone) const
{
    const QRect rect = overlayBounds();
    switch (zone) {
    case PaneDropZone::Center:
        return rect;
    case PaneDropZone::Top:
        return QRect(rect.left(), rect.top(), rect.width(), rect.height() / 2);
    case PaneDropZone::Bottom:
        return QRect(rect.left(), rect.top() + rect.height() / 2, rect.width(), rect.height() - rect.height() / 2);
    case PaneDropZone::Left:
        return QRect(rect.left(), rect.top(), rect.width() / 2, rect.height());
    case PaneDropZone::Right:
        return QRect(rect.left() + rect.width() / 2, rect.top(), rect.width() - rect.width() / 2, rect.height());
    }
    return rect;
}

QRect SessionPane::overlayBounds() const
{
    if (m_overlayAreaWidget == nullptr)
        return this->rect();

    const QPoint topLeft = m_overlayAreaWidget->mapTo(this, QPoint(0, 0));
    return QRect(topLeft, m_overlayAreaWidget->size());
}

QWidget* paneWidgetForDisplay(ResultDisplay* display)
{
    QWidget* widget = display;
    while (widget != nullptr && !qobject_cast<QSplitter*>(widget->parentWidget()))
        widget = widget->parentWidget();
    return widget;
}

} // namespace SessionPaneWidgets

using SessionPaneWidgets::PaneDropZone;
using SessionPaneWidgets::SessionPane;
using SessionPaneWidgets::paneWidgetForDisplay;

static void saveMovingSessionDraft(ResultDisplay* display, Session* session)
{
    if (session == nullptr || session->isPlot() || display->session() != session)
        return;

    QWidget* pane = display->parentWidget();
    if (Editor* editor = pane ? pane->findChild<Editor*>(QString(), Qt::FindDirectChildrenOnly) : nullptr)
        session->setEditorText(editor->text());
}

void MainWindow::detachSessionTab(QTabBar* tabBar, const QString& sessionName, const QPoint& globalPos)
{
    if (sessionName.isEmpty())
        return;
    ResultDisplay* sourceDisplay = m_workspace->tabBarDisplay(tabBar);
    if (sourceDisplay == nullptr)
        return;
    if (!m_workspace->paneSessionNames(sourceDisplay).contains(sessionName, Qt::CaseInsensitive))
        return;

    Session* sourceSession = m_workspace->loadedSessions.value(sessionName, nullptr);
    if (sourceSession == nullptr)
        return;
    saveMovingSessionDraft(sourceDisplay, sourceSession);

    const QString previousLayoutJson = m_settings->sessionLayoutJson;
    m_settings->sessionLayoutJson.clear();
    MainWindow* detachedWindow = new MainWindow(false, WindowLayout::Minimal);
    m_settings->sessionLayoutJson = previousLayoutJson;
    detachedWindow->show();
    detachedWindow->move(globalPos - QPoint(detachedWindow->width() / 4, 18));

    const QStringList detachedNames = detachedWindow->m_workspace->loadedSessions.keys();
    for (const QString& name : detachedNames) {
        Session* sessionToDelete = detachedWindow->m_workspace->loadedSessions.take(name);
        detachedWindow->m_workspace->viewportAnchors.remove(name);
        detachedWindow->m_workspace->scrollValues.remove(name);
        if (sessionToDelete == detachedWindow->m_workspace->activeSession)
            detachedWindow->m_workspace->activeSession = nullptr;
        if (sessionToDelete != nullptr)
            delete sessionToDelete;
    }
    Session* movedSession = new Session(*sourceSession);
    detachedWindow->m_workspace->loadedSessions.insert(sessionName, movedSession);
    detachedWindow->applyUserDefinitions();
    detachedWindow->m_workspace->paneTabs.insert(detachedWindow->m_workspace->activeDisplay, QStringList(sessionName));
    detachedWindow->m_workspace->currentTabs.insert(detachedWindow->m_workspace->activeDisplay, sessionName);
    detachedWindow->m_workspace->activeDisplay->setSession(movedSession);
    detachedWindow->activateSession(movedSession);
    detachedWindow->updatePaneLoadedSessionCounts();
    detachedWindow->updatePaneTabBars();

    removeSessionTabFromPane(sourceDisplay, sessionName, true);
    const auto referencedByRemainingPanes = [this](const QString& name) {
        for (ResultDisplay* display : m_workspace->splitPaneDisplays()) {
            if (m_workspace->paneSessionNames(display).contains(name, Qt::CaseInsensitive))
                return true;
        }
        return false;
    };
    if (!referencedByRemainingPanes(sessionName)) {
        Session* sessionToDelete = m_workspace->loadedSessions.take(sessionName);
        m_workspace->viewportAnchors.remove(sessionName);
        m_workspace->scrollValues.remove(sessionName);
        if (sessionToDelete != nullptr && sessionToDelete != m_workspace->activeSession)
            delete sessionToDelete;
    }
    updatePaneLoadedSessionCounts();
    updatePaneTabBars();
    detachedWindow->saveSessionLayout(false);
    saveSessionLayout(false);
}

void MainWindow::moveSessionTab(QTabBar* sourceTabBar, QTabBar* targetTabBar, const QString& name, int targetIndex)
{
    if (m_shutdownStateSaved)
        return;
    ResultDisplay* sourceDisplay = m_workspace->tabBarDisplay(sourceTabBar);
    ResultDisplay* targetDisplay = m_workspace->tabBarDisplay(targetTabBar);
    if (targetDisplay == nullptr || name.isEmpty())
        return;
    MainWindow* sourceWindow = this;
    if (sourceDisplay == nullptr && sourceTabBar != nullptr)
        sourceWindow = qobject_cast<MainWindow*>(sourceTabBar->window());
    if (sourceDisplay == nullptr && sourceWindow != nullptr)
        sourceDisplay = sourceWindow->m_workspace->tabBarDisplay(sourceTabBar);
    if (sourceDisplay == nullptr || sourceWindow == nullptr)
        return;

    const bool crossWindowMove = sourceWindow != this;
    if (!crossWindowMove && !m_workspace->loadedSessions.contains(name))
        return;
    if (crossWindowMove && !sourceWindow->m_workspace->loadedSessions.contains(name))
        return;

    QStringList sourceNames = crossWindowMove
        ? sourceWindow->m_workspace->paneSessionNames(sourceDisplay)
        : m_workspace->paneSessionNames(sourceDisplay);
    if (!sourceNames.contains(name, Qt::CaseInsensitive))
        return;
    QStringList targetNames = m_workspace->paneSessionNames(targetDisplay);
    if (crossWindowMove) {
        Session* sourceSession = sourceWindow->m_workspace->loadedSessions.value(name, nullptr);
        if (sourceSession == nullptr)
            return;

        saveMovingSessionDraft(sourceDisplay, sourceSession);
        Session* movedSession = new Session(*sourceSession);
        m_workspace->loadedSessions.insert(name, movedSession);
        applyUserDefinitions();

        if (!targetNames.contains(name, Qt::CaseInsensitive))
            targetNames.insert(qBound(0, targetIndex, targetNames.size()), name);
        m_workspace->paneTabs.insert(targetDisplay, targetNames);
        m_workspace->switchPaneToSession(targetDisplay, name);

        sourceWindow->removeSessionTabFromPane(sourceDisplay, name, true);
        const auto referencedByRemainingPanes = [sourceWindow](const QString& sessionName) {
            for (ResultDisplay* display : sourceWindow->m_workspace->splitPaneDisplays()) {
                if (sourceWindow->m_workspace->paneSessionNames(display).contains(sessionName, Qt::CaseInsensitive))
                    return true;
            }
            return false;
        };
        if (!referencedByRemainingPanes(name)) {
            Session* removedSession = sourceWindow->m_workspace->loadedSessions.take(name);
            sourceWindow->m_workspace->viewportAnchors.remove(name);
            sourceWindow->m_workspace->scrollValues.remove(name);
            if (removedSession != nullptr && removedSession != sourceWindow->m_workspace->activeSession)
                delete removedSession;
        }

        sourceWindow->updatePaneLoadedSessionCounts();
        sourceWindow->updatePaneTabBars();
        sourceWindow->saveSessionLayout(false);
        updatePaneLoadedSessionCounts();
        updatePaneTabBars();
        saveSessionLayout(false);
        return;
    }

    if (sourceDisplay == targetDisplay) {
        const int sourceIndex = sourceNames.indexOf(name);
        sourceNames.removeAll(name);
        if (sourceIndex >= 0 && sourceIndex < targetIndex)
            --targetIndex;
        sourceNames.insert(qBound(0, targetIndex, sourceNames.size()), name);
        m_workspace->paneTabs.insert(sourceDisplay, sourceNames);
        updatePaneTabBars();
        saveSessionLayout(false);
        return;
    }

    saveMovingSessionDraft(sourceDisplay, m_workspace->loadedSessions.value(name, nullptr));
    sourceNames.removeAll(name);
    if (!targetNames.contains(name, Qt::CaseInsensitive))
        targetNames.insert(qBound(0, targetIndex, targetNames.size()), name);

    if (sourceNames.isEmpty()) {
        if (m_workspace->splitPaneDisplays().size() > 1) {
            m_workspace->paneTabs.insert(targetDisplay, targetNames);
            removePaneForDisplay(sourceDisplay);
            m_workspace->switchPaneToSession(targetDisplay, name);
            updatePaneLoadedSessionCounts();
            updatePaneTabBars();
            saveSessionLayout(false);
            return;
        }

        Session* replacement = createUntitledSession(false);
        if (replacement != nullptr)
            sourceNames.append(replacement->name());
    }

    m_workspace->paneTabs.insert(sourceDisplay, sourceNames);
    if (m_workspace->currentTabs.value(sourceDisplay).compare(name, Qt::CaseInsensitive) == 0) {
        m_workspace->currentTabs.insert(sourceDisplay, sourceNames.first());
        if (Session* sourceSession = m_workspace->loadedSessions.value(sourceNames.first(), nullptr)) {
            sourceDisplay->setSession(sourceSession);
            m_workspace->showPage(sourceDisplay, sourceSession);
            sourceDisplay->refresh();
            QWidget* page = sourceDisplay->parentWidget();
            if (Editor* sourceEditor = page ? page->findChild<Editor*>(QString(), Qt::FindDirectChildrenOnly) : nullptr) {
                sourceEditor->setSession(sourceSession);
                sourceEditor->setText(sourceSession->editorText());
                sourceEditor->setCursorPosition(sourceEditor->text().size());
                sourceEditor->updateHistory();
                sourceEditor->refreshAutoCalc();
            }
        }
    }
    m_workspace->paneTabs.insert(targetDisplay, targetNames);

    m_workspace->switchPaneToSession(targetDisplay, name);
    updatePaneLoadedSessionCounts();
    updatePaneTabBars();
    saveSessionLayout(false);
}

void MainWindow::moveSessionTabToPane(QTabBar* sourceTabBar, ResultDisplay* targetDisplay, const QString& name, const QPoint& panePos)
{
    if (sourceTabBar == nullptr || targetDisplay == nullptr || name.isEmpty())
        return;
    MainWindow* sourceWindow = qobject_cast<MainWindow*>(sourceTabBar->window());
    ResultDisplay* sourceDisplay = m_workspace->tabBarDisplay(sourceTabBar);
    if (sourceDisplay == nullptr && sourceWindow != nullptr)
        sourceDisplay = sourceWindow->m_workspace->tabBarDisplay(sourceTabBar);
    if (sourceDisplay == nullptr || sourceWindow == nullptr)
        return;

    QWidget* targetPane = paneWidgetForDisplay(targetDisplay);
    if (targetPane == nullptr)
        return;
    PaneDropZone zone = PaneDropZone::Center;
    if (SessionPane* sessionPane = dynamic_cast<SessionPane*>(targetPane))
        zone = sessionPane->dropZoneForPanePosition(panePos);

    const bool crossWindowMove = (sourceWindow != this);
    if (crossWindowMove) {
        QTabBar* targetTabBar = m_workspace->displayTabBar(targetDisplay);
        if (targetTabBar == nullptr)
            return;
        const int insertIndex = m_workspace->paneSessionNames(targetDisplay).size();
        moveSessionTab(sourceTabBar, targetTabBar, name, insertIndex);
        if (zone == PaneDropZone::Center)
            return;
        QTabBar* localTargetTabBar = m_workspace->displayTabBar(targetDisplay);
        ResultDisplay* localSourceDisplay = localTargetTabBar ? m_workspace->tabBarDisplay(localTargetTabBar) : nullptr;
        if (localTargetTabBar == nullptr || localSourceDisplay == nullptr)
            return;
        switch (zone) {
        case PaneDropZone::Top:
            splitPaneWithSession(localTargetTabBar, targetDisplay, name, Qt::Vertical, false);
            return;
        case PaneDropZone::Bottom:
            splitPaneWithSession(localTargetTabBar, targetDisplay, name, Qt::Vertical, true);
            return;
        case PaneDropZone::Left:
            splitPaneWithSession(localTargetTabBar, targetDisplay, name, Qt::Horizontal, false);
            return;
        case PaneDropZone::Right:
            splitPaneWithSession(localTargetTabBar, targetDisplay, name, Qt::Horizontal, true);
            return;
        case PaneDropZone::Center:
            return;
        }
    }

    switch (zone) {
    case PaneDropZone::Center:
        if (sourceDisplay == targetDisplay)
            return;
        if (sourceWindow != this) {
            if (QTabBar* targetTabBar = m_workspace->displayTabBar(targetDisplay))
                moveSessionTab(sourceTabBar, targetTabBar, name, m_workspace->paneSessionNames(targetDisplay).size());
            return;
        }
        {
            saveMovingSessionDraft(sourceDisplay, m_workspace->loadedSessions.value(name, nullptr));
            QStringList targetNames = m_workspace->paneSessionNames(targetDisplay);
            if (!targetNames.contains(name, Qt::CaseInsensitive))
                targetNames.append(name);
            m_workspace->paneTabs.insert(targetDisplay, targetNames);
            removeSessionTabFromPane(sourceDisplay, name, true);
            m_workspace->switchPaneToSession(targetDisplay, name);
            updatePaneLoadedSessionCounts();
            saveSessionLayout(false);
        }
        break;
    case PaneDropZone::Top:
        splitPaneWithSession(sourceTabBar, targetDisplay, name, Qt::Vertical, false);
        break;
    case PaneDropZone::Bottom:
        splitPaneWithSession(sourceTabBar, targetDisplay, name, Qt::Vertical, true);
        break;
    case PaneDropZone::Left:
        splitPaneWithSession(sourceTabBar, targetDisplay, name, Qt::Horizontal, false);
        break;
    case PaneDropZone::Right:
        splitPaneWithSession(sourceTabBar, targetDisplay, name, Qt::Horizontal, true);
        break;
    }
}

void MainWindow::splitPaneWithSession(QTabBar* sourceTabBar, ResultDisplay* targetDisplay, const QString& name, Qt::Orientation orientation, bool insertAfter)
{
    ResultDisplay* sourceDisplay = m_workspace->tabBarDisplay(sourceTabBar);
    Session* session = m_workspace->loadedSessions.value(name, nullptr);
    if (sourceDisplay == nullptr || targetDisplay == nullptr || session == nullptr)
        return;

    QStringList sourceNames = m_workspace->paneSessionNames(sourceDisplay);
    if (!sourceNames.contains(name, Qt::CaseInsensitive))
        return;

    QWidget* activePane = paneWidgetForDisplay(targetDisplay);
    QSplitter* parentSplitter = qobject_cast<QSplitter*>(activePane ? activePane->parentWidget() : nullptr);
    if (parentSplitter == nullptr)
        return;

    Editor* targetEditor = targetDisplay->parentWidget()
        ? targetDisplay->parentWidget()->findChild<Editor*>(QString(), Qt::FindDirectChildrenOnly)
        : nullptr;
    if (targetEditor == nullptr)
        return;

    const int activeIndex = parentSplitter->indexOf(activePane);
    if (activeIndex < 0)
        return;
    const QList<int> parentSizesBefore = parentSplitter->sizes();
    const int activeSize = activeIndex < parentSizesBefore.size()
        ? parentSizesBefore.at(activeIndex)
        : qMax(1, orientation == Qt::Horizontal ? activePane->width() : activePane->height());

    saveMovingSessionDraft(sourceDisplay, session);

    ResultDisplay* display = new ResultDisplay();
    display->setFrameStyle(QFrame::NoFrame);
    display->setFont(targetDisplay->font());
    display->setHoverHighlightEnabled(m_settings->hoverHighlightResults);
    display->setLoadedSessionCount(1);
    display->rehighlight();

    Editor* editor = new Editor();
    editor->setFrameStyle(QFrame::NoFrame);
    editor->setFont(targetEditor->font());
    editor->setAutoCalcEnabled(m_settings->autoCalc);
    editor->setAutoCompletionEnabled(m_settings->autoCompletion);
    editor->setText(session->editorText());
    editor->setCursorPosition(editor->text().size());
    editor->rehighlight();

    QWidget* pane = m_workspace->createEditorDisplayPane(display, editor);
    m_workspace->configureEditorDisplayPane(display, editor);

    QSplitter* targetSplitter = parentSplitter;
    if (parentSplitter->orientation() != orientation) {
        QSplitter* nestedSplitter = new QSplitter(orientation);
        nestedSplitter->setChildrenCollapsible(false);
        nestedSplitter->setHandleWidth(UiConfig::SessionPaneSplitterWidth);
        nestedSplitter->setStyleSheet(m_workspace->splitContainer->styleSheet());
        activePane->setParent(nullptr);
        parentSplitter->insertWidget(activeIndex, nestedSplitter);
        if (insertAfter) {
            nestedSplitter->addWidget(activePane);
            nestedSplitter->addWidget(pane);
        } else {
            nestedSplitter->addWidget(pane);
            nestedSplitter->addWidget(activePane);
        }
        targetSplitter = nestedSplitter;
        if (parentSizesBefore.size() == parentSplitter->count())
            parentSplitter->setSizes(parentSizesBefore);
    } else {
        const int insertIndex = insertAfter ? activeIndex + 1 : activeIndex;
        parentSplitter->insertWidget(insertIndex, pane);
    }

    m_workspace->currentTabs.insert(display, name);
    m_workspace->paneTabs.insert(display, QStringList(name));
    display->setSession(session);
    editor->setSession(session);
    m_workspace->showPage(display, session);

    const int firstHalf = qMax(1, activeSize / 2);
    const int secondHalf = qMax(1, activeSize - firstHalf);
    if (targetSplitter == parentSplitter) {
        QList<int> sizes = parentSizesBefore;
        if (activeIndex < sizes.size()) {
            sizes[activeIndex] = insertAfter ? firstHalf : secondHalf;
            sizes.insert(insertAfter ? activeIndex + 1 : activeIndex,
                         insertAfter ? secondHalf : firstHalf);
            if (sizes.size() == targetSplitter->count())
                targetSplitter->setSizes(sizes);
        }
    } else {
        targetSplitter->setSizes(QList<int>({ firstHalf, secondHalf }));
    }

    display->refresh();
    editor->updateHistory();
    editor->refreshAutoCalc();
    removeSessionTabFromPane(sourceDisplay, name, true);
    updateSplitterStyleSheet();
    updatePaneLoadedSessionCounts();
    m_workspace->setActiveEditorDisplayPane(display, editor);
    updatePaneTabBars();
    saveSessionLayout(false);
}
