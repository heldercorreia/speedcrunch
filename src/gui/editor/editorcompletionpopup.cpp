// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/editor/editorcompletionpopup.h"

#include "gui/editor/editor.h"

#include <QGuiApplication>
#include <QPointer>
#include <QScreen>
#include <QTextCursor>
#include <QTimer>
#include <QVersionNumber>

QRect CompletionPopupUtils::anchorRect(const QRect& editor, int anchorX)
{
    return QRect(qBound(editor.left(), anchorX, editor.right()), editor.top(),
                 1, editor.height());
}

QRect CompletionPopupUtils::compositorGeometry(const QRect& anchor, const QSize& requestedSize,
                                               const QSize& availableSize)
{
    // Without a global window position, limit unusually tall lists to a height
    // that fits on at least one side of an on-screen editor. The compositor
    // determines which side has room and may constrain the size further.
    const int height = qMin(requestedSize.height(),
                             qMax(0, (availableSize.height() - anchor.height()) / 2));
    if (height <= 0)
        return QRect();
    return QRect(QPoint(anchor.left(), anchor.bottom() + 1),
                 QSize(qMin(requestedSize.width(), availableSize.width()), height));
}

QRect CompletionPopupUtils::geometry(const QRect& editor, int anchorX,
                                      const QSize& requestedSize, const QRect& bounds)
{
    const int below = qMax(0, bounds.bottom() - editor.bottom());
    const int above = qMax(0, editor.top() - bounds.top());
    const bool useBelow = requestedSize.height() <= below
        || (requestedSize.height() > above && below >= above);
    const int height = qMin(requestedSize.height(), useBelow ? below : above);
    if (height <= 0)
        return QRect();

    const int x = qBound(bounds.left(), anchorX,
                         qMax(bounds.left(), bounds.right() + 1 - requestedSize.width()));
    const int y = useBelow ? editor.bottom() + 1 : editor.top() - height;
    return QRect(QPoint(x, y), QSize(requestedSize.width(), height));
}

static QPointer<Editor> s_completionMouseSelectionOwner;

bool CompletionPopupUtils::usesWaylandPositioner()
{
    // Qt's xdg-shell anchor overrides are available starting with Qt 6.6.
    return QGuiApplication::platformName().startsWith(QLatin1String("wayland"))
        && QVersionNumber::fromString(QString::fromLatin1(qVersion())) >= QVersionNumber(6, 6);
}

static void updateCompletionTransientParent(QWidget* popup, Editor* editor)
{
    // Let show() create the native popup normally. Calling winId() here sets
    // WA_NativeWindow and forces the editor's viewport/scrollbars into native
    // sibling windows, disrupting their backing-store composition on Wayland.
    // Existing popups still need their transient parent refreshed after a pane
    // moves between windows.
    if (QWindow* window = popup->windowHandle()) {
        QWindow* parent = editor->window()->windowHandle();
        if (window->transientParent() != parent) {
            popup->hide();
            window->setTransientParent(parent);
        }
    }
}

QRect CompletionPopupUtils::geometry(Editor* editor, const QTextCursor& cursor,
                                     const QSize& size)
{
    // cursorRect includes wrapping, scrolling, text direction and text margins;
    // measuring the whole text prefix does not describe its visible position.
    const int x = editor->viewport()->mapToGlobal(editor->cursorRect(cursor).topLeft()).x();
    const QRect editorRect(editor->mapToGlobal(QPoint(0, 0)), editor->size());
    QRect bounds = editor->screen()->availableGeometry();
    if (usesWaylandPositioner()) {
        // Global top-level positions on Wayland are guesses. Request placement
        // below the editor and let xdg-shell flip it using the real screen space.
        return CompletionPopupUtils::compositorGeometry(
            CompletionPopupUtils::anchorRect(editorRect, x), size, bounds.size());
    }
    if (QGuiApplication::platformName().startsWith(QLatin1String("wayland"))
        && editor->window() != editor) {
        // Wayland reports no reliable global position for the containing window.
        // Keep the popup inside its client area, whose coordinates are known,
        // so the compositor does not slide a screen-constrained popup over input.
        QWidget* window = editor->window();
        bounds = QRect(window->mapToGlobal(QPoint(0, 0)), window->size());
    }
    return CompletionPopupUtils::geometry(editorRect, x, size, bounds);
}

QRect CompletionPopupUtils::placementAnchor(QWidget* popup, Editor* editor, const QTextCursor& cursor)
{
    updateCompletionTransientParent(popup, editor);
    QWidget* parent = editor->window();
    const QRect editorRect(editor->mapTo(parent, QPoint(0, 0)), editor->size());
    const int anchorX = editor->viewport()->mapTo(parent, editor->cursorRect(cursor).topLeft()).x();
    return CompletionPopupUtils::anchorRect(editorRect, anchorX);
}

void CompletionPopupUtils::holdMouseSelection(Editor* editor)
{
    s_completionMouseSelectionOwner = editor;
    QTimer::singleShot(250, editor, [editor]() {
        if (s_completionMouseSelectionOwner == editor)
            s_completionMouseSelectionOwner = nullptr;
    });
}

Editor* Editor::completionMouseSelectionOwner()
{
    return s_completionMouseSelectionOwner;
}
