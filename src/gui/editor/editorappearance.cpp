// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/editor/editor.h"

#include "core/evaluator/evaluator.h"
#include "core/settings/colorscheme.h"
#include "base/mathdsl.h"
#include "core/settings/settings.h"
#include "gui/editor/constantcompletion.h"
#include "gui/editor/editorcompletion.h"
#include "gui/editor/editorcompletiontheme.h"
#include "gui/editor/editorlayout.h"
#include "gui/theme/oklchutils.h"
#include "gui/theme/startupappearance.h"
#include "gui/editor/syntaxhighlighter.h"

#include <QApplication>
#include <QAbstractTextDocumentLayout>
#include <QFontMetricsF>
#include <QPainter>
#include <QPaintEvent>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyle>
#include <QTextBlock>
#include <QTextLayout>
#include <QTimer>

static QColor editorFillColorForThemeBackground(const QColor& background)
{
    const int factor = 115;
    return background.lightnessF() < 0.5
        ? background.lighter(factor)
        : background.darker(factor);
}

void Editor::setCustomCursorVisible(bool visible)
{
    setCursorWidth(visible ? EditorLayout::kEditorCursorWidth : 0);

    if (m_customCursorVisible == visible)
        return;

    m_customCursorVisible = visible;
    if (visible)
        showThemedCursorAndRestartBlink();
    else
        hideThemedCursorAndStopBlink();
    viewport()->update();
}

void Editor::setCursorBlinkingEnabled(bool enabled)
{
    if (m_cursorBlinkingEnabled == enabled)
        return;
    m_cursorBlinkingEnabled = enabled;
    if (hasFocus() || m_completion->isVisible())
        showThemedCursorAndRestartBlink();
    else
        hideThemedCursorAndStopBlink();
}

void Editor::showThemedCursorAndRestartBlink()
{
    m_themedCursorVisible = true;
    if (shouldPaintThemedCursor() && m_cursorBlinkingEnabled) {
        const int cursorFlashTime = QApplication::cursorFlashTime();
        const int blinkInterval = cursorFlashTime > 0 ? qMax(1, cursorFlashTime / 2) : 500;
        m_cursorBlinkTimer->start(blinkInterval);
    } else {
        m_cursorBlinkTimer->stop();
    }
    viewport()->update(themedCursorRect());
}

void Editor::hideThemedCursorAndStopBlink()
{
    m_cursorBlinkTimer->stop();
    m_themedCursorVisible = false;
    viewport()->update(themedCursorRect());
}

bool Editor::shouldPaintThemedCursor() const
{
    return m_customCursorVisible && m_themePrimaryColor.isValid();
}

QRect Editor::themedCursorRect() const
{
    const QRect nativeRect = cursorRect();
    if (!nativeRect.isValid() || nativeRect.height() <= 0)
        return QRect();

    return QRect(nativeRect.x() + (nativeRect.width() - EditorLayout::kEditorCursorWidth) / 2,
                 nativeRect.y(),
                 EditorLayout::kEditorCursorWidth,
                 nativeRect.height());
}

void Editor::checkMatching()
{
    if (!Settings::instance()->syntaxHighlighting)
        return;

    m_matchingTimer->stop();
    m_matchingTimer->setSingleShot(true);
    m_matchingTimer->start();
}

void Editor::doMatchingPar()
{
    // Clear previous.
    setExtraSelections(QList<QTextEdit::ExtraSelection>());

    if (!Settings::instance()->syntaxHighlighting)
        return;

    doMatchingLeft();
    doMatchingRight();
}

