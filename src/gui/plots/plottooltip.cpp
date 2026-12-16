// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plottooltip.h"

#include <QApplication>
#include <QCursor>
#include <QEnterEvent>
#include <QFrame>
#include <QHelpEvent>
#include <QHoverEvent>
#include <QLabel>
#include <QMouseEvent>

namespace {

// Longer texts wrap. The width is in average characters.
constexpr int maximumLineLength = 60;

}

PlotToolTip::PlotToolTip(const QString& objectName, QWidget* parent)
    : QObject(parent)
{
    setObjectName(objectName);
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &PlotToolTip::hide);
}

void PlotToolTip::watch(QWidget* widget)
{
    if (!widget->testAttribute(Qt::WA_Hover))
        widget->setMouseTracking(true);
    widget->installEventFilter(this);
}

void PlotToolTip::setTheme(const ToolTipStyleUtils::PopupTheme& theme)
{
    m_theme = theme;
    ToolTipStyleUtils::applyPopupTheme(m_popup, m_label, static_cast<QWidget*>(parent()), m_theme);
}

void PlotToolTip::show(QWidget* widget, const QPoint& globalPosition)
{
    if (m_dismissedAt == globalPosition || QApplication::mouseButtons() != Qt::NoButton)
        return;
    m_dismissedAt.reset();
    const QString text = widget->toolTip();
    if (text.isEmpty()) {
        hide();
        return;
    }
    if (!m_popup) {
        auto* owner = static_cast<QWidget*>(parent());
        m_popup = ToolTipStyleUtils::createPopup(owner, objectName(), objectName() + QStringLiteral("Label"),
                                                 Qt::PlainText, &m_label, true);
        ToolTipStyleUtils::applyPopupTheme(m_popup, m_label, owner, m_theme);
    }
    m_widget = widget;
    m_position = globalPosition;
    const QFontMetrics metrics = m_label->fontMetrics();
    m_label->setWordWrap(metrics.size(0, text).width() > maximumLineLength * metrics.averageCharWidth());
    ToolTipStyleUtils::showPopup(m_popup, m_label, text, widget, globalPosition, m_theme.cornerRadius);
    const int duration = widget->toolTipDuration();
    m_timer.start(duration < 0 ? 10000 : duration);
}

void PlotToolTip::hide()
{
    m_timer.stop();
    if (m_popup)
        m_popup->hide();
}

bool PlotToolTip::eventFilter(QObject* watched, QEvent* event)
{
    auto* widget = static_cast<QWidget*>(watched);
    switch (event->type()) {
    case QEvent::Enter:
        show(widget, static_cast<QEnterEvent*>(event)->globalPosition().toPoint());
        break;
    case QEvent::MouseMove:
        show(widget, static_cast<QMouseEvent*>(event)->globalPosition().toPoint());
        break;
    case QEvent::HoverMove:
        show(widget, widget->mapToGlobal(static_cast<QHoverEvent*>(event)->position().toPoint()));
        break;
    case QEvent::ToolTip:
        show(widget, static_cast<QHelpEvent*>(event)->globalPos());
        return true;
    case QEvent::ToolTipChange:
        // The text can change while the pointer rests on the widget.
        if (m_popup && m_popup->isVisible() && m_widget == widget)
            show(widget, m_position);
        break;
    case QEvent::MouseButtonPress:
    case QEvent::KeyPress:
    case QEvent::Wheel:
        m_dismissedAt = QCursor::pos();
        hide();
        break;
    case QEvent::Leave:
    case QEvent::Hide:
    case QEvent::WindowDeactivate:
        hide();
        break;
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}
