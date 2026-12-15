// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/editor/editorlayout.h"

#include "core/settings/settings.h"
#include "gui/editor/editor.h"
#include "gui/editor/editorcompletion.h"

#include <QAbstractTextDocumentLayout>
#include <QFontMetricsF>
#include <QResizeEvent>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QTextBlock>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

static int editorVerticalDecorationHeight()
{
    if (Settings::instance()->editorDisplayStyle == Settings::EditorDisplayClassic)
        return 2 * (EditorLayout::kEditorDocumentMargin + UiConfig::ClassicEditorVerticalPadding)
            + UiConfig::OutlineStrokeWidth;
    return EditorLayout::kEditorOuterTop + EditorLayout::kEditorOuterBottom + 2 * EditorLayout::kEditorVerticalPadding
           + 2 * EditorLayout::kEditorDocumentMargin + 2 * UiConfig::OutlineStrokeWidth;
}

static int editorLineHeight(const QFont& font)
{
    // QPlainTextEdit advances each line by a whole-pixel height. Integer font
    // metrics can round down and leave too little space below the text.
    return int(std::ceil(QFontMetricsF(font).height()));
}

void Editor::configureEditorLayout()
{
    setViewportMargins(0, 0, 0, 0);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    setTabChangesFocus(true);
    setLineWrapMode(QPlainTextEdit::WidgetWidth);
    setWordWrapMode(QTextOption::WrapAnywhere);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setCursorWidth(EditorLayout::kEditorCursorWidth);
    setAttribute(Qt::WA_StyledBackground, true);
    viewport()->setObjectName(QStringLiteral("editorViewport"));
    viewport()->setAutoFillBackground(false);
    document()->setDocumentMargin(EditorLayout::kEditorDocumentMargin);
}

QSize Editor::sizeHint() const
{
    ensurePolished();
    const QFontMetrics metrics = fontMetrics();
    const int width = metrics.horizontalAdvance('x') * 10;
    const int height = editorLineHeight(font()) + editorVerticalDecorationHeight();
    return QSize(width, height);
}

void Editor::resizeEvent(QResizeEvent* event)
{
    QPlainTextEdit::resizeEvent(event);
    updateHeightAndEnsureCursorVisible();
    updateHistoryKeyBindings();
}

void Editor::scrollContentsBy(int dx, int dy)
{
    if (dy && !m_canScrollWrappedText) {
        verticalScrollBar()->setValue(verticalScrollBar()->minimum());
        return;
    }
    QPlainTextEdit::scrollContentsBy(dx, dy);
}

void Editor::updateHeightForWrappedText()
{
    int visualLineCount = 0;
    qreal blockTop = 0;
    qreal textHeight = 0;

    for (QTextBlock block = document()->begin(); block.isValid(); block = block.next()) {
        // Highlighting can invalidate wrapping before Qt lays the block out again.
        // Resolve it before counting lines so the editor does not briefly shrink.
        const QRectF bounds = blockBoundingRect(block);
        const QTextLayout* layout = block.layout();
        if (layout) {
            for (int i = 0; i < layout->lineCount() && visualLineCount + i < 5; ++i) {
                const QTextLine line = layout->lineAt(i);
                textHeight = qMax(textHeight, blockTop + line.y() + line.height());
            }
        }
        visualLineCount += layout ? std::max(1, layout->lineCount()) : 1;
        blockTop += bounds.height();
    }

    // Use Qt's laid-out span, including leading and font fallback. Multiplying
    // font metrics by the line count can leave extra space or clip the text.
    if (textHeight <= 0)
        textHeight = editorLineHeight(font());
    m_canScrollWrappedText = visualLineCount > 5;
    setFixedHeight(int(std::ceil(textHeight)) + editorVerticalDecorationHeight());
    if (!m_canScrollWrappedText)
        verticalScrollBar()->setValue(verticalScrollBar()->minimum());
}

void Editor::updateHeightAndEnsureCursorVisible()
{
    // An open edit block can still have line and glyph data from the old text.
    // Qt updates the layout and notifies the editor when the block closes.
    if (m_inputEditInProgress || m_updatingWrappedTextHeight)
        return;
    const QScopedValueRollback<bool> updatingHeight(m_updatingWrappedTextHeight, true);
    updateHeightForWrappedText();
    if (m_canScrollWrappedText)
        ensureCursorVisible();
}

void Editor::wheelEvent(QWheelEvent* event)
{
    if (m_completion->handleEditorWheelEvent(event))
        return;

    if (event->angleDelta().y() > 0)
        historyBack();
    else if (event->angleDelta().y() < 0)
        historyForward();
    event->accept();
}