void Editor::doMatchingLeft()
{
    const int currentPosition = textCursor().position();
    if (currentPosition <= 0)
        return;
    const QString currentText = text();
    const int closePos = currentPosition - 1;
    if (closePos < 0 || closePos >= currentText.size())
        return;

    const auto isOpen = [](QChar ch) {
        return ch == MathDsl::GroupStart || ch == MathDsl::UnitStart || ch == MathDsl::ListStart;
    };
    const auto isClose = [](QChar ch) {
        return ch == MathDsl::GroupEnd || ch == MathDsl::UnitEnd || ch == MathDsl::ListEnd;
    };
    const auto matchingOpen = [](QChar ch) {
        if (ch == MathDsl::GroupEnd) return MathDsl::GroupStart;
        if (ch == MathDsl::UnitEnd) return MathDsl::UnitStart;
        if (ch == MathDsl::ListEnd) return MathDsl::ListStart;
        return QChar();
    };

    const QChar closing = currentText.at(closePos);
    if (!isClose(closing))
        return;

    QVector<QChar> expectedOpenStack;
    expectedOpenStack.append(matchingOpen(closing));
    int matchPos = -1;
    for (int i = closePos - 1; i >= 0; --i) {
        const QChar ch = currentText.at(i);
        if (isClose(ch)) {
            expectedOpenStack.append(matchingOpen(ch));
            continue;
        }
        if (!isOpen(ch))
            continue;
        if (expectedOpenStack.isEmpty())
            break;
        if (ch == expectedOpenStack.last()) {
            expectedOpenStack.removeLast();
            if (expectedOpenStack.isEmpty()) {
                matchPos = i;
                break;
            }
        } else {
            break;
        }
    }

    if (matchPos < 0)
        return;

    QTextEdit::ExtraSelection hilite1;
    hilite1.cursor = textCursor();
    hilite1.cursor.setPosition(matchPos);
    hilite1.cursor.setPosition(matchPos + 1, QTextCursor::KeepAnchor);
    hilite1.format = matchedParenthesisFormat();

    QTextEdit::ExtraSelection hilite2;
    hilite2.cursor = textCursor();
    hilite2.cursor.setPosition(closePos);
    hilite2.cursor.setPosition(closePos + 1, QTextCursor::KeepAnchor);
    hilite2.format = hilite1.format;

    QList<QTextEdit::ExtraSelection> extras;
    extras << hilite1;
    extras << hilite2;
    setExtraSelections(extras);
}

void Editor::doMatchingRight()
{
    const int currentPosition = textCursor().position();
    const QString currentText = text();
    if (currentPosition < 0 || currentPosition >= currentText.size())
        return;
    const auto isOpen = [](QChar ch) {
        return ch == MathDsl::GroupStart || ch == MathDsl::UnitStart || ch == MathDsl::ListStart;
    };
    const auto isClose = [](QChar ch) {
        return ch == MathDsl::GroupEnd || ch == MathDsl::UnitEnd || ch == MathDsl::ListEnd;
    };
    const auto matchingClose = [](QChar ch) {
        if (ch == MathDsl::GroupStart) return MathDsl::GroupEnd;
        if (ch == MathDsl::UnitStart) return MathDsl::UnitEnd;
        if (ch == MathDsl::ListStart) return MathDsl::ListEnd;
        return QChar();
    };

    const int openPos = currentPosition;
    const QChar opening = currentText.at(openPos);
    if (!isOpen(opening))
        return;

    QVector<QChar> expectedCloseStack;
    expectedCloseStack.append(matchingClose(opening));
    int matchPos = -1;
    for (int i = openPos + 1; i < currentText.size(); ++i) {
        const QChar ch = currentText.at(i);
        if (isOpen(ch)) {
            expectedCloseStack.append(matchingClose(ch));
            continue;
        }
        if (!isClose(ch))
            continue;
        if (expectedCloseStack.isEmpty())
            break;
        if (ch == expectedCloseStack.last()) {
            expectedCloseStack.removeLast();
            if (expectedCloseStack.isEmpty()) {
                matchPos = i;
                break;
            }
        } else {
            break;
        }
    }

    if (matchPos < 0)
        return;

    QTextEdit::ExtraSelection hilite1;
    hilite1.cursor = textCursor();
    hilite1.cursor.setPosition(matchPos);
    hilite1.cursor.setPosition(matchPos + 1, QTextCursor::KeepAnchor);
    hilite1.format = matchedParenthesisFormat();

    QTextEdit::ExtraSelection hilite2;
    hilite2.cursor = textCursor();
    hilite2.cursor.setPosition(openPos);
    hilite2.cursor.setPosition(openPos + 1, QTextCursor::KeepAnchor);
    hilite2.format = hilite1.format;

    QList<QTextEdit::ExtraSelection> extras;
    extras << hilite1;
    extras << hilite2;
    setExtraSelections(extras);
}

void Editor::increaseFontPointSize()
{
    QFont newFont = font();
    const int newSize = newFont.pointSize() + 1;
    if (newSize > 96)
        return;
    newFont.setPointSize(newSize);
    setFont(newFont);
}

void Editor::decreaseFontPointSize()
{
    QFont newFont = font();
    const int newSize = newFont.pointSize() - 1;
    if (newSize < 8)
        return;
    newFont.setPointSize(newSize);
    setFont(newFont);
}

