// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/editor.h"

#include "core/mathdsl.h"
#include "core/settings.h"
#include "core/unicodechars.h"
#include "gui/editorutils.h"

#include <QApplication>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QScopeGuard>
#include <QScopedValueRollback>

#include <algorithm>

using EditorUtils::hasOnlyWhitespaceToLeft;
using EditorUtils::isAfterBinarySubtraction;
using EditorUtils::isAnyAdditionOperator;
using EditorUtils::isAnyMultiplicationOperator;
using EditorUtils::isCaretOperatorAlias;
using EditorUtils::isInsideCommentFromQuestionMark;
using EditorUtils::isInsideUnmatchedSquareBracketContext;
using EditorUtils::isValidUnitExponentBase;
using EditorUtils::normalizeExpressionTypedInEditor;
using EditorUtils::normalizeTypedTextForSquareBracketContext;
using EditorUtils::previousNonSpaceChar;
using EditorUtils::previousNonSpaceIndex;
using EditorUtils::textContainsOnlyAdditionAliases;
using EditorUtils::textContainsOnlyCaretOperators;
using EditorUtils::textContainsOnlySubtractionAliases;

void Editor::inputMethodEvent(QInputMethodEvent* event)
{
    if (!Settings::instance()->automaticInputAdjustments) {
        QPlainTextEdit::inputMethodEvent(event);
        return;
    }
    const int replacementPosition = event->replacementLength() > 0
        ? textCursor().position() + event->replacementStart()
        : textCursor().selectionStart();
    if (isInsideCommentFromQuestionMark(text(), replacementPosition)) {
        QPlainTextEdit::inputMethodEvent(event);
        return;
    }

    // Composed input can also rewrite existing text, such as an exponent.
    // Keep that rewrite in the same undo step as the committed characters.
    const bool hasCommittedEdit = !event->commitString().isEmpty() || event->replacementLength() > 0;
    const QScopedValueRollback<bool> inputEdit(m_inputEditInProgress, hasCommittedEdit);
    QTextCursor editCursor = textCursor();
    if (hasCommittedEdit)
        editCursor.beginEditBlock();
    const auto finishEdit = qScopeGuard([&]() {
        if (hasCommittedEdit)
            editCursor.endEditBlock();
    });

    const QString normalizedCommit = normalizeExpressionTypedInEditor(event->commitString());
    const QString normalizedPreedit = normalizeExpressionTypedInEditor(event->preeditString());
    const int cursorPosition = textCursor().position();
    const bool squareBracketContext = isInsideUnmatchedSquareBracketContext(
        text(),
        cursorPosition);
    const QChar prev = previousNonSpaceChar(text(), cursorPosition);
    const bool autoAnsEnabled = Settings::instance()->autoAns;
    const bool atExpressionStart =
        !textCursor().hasSelection()
        && hasOnlyWhitespaceToLeft(text(), cursorPosition);

    if (atExpressionStart) {
        // Mirror keyPressEvent start-of-expression filtering for IME/dead-key
        // commits and preedit text; otherwise composed symbols can still appear.
        if (!normalizedCommit.isEmpty()) {
            const bool allAllowed = std::all_of(
                normalizedCommit.cbegin(),
                normalizedCommit.cend(),
                [autoAnsEnabled](const QChar& ch) {
                    return EditorUtils::isAllowedLeadingCharAtExpressionStart(ch, autoAnsEnabled);
                });
            if (!allAllowed) {
                event->accept();
                return;
            }
        }
        if (normalizedCommit.isEmpty() && !normalizedPreedit.isEmpty()) {
            const bool allAllowedPreedit = std::all_of(
                normalizedPreedit.cbegin(),
                normalizedPreedit.cend(),
                [autoAnsEnabled](const QChar& ch) {
                    return EditorUtils::isAllowedLeadingCharAtExpressionStart(ch, autoAnsEnabled);
                });
            if (!allAllowedPreedit) {
                QInputMethodEvent clearEvent;
                QPlainTextEdit::inputMethodEvent(&clearEvent);
                event->accept();
                return;
            }
        }
    }

    if (event->commitString().isEmpty()
        && textContainsOnlyCaretOperators(normalizedPreedit)) {
        if (isCaretOperatorAlias(prev)) {
            // Block dead-key/preedit caret echoes after an existing caret.
            // Send an empty IME update so any pending preedit is cleared.
            QInputMethodEvent clearEvent;
            QPlainTextEdit::inputMethodEvent(&clearEvent);
            event->accept();
            return;
        }
        // On layouts that use dead-caret preedit (e.g. PT), remember this
        // so the next committed digit/minus can be converted to superscript
        // even if preedit is not carried over to the commit event.
        if (squareBracketContext) {
            const bool validExponentBase =
                prev.isLetterOrNumber()
                || prev == MathDsl::GroupEnd
                || prev == MathDsl::UnitEnd;
            m_pendingDeadCaretPreedit = validExponentBase;
        } else {
            m_pendingDeadCaretPreedit = true;
        }
        event->accept();
        return;
    }

    if (textContainsOnlyCaretOperators(normalizedCommit)) {
        if (squareBracketContext && !isValidUnitExponentBase(prev)) {
            event->accept();
            return;
        }
        const bool prevIsBlockingOperator =
            isAnyAdditionOperator(prev)
            || MathDsl::isSubtractionOperatorAlias(prev)
            || MathDsl::isDivisionOperatorAlias(prev)
            || isAnyMultiplicationOperator(prev);
        if (prevIsBlockingOperator) {
            event->accept();
            return;
        }
        if (isCaretOperatorAlias(prev)
            || MathDsl::isSuperscriptPowerChar(prev)) {
            event->accept();
            return;
        }
    }

    if (normalizedCommit.size() == 1
        && !textCursor().hasSelection()
        && !(QApplication::keyboardModifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
        const QChar typed = normalizedCommit.at(0);
        const bool isTypedDigit = typed.isDigit();
        const bool isTypedMinus = MathDsl::isSubtractionOperatorAlias(typed)
                                  || typed == MathDsl::PowNeg;
        if (isTypedDigit || isTypedMinus) {
            const int cursorPos = textCursor().position();
            const int prevIndex = previousNonSpaceIndex(text(), cursorPos);
            const QChar prevChar = prevIndex >= 0 ? text().at(prevIndex) : QChar();
            const int baseIndex = previousNonSpaceIndex(text(), prevIndex);
            const QChar baseBeforeCaret = baseIndex >= 0 ? text().at(baseIndex) : QChar();
            const bool preeditCarriesCaret = textContainsOnlyCaretOperators(normalizedPreedit);
            const bool afterCaretRaw = isCaretOperatorAlias(prevChar);
            const bool afterCaretFromIme = preeditCarriesCaret || m_pendingDeadCaretPreedit;
            const bool afterCaret = afterCaretRaw || afterCaretFromIme;
            const bool continuingSuperscript =
                prevChar == MathDsl::PowNeg
                || MathDsl::isSuperscriptDigit(prevChar);
            const bool chainedAfterSuperscriptBase =
                afterCaretRaw && MathDsl::isSuperscriptPowerChar(baseBeforeCaret);

            if (squareBracketContext && afterCaretFromIme && !afterCaretRaw) {
                const bool validExponentBase =
                    prevChar.isLetterOrNumber()
                    || prevChar == MathDsl::GroupEnd
                    || prevChar == MathDsl::UnitEnd;
                if (!validExponentBase) {
                    event->accept();
                    return;
                }
            }

            const bool invalidSuperscriptMinus =
                isTypedMinus
                && (!afterCaret || chainedAfterSuperscriptBase || continuingSuperscript);

            if ((afterCaret || continuingSuperscript) && invalidSuperscriptMinus) {
                // Do not let raw IME minus/superscript-minus commit leak through
                // while inside an existing superscript exponent chain.
                event->accept();
                return;
            }

            if ((afterCaret || continuingSuperscript) && !invalidSuperscriptMinus) {
                const QChar superscript = isTypedDigit
                    ? MathDsl::asciiDigitToSuperscript(typed)
                    : MathDsl::PowNeg;
                if (!superscript.isNull()) {
                    QTextCursor cursor = textCursor();
                    if (isCaretOperatorAlias(prevChar)) {
                        cursor.setPosition(prevIndex);
                        cursor.setPosition(prevIndex + 1, QTextCursor::KeepAnchor);
                        cursor.insertText(QString(superscript));
                    } else {
                        cursor.insertText(QString(superscript));
                    }
                    setTextCursor(cursor);
                    m_pendingDeadCaretPreedit = false;
                    event->accept();
                    return;
                }
            }
        }
    }
    if (!normalizedCommit.isEmpty())
        m_pendingDeadCaretPreedit = false;

    if (textContainsOnlyAdditionAliases(normalizedCommit)) {
        if (squareBracketContext) {
            event->accept();
            return;
        }

        const bool prevIsBlockingOperator =
            isAnyAdditionOperator(prev)
            || MathDsl::isSubtractionOperatorAlias(prev)
            || MathDsl::isDivisionOperatorAlias(prev)
            || isAnyMultiplicationOperator(prev)
            || prev == MathDsl::PowOp;

        if (prevIsBlockingOperator) {
            event->accept();
            return;
        }

        const QString singlePlusAdjusted =
            EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
                text(),
                cursorPosition,
                QString(MathDsl::AddOp));
        if (singlePlusAdjusted.isEmpty()) {
            event->accept();
            return;
        }

        QInputMethodEvent normalizedEvent(event->preeditString(), event->attributes());
        normalizedEvent.setCommitString(singlePlusAdjusted,
                                        event->replacementStart(),
                                        event->replacementLength());
        QPlainTextEdit::inputMethodEvent(&normalizedEvent);
        return;
    }

    if (normalizedCommit.size() == 1
        && MathDsl::isSubtractionOperatorAlias(normalizedCommit.at(0))
        && !squareBracketContext) {
        if (!Settings::instance()->autoAns
            && textContainsOnlySubtractionAliases(text())) {
            event->accept();
            return;
        }
        const bool prevIsBlockingOperator =
            (MathDsl::isSubtractionOperatorAlias(prev)
             && !isAfterBinarySubtraction(text(), cursorPosition))
            || prev == MathDsl::PowOp;
        if (prevIsBlockingOperator) {
            event->accept();
            return;
        }
    }

    if (squareBracketContext && !normalizedCommit.isEmpty()) {
        const QString adjusted = normalizeTypedTextForSquareBracketContext(
            text(),
            cursorPosition,
            normalizedCommit);
        if (adjusted.isEmpty()) {
            event->accept();
            return;
        }
        if (adjusted != event->commitString()) {
            QInputMethodEvent normalizedEvent(event->preeditString(), event->attributes());
            normalizedEvent.setCommitString(adjusted,
                                            event->replacementStart(),
                                            event->replacementLength());
            QPlainTextEdit::inputMethodEvent(&normalizedEvent);
            return;
        }
    }

    if (normalizedCommit == event->commitString()) {
        QPlainTextEdit::inputMethodEvent(event);
        return;
    }

    QInputMethodEvent normalizedEvent(event->preeditString(), event->attributes());
    normalizedEvent.setCommitString(normalizedCommit, event->replacementStart(), event->replacementLength());
    QPlainTextEdit::inputMethodEvent(&normalizedEvent);
}

void Editor::refreshInputMode()
{
    // A dead caret from the previous mode must not affect the next edit.
    m_pendingDeadCaretPreedit = false;
    rehighlight();
}

void Editor::handleDeadCircumflex(QKeyEvent* event, bool squareBracketContext)
{
    const int cursorPosition = textCursor().position();
    // PT and similar layouts emit a dead-circumflex key before commit.
    // Consume it when a caret is already on the left to avoid a second
    // pending caret from composition.
    const QChar prev = previousNonSpaceChar(text(), cursorPosition);
    if (squareBracketContext && !isValidUnitExponentBase(prev)) {
        event->accept();
        return;
    }
    if (isCaretOperatorAlias(prev)) {
        event->accept();
        return;
    }
    const bool prevIsBlockingOperator =
        isAnyAdditionOperator(prev)
        || MathDsl::isSubtractionOperatorAlias(prev)
        || MathDsl::isDivisionOperatorAlias(prev)
        || isAnyMultiplicationOperator(prev);
    if (prevIsBlockingOperator) {
        event->accept();
        return;
    }
    insert(QStringLiteral("^"));
    event->accept();
}
