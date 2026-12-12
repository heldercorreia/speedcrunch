// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/editor/editorhistory.h"

#include "core/evaluator/evaluator.h"
#include "base/mathdsl.h"
#include "core/session/session.h"
#include "core/settings/settings.h"
#include "base/unicodechars.h"
#include "gui/editor/editor.h"

static void moveCursorToEnd(Editor* editor)
{
    QTextCursor cursor = editor->textCursor();
    cursor.movePosition(QTextCursor::EndOfBlock);
    editor->setTextCursor(cursor);
}

QString Editor::historyExpressionForInput(const QString& text)
{
    if (Settings::instance()->automaticInputAdjustments)
        return text;

    // Older entries can contain adjustments made before the option was disabled.
    const int commentPos = text.indexOf(MathDsl::CommentSep);
    const QString expression = Evaluator::expandSuperscriptPowers(
        commentPos >= 0 ? text.left(commentPos) : text);
    QString raw;
    raw.reserve(expression.size());
    for (QChar ch : expression) {
        if (MathDsl::isMultiplicationOperator(ch) || MathDsl::isMultiplicationOperatorAlias(ch))
            raw += MathDsl::MulOpAl1;
        else if (MathDsl::isDivisionOperatorAlias(ch) || ch == UnicodeChars::BigSolidus)
            raw += MathDsl::DivOp;
        else if (MathDsl::isSubtractionOperatorAlias(ch))
            raw += MathDsl::SubOpAl1;
        else if (ch == MathDsl::TransOp)
            raw += QStringLiteral("->");
        else
            raw += ch;
    }
    return commentPos >= 0 ? raw + text.mid(commentPos) : raw;
}

void Editor::clearHistory()
{
    m_historyNavigation->entryCount = 0;
    resetHistoryNavigation();
}

void Editor::historyBack()
{
    const int count = qMin(m_historyNavigation->entryCount, m_session->historySize());
    if (count == 0)
        return;
    m_historyNavigation->position = qMin(m_historyNavigation->position, count);
    if (!m_historyNavigation->position)
        return;

    m_shouldBlockAutoCompletionOnce = true;
    if (m_historyNavigation->position == count)
        m_historyNavigation->draft = toPlainText();
    --m_historyNavigation->position;
    setText(historyExpressionForInput(m_session->peekHistoryEntry(m_historyNavigation->position).expr()));
    moveCursorToEnd(this);
    ensureCursorVisible();
}

void Editor::historyForward()
{
    const int count = qMin(m_historyNavigation->entryCount, m_session->historySize());
    if (count == 0)
        return;
    m_historyNavigation->position = qMin(m_historyNavigation->position, count);
    if (m_historyNavigation->position == count)
        return;

    m_shouldBlockAutoCompletionOnce = true;
    m_historyNavigation->position++;
    if (m_historyNavigation->position == count)
        setText(m_historyNavigation->draft);
    else
        setText(historyExpressionForInput(m_session->peekHistoryEntry(m_historyNavigation->position).expr()));
    moveCursorToEnd(this);
    ensureCursorVisible();
}

void Editor::updateHistory()
{
    // New results can change variables, so slow previews get another try.
    clearLivePreviewTimeout();
    m_historyNavigation->entryCount = m_session->historySize();
    resetHistoryNavigation();
}

void Editor::resetHistoryNavigation()
{
    m_historyNavigation->position = m_historyNavigation->entryCount;
}