void Editor::changeEvent(QEvent* event)
{
    if (event->type() != QEvent::FontChange) {
        QPlainTextEdit::changeEvent(event);
        return;
    }

    // Qt can emit textChanged during a font refresh, including on first show.
    // The expression is unchanged, so do not queue autocomplete.
    const QSignalBlocker blocker(this);
    QPlainTextEdit::changeEvent(event);
    m_highlighter->rehighlight();
    updateHeightAndEnsureCursorVisible();
}

void Editor::focusInEvent(QFocusEvent* event)
{
    QPlainTextEdit::focusInEvent(event);
    showThemedCursorAndRestartBlink();
}

void Editor::focusOutEvent(QFocusEvent* event)
{
    QPlainTextEdit::focusOutEvent(event);
    if (m_completion->isVisible())
        showThemedCursorAndRestartBlink();
    else
        hideThemedCursorAndStopBlink();
}

static void paintInputDigitSeparators(QPainter& painter, const QTextBlock& block,
                                     const QPointF& offset,
                                     const QAbstractTextDocumentLayout::PaintContext& context)
{
    // The layout has already drawn the unchanged document text. Add the glyphs
    // described by SyntaxHighlighter's format properties. A space needs only
    // the reserved gap, while commas, dots and underscores need a painted glyph.
    // The grouping glyph belongs to the preceding digit for selection colors.
    // It is never a separate character that the cursor or Backspace can visit.
    const QTextLayout* layout = block.layout();
    for (const auto& range : layout->formats()) {
        const bool replacement = range.format.hasProperty(SyntaxHighlighter::InputRadixReplacement);
        const QString separator = range.format.stringProperty(replacement
            ? SyntaxHighlighter::InputRadixReplacement : SyntaxHighlighter::InputDigitSeparator);
        if (separator.isEmpty() || separator == QLatin1String(" "))
            continue;
        for (int pos = range.start; pos < range.start + range.length; ++pos) {
            const QTextLine line = layout->lineForTextPosition(pos);
            if (!line.isValid())
                continue;
            QFont font = range.format.font().resolve(layout->font());
            font.setLetterSpacing(QFont::AbsoluteSpacing, 0);
            QColor color = range.format.foreground().color();
            QBrush background = block.blockFormat().background();
            if (background == Qt::NoBrush)
                background = context.palette.base();
            for (const auto& selection : context.selections) {
                const int absolutePos = block.position() + pos;
                if (absolutePos >= selection.cursor.selectionStart()
                        && absolutePos < selection.cursor.selectionEnd()) {
                    if (selection.format.foreground() != Qt::NoBrush)
                        color = selection.format.foreground().color();
                    if (selection.format.background() != Qt::NoBrush)
                        background = selection.format.background();
                }
            }
            painter.save();
            painter.setFont(font);
            painter.setPen(color);
            const qreal x = replacement ? line.cursorToX(pos)
                : line.cursorToX(pos + 1) - range.format.fontLetterSpacing();
            if (replacement) {
                // Cover the original decimal glyph, including its selection
                // background, then draw the selected one in the same place.
                // This changes the view without rewriting the document.
                painter.fillRect(QRectF(offset + QPointF(x, line.y()),
                                       QSizeF(line.cursorToX(pos + 1) - x, line.height())), background);
            }
            painter.drawText(offset + QPointF(x, line.y() + line.ascent()), separator);
            painter.restore();
        }
    }
}

