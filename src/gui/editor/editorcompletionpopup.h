// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef GUI_EDITORCOMPLETIONPOPUP_H
#define GUI_EDITORCOMPLETIONPOPUP_H

#include "gui/theme/tooltipstyleutils.h"

#include <QRect>
#include <QVariant>
#include <QWindow>

class Editor;
class QTextCursor;
class QWidget;

namespace CompletionPopupUtils {

bool usesWaylandPositioner();
QRect anchorRect(const QRect& editor, int anchorX);
QRect compositorGeometry(const QRect& anchor, const QSize& requestedSize, const QSize& availableSize);
QRect geometry(const QRect& editor, int anchorX, const QSize& requestedSize, const QRect& bounds);
QRect placementAnchor(QWidget* popup, Editor* editor, const QTextCursor& cursor);
QRect geometry(Editor* editor, const QTextCursor& cursor, const QSize& size);
void holdMouseSelection(Editor* editor);

}

template <typename Widget>
class CompletionPopup : public Widget
{
public:
    explicit CompletionPopup(QWidget* parent = nullptr) : Widget(parent) {}

    void preparePlacement(Editor* editor, const QTextCursor& cursor,
                          const QSize& requestedSize, int cornerRadius)
    {
        const QRect anchor = CompletionPopupUtils::placementAnchor(this, editor, cursor);
        // Older xdg-shell versions cannot reposition a mapped popup. Remap it
        // when its anchor or requested size changes so every supported Qt and
        // compositor uses the new positioner.
        if (CompletionPopupUtils::usesWaylandPositioner() && this->isVisible()
            && (anchor != m_anchor || requestedSize != m_requestedSize)) {
            this->hide();
        }
        m_anchor = anchor;
        m_requestedSize = requestedSize;
        m_cornerRadius = cornerRadius;
        configurePositioner();
    }

protected:
    void showEvent(QShowEvent* event) override
    {
        // show() creates the QWindow before this event and maps it afterwards.
        // Configure the first native surface here without forcing winId().
        configurePositioner();
        Widget::showEvent(event);
    }

    void resizeEvent(QResizeEvent* event) override
    {
        Widget::resizeEvent(event);
        ToolTipStyleUtils::applyRoundedPopupMask(this, m_cornerRadius);
    }

private:
    void configurePositioner()
    {
        if (QWindow* window = this->windowHandle()) {
            // Qt's Wayland backend consumes these overrides; other platforms
            // ignore them. Keep the anchor in the transient parent's coordinates.
            window->setProperty("_q_waylandPopupAnchorRect", m_anchor);
            window->setProperty("_q_waylandPopupAnchor",
                                QVariant::fromValue(Qt::Edges(Qt::BottomEdge | Qt::LeftEdge)));
            window->setProperty("_q_waylandPopupGravity",
                                QVariant::fromValue(Qt::Edges(Qt::BottomEdge | Qt::RightEdge)));
            // xdg_positioner: slide_x = 1, flip_y = 8, resize_y = 32.
            // Vertical sliding would move the popup across the editor. Flipping
            // around its full height keeps the popup wholly below or above it.
            window->setProperty("_q_waylandPopupConstraintAdjustment", uint(1 | 8 | 32));
        }
    }

    QRect m_anchor;
    QSize m_requestedSize;
    int m_cornerRadius = 0;
};

#endif