void Editor::paintEvent(QPaintEvent* event)
{
    if (m_customCursorVisible && !m_themePrimaryColor.isValid()) {
        QPlainTextEdit::paintEvent(event);
        if (!Settings::instance()->inputDigitGrouping)
            return;
        QPainter painter(viewport());
        painter.setClipRegion(event->region());
        QPointF offset = contentOffset();
        const auto context = getPaintContext();
        for (QTextBlock block = firstVisibleBlock(); block.isValid(); block = block.next()) {
            paintInputDigitSeparators(painter, block, offset, context);
            offset.ry() += blockBoundingRect(block).height();
            if (offset.y() > viewport()->height())
                break;
        }
        return;
    }

    // Paint the text layouts directly so Qt never draws its native cursor.
    // A zero cursor width is insufficient: QTextLayout can still draw a
    // cosmetic hairline at fractional display scales (and bidi cursor marks).
    // Its independent blink and raster inversion then add extra cursor states.
    QPainter painter(viewport());
    painter.setClipRegion(event->region());
    QPointF offset = contentOffset();
    painter.setBrushOrigin(offset);
    const auto context = getPaintContext();
    painter.setPen(context.palette.text().color());
    QRect clip = event->rect();
    const qreal maximumWidth = qMax(qreal(viewport()->width()),
                                    document()->documentLayout()->documentSize().width());

    if (document()->isEmpty() && !placeholderText().isEmpty()
        && !textCursor().hasSelection()
        && textCursor().block().layout()->preeditAreaText().isEmpty()) {
        painter.save();
        painter.setPen(context.palette.placeholderText().color());
        const int margin = int(document()->documentMargin());
        painter.drawText(viewport()->rect().adjusted(margin, margin, 0, 0),
                         Qt::AlignTop | Qt::TextWordWrap, placeholderText());
        painter.restore();
    }

    // Keep full-width selections out of the document's right margin, as in
    // QPlainTextEdit's normal paint path.
    const int rightEdge = int(offset.x() + maximumWidth - document()->documentMargin())
        + cursorWidth();
    clip.setRight(qMin(clip.right(), rightEdge));
    painter.setClipRect(clip, Qt::IntersectClip);

    QTextBlock block = firstVisibleBlock();
    for (; block.isValid(); block = block.next()) {
        const QRectF bounds = blockBoundingRect(block).translated(offset);
        if (block.isVisible() && bounds.bottom() >= clip.top() && bounds.top() <= clip.bottom()) {
            const QBrush background = block.blockFormat().background();
            if (background != Qt::NoBrush) {
                QRectF backgroundRect = bounds;
                backgroundRect.setWidth(maximumWidth);
                painter.fillRect(backgroundRect, background);
            }

            QList<QTextLayout::FormatRange> selections;
            QTextLayout* layout = block.layout();
            for (const auto& selection : context.selections) {
                const int start = selection.cursor.selectionStart() - block.position();
                const int end = selection.cursor.selectionEnd() - block.position();
                QTextLayout::FormatRange range;
                range.format = selection.format;
                if (start < block.length() && end > 0 && end > start) {
                    range.start = start;
                    range.length = end - start;
                } else if (!selection.cursor.hasSelection()
                           && selection.format.boolProperty(QTextFormat::FullWidthSelection)
                           && block.contains(selection.cursor.position())) {
                    const QTextLine line = layout->lineForTextPosition(start);
                    range.start = line.textStart();
                    range.length = line.textLength();
                    if (range.start + range.length == block.length() - 1)
                        ++range.length;
                } else {
                    continue;
                }
                selections.append(range);
            }
            layout->draw(&painter, offset, selections, clip);
            paintInputDigitSeparators(painter, block, offset, context);
        }
        offset.ry() += bounds.height();
        if (offset.y() > viewport()->height()) {
            block = block.next();
            break;
        }
    }
    if (backgroundVisible() && !block.isValid() && offset.y() <= clip.bottom()
        && (centerOnScroll() || verticalScrollBar()->maximum() == verticalScrollBar()->minimum())) {
        painter.fillRect(QRect(QPoint(clip.left(), int(offset.y())), clip.bottomRight()),
                         palette().window());
    }

    const bool paintThemedCursor = shouldPaintThemedCursor();
    const QRect themedCursor = paintThemedCursor ? themedCursorRect() : QRect();
    if (!paintThemedCursor || !m_themedCursorVisible || !themedCursor.isValid())
        return;

    painter.setClipRegion(event->region());
    painter.setPen(Qt::NoPen);
    painter.fillRect(themedCursor, m_themePrimaryColor);
}

void Editor::rehighlight()
{
    StartupDiagnostics::AppearanceScope timing("Refresh editor highlighting and appearance", this);
    if (StartupDiagnostics::isRecording()) {
        const QByteArray theme = m_themePreviewColorScheme
            ? StartupDiagnostics::themeInputs(*m_themePreviewColorScheme)
            : StartupDiagnostics::configuredThemeInputs();
        StartupDiagnostics::observeHighlightInputs(timing, this, theme,
            {m_themeSurfaceColor, m_themeOuterSurfaceColor, m_themePrimaryColor, m_usePrimaryOutline},
            m_evaluator);
    }
    // Qt can emit textChanged while applying styles and highlighting.
    // A theme refresh must not act like an edit or clear a result selection.
    const QSignalBlocker blocker(this);
    if (m_themePreviewColorScheme)
        m_highlighter->setColorScheme(
            ColorScheme::fromJsonObject(m_themePreviewColorScheme->toJsonObject()));
    else
        m_highlighter->updateColorScheme();
    updateMatchedParenthesisColors();
    updateAppearance();
    {
        StartupDiagnostics::AppearanceScope highlightTiming("Highlight editor document", this);
        m_highlighter->rehighlight();
    }
    updateHeightAndEnsureCursorVisible();
}

void Editor::updateAppearance()
{
    StartupDiagnostics::AppearanceScope timing("Refresh editor appearance", this);
    // Style changes must preserve the expression and any result selection.
    const QSignalBlocker blocker(this);
    const QColor themeBackground = m_highlighter->colorForRole(ColorScheme::Background);
    const QColor generatedPrimary = generatePrimaryFromBackground(themeBackground);
    // Editors can rehighlight before MainWindow injects the resolved theme
    // primary. Use the same generated primary fallback here so the editor's
    // default text styling never depends on a color-scheme accent role.
    const QColor primaryColor = m_themePrimaryColor.isValid()
        ? m_themePrimaryColor
        : (generatedPrimary.isValid()
              ? generatedPrimary
              : QApplication::palette().color(QPalette::Text));
    const bool classic = Settings::instance()->editorDisplayStyle == Settings::EditorDisplayClassic;
    const QColor modernColor = m_themeSurfaceColor.isValid()
        ? m_themeSurfaceColor
        : editorFillColorForThemeBackground(themeBackground);
    const QColor outerColor = m_themeOuterSurfaceColor.isValid()
        ? m_themeOuterSurfaceColor
        : (classic ? themeBackground : modernColor);
    const QColor color = modernColor;
    const QString colorName = color.name();
    const QString primaryColorName = primaryColor.name();
    const QString borderColorName = m_usePrimaryOutline
        ? primaryColorName
        : (classic ? modernColor.name() : QStringLiteral("transparent"));
    QPalette pal = palette();
    for (const QPalette::ColorGroup group : {QPalette::Active,
                                             QPalette::Inactive,
                                             QPalette::Disabled}) {
        pal.setColor(group, QPalette::Base, color);
        pal.setColor(group, QPalette::Window, classic ? color : outerColor);
        pal.setColor(group, QPalette::Text, primaryColor);
    }
    StartupDiagnostics::setAppearancePalette(this, pal);
    setAutoFillBackground(false);
    setAttribute(Qt::WA_StyledBackground, true);

    QPalette viewportPalette = viewport()->palette();
    for (const QPalette::ColorGroup group : {QPalette::Active,
                                             QPalette::Inactive,
                                             QPalette::Disabled}) {
        viewportPalette.setColor(group, QPalette::Base, color);
        viewportPalette.setColor(group, QPalette::Window, color);
        viewportPalette.setColor(group, QPalette::Text, primaryColor);
    }
    StartupDiagnostics::setAppearancePalette(viewport(), viewportPalette);
    viewport()->setAutoFillBackground(false);
    viewport()->setAttribute(Qt::WA_StyledBackground, true);
    if (classic) {
        const int separatorWidth = m_usePrimaryOutline
            ? UiConfig::OutlineStrokeWidth : UiConfig::ClassicUnfocusedSeparatorWidth;
        // Keep the text in place when the focus line changes thickness.
        const int topPadding = UiConfig::ClassicEditorVerticalPadding
            + UiConfig::OutlineStrokeWidth - separatorWidth;
        StartupDiagnostics::setAppearanceStyleSheet(this, QStringLiteral(R"(
            QPlainTextEdit {
                background-color: %1;
                color: %2;
                border: 0;
                border-top: %4px solid %3;
                border-radius: 0;
                margin: 0;
                padding: %7px %5px %6px;
            }
        )").arg(colorName, primaryColorName, borderColorName)
           .arg(separatorWidth)
           .arg(EditorLayout::kClassicEditorHorizontalPadding)
           .arg(UiConfig::ClassicEditorVerticalPadding)
           .arg(topPadding));
    } else {
        StartupDiagnostics::setAppearanceStyleSheet(this, QStringLiteral(R"(
            QPlainTextEdit {
                background-color: %1;
                color: %2;
                border: %11px solid %3;
                border-radius: %4px;
                margin: %5px %6px %7px %8px;
                padding: %9px %10px;
            }
        )").arg(colorName,
                primaryColorName,
                borderColorName)
           .arg(EditorLayout::kEditorRadius)
           .arg(EditorLayout::kEditorOuterTop)
           .arg(EditorLayout::kEditorOuterRight)
           .arg(EditorLayout::kEditorOuterBottom)
           .arg(EditorLayout::kEditorOuterLeft)
           .arg(EditorLayout::kEditorVerticalPadding)
           .arg(EditorLayout::kEditorHorizontalPadding)
           .arg(UiConfig::OutlineStrokeWidth));
    }
    StartupDiagnostics::setAppearancePalette(this, pal);
    document()->setDocumentMargin(EditorLayout::kEditorDocumentMargin);
    // Qt parents the right-click menu to the viewport. Keep transparency
    // scoped to the viewport so system menus can paint their own background.
    StartupDiagnostics::setAppearanceStyleSheet(viewport(), QStringLiteral("QWidget#editorViewport { background: transparent; }"));
    StartupDiagnostics::setAppearancePalette(viewport(), viewportPalette);
    clearMask();
}

void Editor::setThemeSurfaceColor(const QColor& color, const QColor& outerColor)
{
    m_themeSurfaceColor = color;
    m_themeOuterSurfaceColor = outerColor;
}

void Editor::updateMatchedParenthesisColors()
{
    const QColor background = m_highlighter->colorForRole(ColorScheme::Parens);
    if (background == m_matchedParenthesisBackgroundColor
        && m_matchedParenthesisForegroundColor.isValid()) {
        return;
    }

    m_matchedParenthesisBackgroundColor = background;
    m_matchedParenthesisForegroundColor = aaForegroundForBackground(background);
}

QTextCharFormat Editor::matchedParenthesisFormat() const
{
    QTextCharFormat format;
    format.setBackground(m_matchedParenthesisBackgroundColor);
    format.setForeground(m_matchedParenthesisForegroundColor);
    return format;
}

void Editor::setThemePrimaryColor(const QColor& color, bool usePrimaryOutline)
{
    // Pane activation runs while typing. Keep unchanged themes from rebuilding
    // the editor's styles and text layout on every character.
    const bool themeChanged = m_themePrimaryColor != color
        || m_usePrimaryOutline != usePrimaryOutline
        // Qt can reset the viewport palette when polishing a parent widget.
        || viewport()->palette().color(QPalette::Base) != palette().color(QPalette::Base);
    m_themePrimaryColor = color;
    m_usePrimaryOutline = usePrimaryOutline;
    if (themeChanged) {
        updateAppearance();
        updateHeightAndEnsureCursorVisible();
    }
    if (shouldPaintThemedCursor())
        showThemedCursorAndRestartBlink();
    else
        hideThemedCursorAndStopBlink();
}

void Editor::setThemePreviewColorScheme(const ColorScheme& scheme)
{
    m_themePreviewColorScheme = std::make_unique<ColorScheme>(ColorScheme::fromJsonObject(scheme.toJsonObject()));
    rehighlight();
}

void Editor::setThemeCompletionColors(const QColor& background,
                                      const QColor& foreground,
                                      const QColor& scrollbarThumb,
                                      const QColor& scrollbarThumbForeground,
                                      const QColor& selectedRow,
                                      const QColor& selectedRowForeground,
                                      const QColor& outline,
                                      int cornerRadius,
                                      const QColor& searchButtonFill,
                                      const QColor& searchButtonCross)
{
    m_completionTheme->backgroundColor = background;
    m_completionTheme->foregroundColor = foreground;
    m_completionTheme->scrollbarThumbColor = scrollbarThumb;
    m_completionTheme->scrollbarThumbForegroundColor = scrollbarThumbForeground;
    m_completionTheme->selectedRowColor = selectedRow;
    m_completionTheme->selectedRowForegroundColor = selectedRowForeground;
    m_completionTheme->outlineColor = outline;
    m_completionTheme->cornerRadius = cornerRadius;
    m_completionTheme->searchButtonFill = searchButtonFill;
    m_completionTheme->searchButtonCross = searchButtonCross;
    m_completion->setThemeColors(background,
                                 foreground,
                                 scrollbarThumb,
                                 scrollbarThumbForeground,
                                 selectedRow,
                                 selectedRowForeground,
                                 outline,
                                 cornerRadius);
    if (m_constantCompletion) {
        m_constantCompletion->setThemeColors(background,
                                             foreground,
                                             scrollbarThumb,
                                             scrollbarThumbForeground,
                                             selectedRow,
                                             selectedRowForeground,
                                             outline,
                                             cornerRadius,
                                             searchButtonFill,
                                             searchButtonCross);
    }
}
