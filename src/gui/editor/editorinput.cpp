// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/editor/editor.h"

#include "core/evaluator/evaluator.h"
#include "base/mathdsl.h"
#include "base/multiplicationsign.h"
#include "base/regexpatterns.h"
#include "core/settings/settings.h"
#include "base/unicodechars.h"
#include "gui/editor/editorcompletion.h"
#include "gui/editor/editorutils.h"
#include "gui/display/displayformatutils.h"

#include <QApplication>
#include <QKeyEvent>
#include <QMimeData>
#include <QScopeGuard>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QTextBlock>
#include <QTimer>

#include <algorithm>

using EditorUtils::acceptsUnaryMinusAfter;
using EditorUtils::groupedTokenLengthAfter;
using EditorUtils::groupedTokenLengthBefore;
using EditorUtils::groupedTokenStartAround;
using EditorUtils::hasAnyNonWhitespace;
using EditorUtils::hasOnlySpacesToRight;
using EditorUtils::hasOnlyWhitespaceToLeft;
using EditorUtils::isAfterBinarySubtraction;
using EditorUtils::isAfterGroupedSpacedOperator;
using EditorUtils::isAnyAdditionOperator;
using EditorUtils::isAnyMultiplicationOperator;
using EditorUtils::isBeforeGroupedSpacedOperator;
using EditorUtils::isBlockingBinaryOperator;
using EditorUtils::isCaretOperatorAlias;
using EditorUtils::isCurrencySymbolChar;
using EditorUtils::isCurrentUnitContextEmptyOrOnlySpaces;
using EditorUtils::isExponentTailBeforeIndex;
using EditorUtils::isInsideCommentFromQuestionMark;
using EditorUtils::isInsideUnmatchedSquareBracketContext;
using EditorUtils::isRightOfOpeningSquareBracketWithOnlySpaces;
using EditorUtils::isTypedMultiplicationCharacter;
using EditorUtils::isValidUnitExponentBase;
using EditorUtils::normalizeExpressionTypedInEditor;
using EditorUtils::normalizeTypedTextForSquareBracketContext;
using EditorUtils::previousNonSpaceChar;
using EditorUtils::previousNonSpaceIndex;
using EditorUtils::renderUnitAsciiExponentsAsSuperscripts;
using EditorUtils::textContainsOnlyAdditionAliases;
using EditorUtils::textContainsOnlyCaretOperators;
using EditorUtils::textContainsOnlyDivisionAliases;
using EditorUtils::textContainsOnlySubtractionAliases;
using EditorUtils::wrappedShiftLeftToken;
using EditorUtils::wrappedShiftRightToken;

static bool isAnyOperatorKey(int key)
{
    return key == Qt::Key_Plus
           || key == Qt::Key_Minus
           || key == Qt::Key_Asterisk
           || key == Qt::Key_Slash
           || key == Qt::Key_division
           || key == Qt::Key_Percent
           || key == Qt::Key_AsciiCircum
           || key == Qt::Key_Ampersand
           || key == Qt::Key_Bar
           || key == Qt::Key_Equal
           || key == Qt::Key_Less
           || key == Qt::Key_Greater;
}

static QChar normalizedTypedCharFromEvent(const QKeyEvent* event, const QString& normalizedEventText)
{
    // Editing keys can carry text (e.g. Backspace's U+0008), but must not
    // enter the character-insertion rules. Unknown keys may carry symbols
    // from keyboard layouts, so keep accepting their printable payloads.
    if ((event->key() >= Qt::Key_Escape && event->key() != Qt::Key_unknown)
        || (!event->text().isEmpty() && !event->text().at(0).isPrint())) {
        return QChar();
    }

    if (normalizedEventText.size() == 1)
        return normalizedEventText.at(0);

    if (event->text().size() == 1) {
        const QChar raw = event->text().at(0);
        if (MathDsl::isAdditionOperatorAlias(raw))
            return MathDsl::AddOp;
        if (MathDsl::isSubtractionOperatorAlias(raw))
            return MathDsl::SubOp;
        if (MathDsl::isDivisionOperatorAlias(raw))
            return MathDsl::DivOp;
        if (MathDsl::isMultiplicationOperatorAlias(raw, true))
            return raw == MathDsl::MulDotOp ? MathDsl::MulDotOp : MathDsl::MulCrossOp;
        return raw;
    }

    switch (event->key()) {
    case Qt::Key_Plus: return MathDsl::AddOp;
    case Qt::Key_Equal: return MathDsl::Equals;
    case Qt::Key_Minus: return MathDsl::SubOp;
    case Qt::Key_Slash: return MathDsl::DivOp;
    case Qt::Key_Asterisk: return MathDsl::MulCrossOp;
    case Qt::Key_AsciiCircum: return MathDsl::PowOp;
    case Qt::Key_ParenLeft: return MathDsl::GroupStart;
    default: return QChar();
    }
}

static bool isDeadKey(int key)
{
    return key >= Qt::Key_Dead_Grave && key <= Qt::Key_Dead_Small_Schwa;
}

static void replacePreviousOperatorAtCursorWithCaret(Editor* editor)
{
    QTextCursor cursor = editor->textCursor();
    const QString text = editor->text();
    const int pos = cursor.position();
    if (pos <= 0)
        return;

    int signPos = pos - 1;
    while (signPos >= 0 && text.at(signPos).isSpace())
        --signPos;
    if (signPos < 0 || !isAnyMultiplicationOperator(text.at(signPos)))
        return;

    int start = signPos;
    int end = signPos + 1;

    if (signPos > 0 && text.at(signPos - 1).isSpace())
        start = signPos - 1;
    if (signPos + 1 < pos && text.at(signPos + 1).isSpace())
        end = signPos + 2;

    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();
    cursor.insertText(QString::fromUtf8("^"));
    editor->setTextCursor(cursor);
}

static void replacePreviousSubtractionAtCursorWithUnitConversion(Editor* editor)
{
    QTextCursor cursor = editor->textCursor();
    const QString text = editor->text();
    const int pos = cursor.position();
    if (pos <= 0)
        return;

    int signPos = pos - 1;
    while (signPos >= 0 && text.at(signPos).isSpace())
        --signPos;
    if (signPos < 0 || !MathDsl::isSubtractionOperatorAlias(text.at(signPos)))
        return;

    int start = signPos;
    int end = signPos + 1;

    if (signPos > 0 && text.at(signPos - 1).isSpace())
        start = signPos - 1;
    if (signPos + 1 < pos && text.at(signPos + 1).isSpace())
        end = signPos + 2;

    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();
    cursor.insertText(MathDsl::buildWrappedToken(MathDsl::TransOp, MathDsl::SubWrapSp));
    editor->setTextCursor(cursor);
}

static void insertUnitConversionAtCursor(Editor* editor)
{
    QTextCursor cursor = editor->textCursor();
    const int start = cursor.position();
    QString insertion = MathDsl::buildWrappedToken(MathDsl::TransOp, MathDsl::SubWrapSp);
    if (start > 0 && editor->text().at(start - 1).isSpace() && insertion.at(0).isSpace())
        insertion.remove(0, 1);
    cursor.insertText(insertion);
    editor->setTextCursor(cursor);
}

static bool rewriteTrailingAsciiUnitExponentToSuperscript(Editor* editor, const QString& suffix)
{
    auto cursor = editor->textCursor();
    const auto edit = EditorUtils::trailingAsciiUnitExponentEdit(editor->text(), cursor.position(), suffix);
    if (!edit)
        return false;
    cursor.setPosition(edit->start);
    cursor.setPosition(edit->end, QTextCursor::KeepAnchor);
    cursor.insertText(edit->text);
    editor->setTextCursor(cursor);
    return true;
}

static bool appendSuffixAfterTrailingSuperscriptExponent(Editor* editor,
                                                         const QString& suffix,
                                                         const QString& numericBaseSuffix = QString())
{
    QTextCursor cursor = editor->textCursor();
    const QString current = editor->text();
    const int cursorPos = cursor.position();
    const auto exponent = EditorUtils::trailingSuperscriptExponent(current, cursorPos);
    if (!exponent)
        return false;

    const int insertPos = exponent->end + 1;
    cursor.setPosition(insertPos);
    // Keep numeric-exponent products visually distinct: use the caller-provided
    // numeric suffix (typically " × ") when the exponent base is numeric.
    const QString chosenSuffix = (!numericBaseSuffix.isEmpty() && exponent->base.isDigit())
        ? numericBaseSuffix
        : suffix;
    cursor.insertText(chosenSuffix);
    editor->setTextCursor(cursor);
    return true;
}

static bool rewriteTrailingSuperscriptExponentToParenthesizedAscii(Editor* editor, const QString& suffix)
{
    QTextCursor cursor = editor->textCursor();
    const auto edit = EditorUtils::decimalPowerEdit(editor->text(), cursor.position(), suffix);
    if (!edit)
        return false;
    cursor.setPosition(edit->start);
    cursor.setPosition(edit->end, QTextCursor::KeepAnchor);
    cursor.insertText(edit->text);
    cursor.setPosition(edit->start + edit->text.size() - 1);
    editor->setTextCursor(cursor);
    return true;
}

void Editor::insert(const QString& text)
{
    // Inserted fragments may belong to an existing comment even without a '?'.
    // Use the start of a selection, since the selected delimiter may be removed.
    if (!Settings::instance()->automaticInputAdjustments
        || isInsideCommentFromQuestionMark(this->text(), textCursor().selectionStart())) {
        insertPlainText(text);
        updateHeightAndEnsureCursorVisible();
        return;
    }

    QString normalized = normalizeExpressionTypedInEditor(text);
    const QString normalizedTrimmed = normalized.trimmed();
    const int pos = textCursor().position();
    const QString surroundingText = this->text();
    const bool squareBracketContext = isInsideUnmatchedSquareBracketContext(
        surroundingText,
        pos);

    if (squareBracketContext) {
        normalized = normalizeTypedTextForSquareBracketContext(
            surroundingText,
            pos,
            normalized);
        if (normalized.isEmpty())
            return;
    }

    // Reject repeated exponent operators when the nearest left non-space is
    // already a caret operator, regardless of how caret is encoded.
    if (textContainsOnlyCaretOperators(normalized)
        || textContainsOnlyCaretOperators(normalizedTrimmed)) {
        const QChar prev = previousNonSpaceChar(this->text(), pos);
        if (isCaretOperatorAlias(prev))
            return;
    }

    if (textContainsOnlyAdditionAliases(normalized)
        || textContainsOnlyAdditionAliases(normalizedTrimmed)) {
        const QChar prev = previousNonSpaceChar(this->text(), pos);
        const bool prevIsBlockingOperator =
            isAnyAdditionOperator(prev)
            || MathDsl::isSubtractionOperatorAlias(prev)
            || MathDsl::isDivisionOperatorAlias(prev)
            || isAnyMultiplicationOperator(prev)
            || prev == MathDsl::PowOp;
        if (prevIsBlockingOperator)
            return;

        normalized = EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            this->text(),
            pos,
            QString(MathDsl::AddOp));
    }

    insertPlainText(normalized);
    updateHeightAndEnsureCursorVisible();
}

void Editor::insertFromMimeData(const QMimeData* source)
{
    if (!source->text().contains(RegExpPatterns::lineBreak())
        && isInsideCommentFromQuestionMark(text(), textCursor().selectionStart())) {
        insert(source->text());
        return;
    }

    const QStringList expressions = EditorUtils::parsePastedExpressionsWithoutNormalization(source->text());

    if (expressions.isEmpty())
        return;

    if (expressions.size() == 1) {
        // Insert text manually to make sure expression does not contain new line characters
        insert(expressions.at(0));
        return;
    }
    emit bulkEvaluationStarted();
    for (int i = 0; i < expressions.size(); ++i) {
        insert(expressions.at(i));
        evaluate();
    }
    emit bulkEvaluationFinished();
}

void Editor::doBackspace()
{
    QTextCursor cursor = textCursor();

    const int groupedLength = Settings::instance()->automaticInputAdjustments && !cursor.hasSelection()
        ? groupedTokenLengthBefore(toPlainText(), cursor.position())
        : 0;
    if (groupedLength > 0) {
        cursor.setPosition(cursor.position() - groupedLength, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
        setTextCursor(cursor);
        return;
    }

    cursor.deletePreviousChar();
    setTextCursor(cursor);
}

void Editor::doDelete()
{
    QTextCursor cursor = textCursor();

    const int groupedLength = Settings::instance()->automaticInputAdjustments && !cursor.hasSelection()
        ? groupedTokenLengthAfter(toPlainText(), cursor.position())
        : 0;
    if (groupedLength > 0) {
        cursor.setPosition(cursor.position() + groupedLength, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
        setTextCursor(cursor);
        return;
    }

    cursor.deleteChar();
    setTextCursor(cursor);
}

void Editor::wrapSelection()
{
    auto cursor = textCursor();
    if (cursor.hasSelection()) {
        const int selectionStart = cursor.selectionStart();
        const int selectionEnd = cursor.selectionEnd();
        cursor.setPosition(selectionStart);
        cursor.insertText(QString(MathDsl::GroupStart));
        cursor.setPosition(selectionEnd + 1);
        cursor.insertText(QString(MathDsl::GroupEnd));
    } else {
        cursor.movePosition(QTextCursor::Start);
        cursor.insertText(QString(MathDsl::GroupStart));
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(QString(MathDsl::GroupEnd));
    }
    setTextCursor(cursor);
}

static bool unwrapUnitBrackets(QTextCursor& cursor, QStringView text)
{
    const int start = cursor.selectionStart();
    const int end = cursor.selectionEnd();
    const bool selected = cursor.hasSelection();
    if (selected && (text.at(start) != MathDsl::UnitStart || text.at(end - 1) != MathDsl::UnitEnd))
        return false;

    // The first closing bracket that matches the cursor is the innermost
    // pair. Between adjacent pairs, this also picks the pair on the left.
    QList<int> openings;
    const int limit = selected ? end : text.size();
    for (int i = selected ? start : 0; i < limit; ++i) {
        const QChar ch = text.at(i);
        if (ch == MathDsl::UnitStart) {
            openings.append(i);
            continue;
        }
        if (ch != MathDsl::UnitEnd || openings.isEmpty())
            continue;

        const int opening = openings.takeLast();
        const bool matches = selected ? opening == start && i + 1 == end
                                      : opening <= start && start <= i + 1;
        if (!matches)
            continue;

        const int position = qBound(opening, end - 1, i - 1);
        cursor.beginEditBlock();
        cursor.setPosition(i);
        cursor.deleteChar();
        cursor.setPosition(opening);
        cursor.deleteChar();
        cursor.setPosition(position);
        cursor.endEditBlock();
        return true;
    }
    return false;
}

void Editor::toggleUnitBrackets()
{
    if (isReadOnly())
        return;

    QTextCursor cursor = textCursor();
    const QString expression = toPlainText();
    if (unwrapUnitBrackets(cursor, expression)) {
        setTextCursor(cursor);
        return;
    }

    bool keepCursorBefore = false;
    bool replaceVariablePrefix = false;
    if (!cursor.hasSelection()) {
        const int position = cursor.position();
        const Tokens tokens = m_evaluator->scan(expression);
        for (const Token& token : tokens) {
            if (token.pos() > position)
                break;

            const QString spelling = token.text();
            const bool isConversionWord = token.asOperator() == Token::UnitConversion
                && spelling.compare(MathDsl::TransOpAl1, Qt::CaseInsensitive) == 0;
            if (!token.isIdentifier() && !token.isExplicitVariable() && !isConversionWord)
                continue;

            // Token ranges include leading spaces. Use only the written name.
            const int end = token.pos() + token.size();
            const int start = end - spelling.size();
            if (position < start || position > end)
                continue;

            cursor.setPosition(start);
            cursor.setPosition(end, QTextCursor::KeepAnchor);
            keepCursorBefore = position == start;
            replaceVariablePrefix = token.isExplicitVariable();
            break;
        }
    }
    if (!cursor.hasSelection())
        return;

    const int start = cursor.selectionStart();
    QString symbol = cursor.selectedText();
    if (replaceVariablePrefix)
        symbol.remove(0, 1);
    cursor.insertText(MathDsl::UnitStart + symbol + MathDsl::UnitEnd);
    if (keepCursorBefore)
        cursor.setPosition(start);
    setTextCursor(cursor);
}

// Ignores keys that cannot start an expression or a unit.
bool Editor::rejectTypedKey(const TypedKey& typed)
{
    QKeyEvent* const event = typed.event;
    const int key = typed.key;
    const int cursorPosition = typed.cursorPosition;
    const bool squareBracketContext = typed.squareBracketContext;
    const QString& normalizedEventText = typed.normalizedText;
    const bool hasPrintableTextPayload = typed.printable;

    const bool emptyOrOnlySpacesUnitContext = squareBracketContext
        && isCurrentUnitContextEmptyOrOnlySpaces(text(), cursorPosition);

    if (squareBracketContext
        && isDeadKey(key)
        && key != Qt::Key_Dead_Circumflex
        && key != Qt::Key_Dead_Acute
        && key != Qt::Key_Dead_Diaeresis) {
        event->accept();
        return true;
    }

    const auto isOperatorLikeSingleCharInput = [](const QString& input) {
        if (input.size() != 1)
            return false;
        const QChar ch = input.at(0);
        return EditorUtils::isAnyOperator(ch)
               || MathDsl::isAdditionOperatorAlias(ch)
               || MathDsl::isSubtractionOperatorAlias(ch)
               || MathDsl::isDivisionOperatorAlias(ch)
               || MathDsl::isMultiplicationOperatorAlias(ch, true);
    };

    if (emptyOrOnlySpacesUnitContext
        && !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        && (key == Qt::Key_Space
            || isAnyOperatorKey(key)
            || isOperatorLikeSingleCharInput(event->text())
            || isOperatorLikeSingleCharInput(normalizedEventText))) {
        event->accept();
        return true;
    }

    if (!textCursor().hasSelection()
        && (hasPrintableTextPayload || isDeadKey(key))
        && hasOnlyWhitespaceToLeft(text(), cursorPosition)) {
        const bool autoAnsEnabledForStart = Settings::instance()->autoAns;
        // When "Auto-insert ans..." is off, treat expression start as a strict
        // allowlist gate. This blocks layout-specific AltGr/dead-key symbols
        // from bypassing leading-operator restrictions.
        //
        // When it is on, apply the same gate but allow +/*//^ starters too so
        // main-window auto-ans rewrite can still trigger.
        const QString typedCandidate =
            !normalizedEventText.isEmpty() ? normalizedEventText : event->text();
        if (!typedCandidate.isEmpty()) {
            const bool allAllowed = std::all_of(
                typedCandidate.cbegin(),
                typedCandidate.cend(),
                [autoAnsEnabledForStart](const QChar& ch) {
                    return ch.isSpace()
                           || ch == MathDsl::DotSep
                           || ch == MathDsl::CommaSep
                           || EditorUtils::isAllowedLeadingCharAtExpressionStart(ch, autoAnsEnabledForStart);
                });
            if (!allAllowed) {
                event->accept();
                return true;
            }
        } else if (isDeadKey(key)
                   && key != Qt::Key_Dead_Tilde
                   && (key != Qt::Key_Dead_Circumflex || !autoAnsEnabledForStart)) {
            event->accept();
            return true;
        }
    }
    return false;
}

// Continues or starts an exponent in superscript digits.
bool Editor::typeSuperscriptExponent(const TypedKey& typed)
{
    QKeyEvent* const event = typed.event;
    const QString& normalizedEventText = typed.normalizedText;

    if ((event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        || textCursor().hasSelection()
        || normalizedEventText.size() != 1) {
        return false;
    }

    QTextCursor cursor = textCursor();
    const auto edit = EditorUtils::superscriptPowerEdit(text(), cursor.position(),
                                                        normalizedEventText.at(0));
    if (!edit)
        return false;
    cursor.setPosition(edit->start);
    cursor.setPosition(edit->end, QTextCursor::KeepAnchor);
    cursor.insertText(edit->text);
    setTextCursor(cursor);
    event->accept();
    return true;
}

bool Editor::typeTilde(const TypedKey& typed)
{
    QKeyEvent* const event = typed.event;
    const int key = typed.key;
    const int cursorPosition = typed.cursorPosition;
    const bool squareBracketContext = typed.squareBracketContext;
    const QString& normalizedEventText = typed.normalizedText;

    const bool isTypedTilde =
        key == Qt::Key_Dead_Tilde
        || key == Qt::Key_AsciiTilde
        || event->text() == QLatin1String("~")
        || normalizedEventText == QLatin1String("~");
    if (isTypedTilde) {
        if (squareBracketContext) {
            event->accept();
            return true;
        }

        const QChar prev = previousNonSpaceChar(text(), cursorPosition);
        const bool prevAllowsUnaryTilde =
            prev.isNull()
            || prev == MathDsl::GroupStart
            || prev == MathDsl::UnitStart
            || isAnyAdditionOperator(prev)
            || MathDsl::isSubtractionOperatorAlias(prev)
            || MathDsl::isDivisionOperatorAlias(prev)
            || isAnyMultiplicationOperator(prev)
            || isCaretOperatorAlias(prev);
        if (prevAllowsUnaryTilde) {
            insert(QStringLiteral("~"));
        }
        event->accept();
        return true;
    }
    return false;
}

// Handles the plus signs that have their own rules. typePlusOrEquals()
// inserts the others.
bool Editor::typePlus(const TypedKey& typed)
{
    QKeyEvent* const event = typed.event;
    const int cursorPosition = typed.cursorPosition;
    const bool squareBracketContext = typed.squareBracketContext;
    const QString& normalizedEventText = typed.normalizedText;
    const bool isTypedPlus = typed.plus;

    if (textContainsOnlyAdditionAliases(event->text())
        || textContainsOnlyAdditionAliases(normalizedEventText)) {
        if (squareBracketContext) {
            event->accept();
            return true;
        }

        const QChar prev = previousNonSpaceChar(text(), cursorPosition);
        const bool prevIsBlockingOperator =
            isAnyAdditionOperator(prev)
            || MathDsl::isSubtractionOperatorAlias(prev)
            || MathDsl::isDivisionOperatorAlias(prev)
            || isAnyMultiplicationOperator(prev)
            || prev == MathDsl::PowOp;
        if (prevIsBlockingOperator) {
            event->accept();
            return true;
        }

        const QString singlePlusAdjusted =
            EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
                text(),
                textCursor().position(),
                QString(MathDsl::AddOp));
        if (!singlePlusAdjusted.isEmpty())
            insert(singlePlusAdjusted);
        event->accept();
        return true;
    }

    if (isTypedPlus) {
        if (squareBracketContext) {
            event->accept();
            return true;
        }

        const QChar prev = previousNonSpaceChar(text(), cursorPosition);
        if (isAnyAdditionOperator(prev)
            || MathDsl::isSubtractionOperatorAlias(prev)
            || MathDsl::isDivisionOperatorAlias(prev)
            || isAnyMultiplicationOperator(prev)
            || prev == MathDsl::PowOp) {
            event->accept();
            return true;
        }
    }
    return false;
}

// Ignores a power sign where it has no base.
bool Editor::typeCaret(const TypedKey& typed)
{
    QKeyEvent* const event = typed.event;
    const int key = typed.key;
    const int cursorPosition = typed.cursorPosition;
    const bool squareBracketContext = typed.squareBracketContext;
    const QString& normalizedEventText = typed.normalizedText;

    const bool isTypedCaret =
        key == Qt::Key_AsciiCircum
        || textContainsOnlyCaretOperators(event->text())
        || textContainsOnlyCaretOperators(normalizedEventText);
    if (isTypedCaret) {
        const QChar prev = previousNonSpaceChar(text(), cursorPosition);
        if (squareBracketContext && !isValidUnitExponentBase(prev)) {
            event->accept();
            return true;
        }
        const bool prevIsBlockingOperator =
            isAnyAdditionOperator(prev)
            || MathDsl::isSubtractionOperatorAlias(prev)
            || MathDsl::isDivisionOperatorAlias(prev)
            || isAnyMultiplicationOperator(prev);
        if (prevIsBlockingOperator) {
            event->accept();
            return true;
        }
        if (isCaretOperatorAlias(prev)
            || MathDsl::isSuperscriptPowerChar(prev)) {
            event->accept();
            return true;
        }
    }
    return false;
}

// Handles division and the closing bracket in a unit, and turns a finished
// exponent there into superscript.
bool Editor::typeInsideUnit(const TypedKey& typed)
{
    QKeyEvent* const event = typed.event;
    const int key = typed.key;
    const bool squareBracketContext = typed.squareBracketContext;
    const QString& normalizedEventText = typed.normalizedText;

    if (squareBracketContext
        && (textContainsOnlyDivisionAliases(event->text())
            || textContainsOnlyDivisionAliases(normalizedEventText))) {
        rewriteTrailingAsciiUnitExponentToSuperscript(this, QString());
        const int cursorPos = textCursor().position();
        const QChar previous = previousNonSpaceChar(text(), cursorPos);
        if (MathDsl::isDivisionOperatorAlias(previous)) {
            int previousIndex = qBound(0, cursorPos, text().size()) - 1;
            while (previousIndex >= 0 && text().at(previousIndex).isSpace())
                --previousIndex;
            if (previousIndex >= 1 && text().at(previousIndex - 1) == MathDsl::PowOp) {
                auto cursor = textCursor();
                cursor.setPosition(previousIndex + 1);
                cursor.deletePreviousChar();
                setTextCursor(cursor);
                event->accept();
                return true;
            }
        }
        const QString adjusted = normalizeTypedTextForSquareBracketContext(
            text(),
            textCursor().position(),
            QString(MathDsl::DivOp));
        if (!adjusted.isEmpty())
            insert(adjusted);
        event->accept();
        return true;
    }
    if (squareBracketContext
        && (event->text() == QLatin1String("]") || key == Qt::Key_BracketRight)
        && !textCursor().hasSelection()) {
        const QString currentText = text();
        const int cursorPos = textCursor().position();
        const int openPos = currentText.lastIndexOf(MathDsl::UnitStart, cursorPos - 1);
        if (openPos >= 0) {
            QTextCursor cursor = textCursor();
            const QString unitBody = currentText.mid(openPos + 1, cursorPos - (openPos + 1));
            const QString normalizedBody = renderUnitAsciiExponentsAsSuperscripts(unitBody);
            if (normalizedBody != unitBody) {
                cursor.setPosition(openPos + 1);
                cursor.setPosition(cursorPos, QTextCursor::KeepAnchor);
                cursor.insertText(normalizedBody);
            }
            if (cursorPos < currentText.size() && currentText.at(cursorPos) == MathDsl::UnitEnd)
                cursor.movePosition(QTextCursor::Right);
            else
                cursor.insertText(QString(MathDsl::UnitEnd));
            setTextCursor(cursor);
            event->accept();
            return true;
        }
    }
    if (squareBracketContext
        && !normalizedEventText.isEmpty()
        && std::all_of(normalizedEventText.cbegin(), normalizedEventText.cend(), isTypedMultiplicationCharacter)) {
        rewriteTrailingAsciiUnitExponentToSuperscript(this, QString());
    }
    return false;
}

bool Editor::typeParenthesis(const TypedKey& typed)
{
    QKeyEvent* const event = typed.event;
    const int key = typed.key;
    const int cursorPosition = typed.cursorPosition;
    const QString& normalizedEventText = typed.normalizedText;

    const bool isTypedGroupStart =
        key == Qt::Key_ParenLeft
        || event->text() == QLatin1String("(")
        || normalizedEventText == QLatin1String("(");
    if (isTypedGroupStart && !textCursor().hasSelection()) {
        QTextCursor cursor = textCursor();
        const int position = cursor.position();
        const bool shouldAutoInsertGroupEnd = hasOnlySpacesToRight(text(), position);
        const QString insertedGroupStart = QString(MathDsl::GroupStart);
        const QString insertedGroupPair =
            QString(MathDsl::GroupStart) + QString(MathDsl::GroupEnd);
        cursor.insertText(shouldAutoInsertGroupEnd ? insertedGroupPair : insertedGroupStart);
        cursor.setPosition(position + 1);
        setTextCursor(cursor);
        event->accept();
        return true;
    }

    const bool isTypedGroupEnd =
        key == Qt::Key_ParenRight
        || event->text() == QLatin1String(")")
        || normalizedEventText == QLatin1String(")");
    if (isTypedGroupEnd && !textCursor().hasSelection()
        && cursorPosition < text().size() && text().at(cursorPosition) == MathDsl::GroupEnd) {
        QTextCursor cursor = textCursor();
        cursor.movePosition(QTextCursor::Right);
        setTextCursor(cursor);
        event->accept();
        return true;
    }
    return false;
}

bool Editor::typeRadixSeparator(const TypedKey& typed)
{
    QKeyEvent* const event = typed.event;
    const int key = typed.key;
    const bool squareBracketContext = typed.squareBracketContext;
    const QString& normalizedEventText = typed.normalizedText;

    const bool isTypedRadixSeparator =
        key == Qt::Key_Period
        || key == Qt::Key_Comma
        || event->text() == QLatin1String(".")
        || event->text() == QLatin1String(",")
        || normalizedEventText == QLatin1String(".")
        || normalizedEventText == QLatin1String(",");
    if (isTypedRadixSeparator) {
        const bool keypadDecimal = event->modifiers() == Qt::KeypadModifier;
        const QChar typedChar = normalizedTypedCharFromEvent(event, normalizedEventText);
        const QChar typedRadix = typedChar == MathDsl::CommaSep || typedChar == MathDsl::DotSep
            ? typedChar : key == Qt::Key_Comma ? MathDsl::CommaSep : MathDsl::DotSep;
        // The keypad decimal key follows the selected number format.
        const QString radix(keypadDecimal ? QChar(Settings::instance()->decimalSeparator()) : typedRadix);
        if (!(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
            const QString left = text().left(textCursor().selectionStart());
            const Tokens tokens = evaluator()->scan(left);
            if (!squareBracketContext && !tokens.isEmpty()
                && tokens.last().isNumber()
                && tokens.last().pos() + tokens.last().size() == left.size()
                && tokens.last().text().startsWith(MathDsl::HexPrefix, Qt::CaseInsensitive)) {
                // Hex digits A-F belong to the number, so punctuation after
                // them must not start an implicit multiplication.
                insert(radix);
                event->accept();
                return true;
            }
            if (rewriteTrailingSuperscriptExponentToParenthesizedAscii(this, radix)) {
                event->accept();
                return true;
            }
            const QChar prev = previousNonSpaceChar(text(), textCursor().position());
            const bool startsNewDecimalAfterOperator =
                prev.isNull()
                || prev == MathDsl::AddOp
                || MathDsl::isSubtractionOperatorAlias(prev)
                || MathDsl::isMultiplicationOperator(prev)
                || MathDsl::isMultiplicationOperatorAlias(prev, true)
                || MathDsl::isDivisionOperator(prev)
                || MathDsl::isDivisionOperatorAlias(prev)
                || prev == MathDsl::PercentOp
                || prev == MathDsl::PowOp
                || prev == MathDsl::BitAndOp
                || prev == MathDsl::BitOrOp
                || prev == MathDsl::Equals
                || prev == MathDsl::LessThanOp
                || prev == MathDsl::GreaterThanOp;
            if (startsNewDecimalAfterOperator) {
                insert(QStringLiteral("0") + radix);
                event->accept();
                return true;
            }
            if (prev == MathDsl::GroupEnd
                || prev == MathDsl::UnitEnd
                || prev.isLetter()) {
                const QChar sign = MultiplicationSign::sign(MathDsl::MulCrossOp);
                QString prefix = MathDsl::buildWrappedToken(sign, MultiplicationSign::wrapSpace(sign));
                const int pos = textCursor().position();
                if (pos > 0 && text().at(pos - 1).isSpace() && !prefix.isEmpty() && prefix.at(0).isSpace())
                    prefix.remove(0, 1);
                insert(prefix + QStringLiteral("0") + radix);
                event->accept();
                return true;
            }
            if (!prev.isDigit() && prev != MathDsl::DotSep && prev != MathDsl::CommaSep) {
                event->accept();
                return true;
            }
        }
        if (keypadDecimal) {
            insert(radix);
            event->accept();
            return true;
        }
    }
    return false;
}

// Decides what may follow the operator before the cursor.
bool Editor::applyOperatorRules(const TypedKey& typed)
{
    QKeyEvent* const event = typed.event;
    const int key = typed.key;
    const int cursorPosition = typed.cursorPosition;
    const bool squareBracketContext = typed.squareBracketContext;
    const QString& normalizedEventText = typed.normalizedText;

    const QChar typedForRules = normalizedTypedCharFromEvent(event, normalizedEventText);
    if (key != Qt::Key_Enter
        && key != Qt::Key_Return
        && !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        && !textCursor().hasSelection()
        && !typedForRules.isNull()) {
        const QChar prev = previousNonSpaceChar(text(), cursorPosition);
        const auto isGroupStartLetterDigitOrCurrency = [](const QChar& ch) {
            return ch == MathDsl::GroupStart
                || ch == MathDsl::ListStart
                || ch.isLetter()
                || ch.isDigit()
                || isCurrencySymbolChar(ch);
        };
        const bool startsExplicitReference = !squareBracketContext
            && (typedForRules == MathDsl::UnitStart || typedForRules == MathDsl::VariablePrefix);

        if (typedForRules == MathDsl::GreaterThanOp
            && MathDsl::isSubtractionOperatorAlias(prev)) {
            replacePreviousSubtractionAtCursorWithUnitConversion(this);
            event->accept();
            return true;
        }
        if (typedForRules == MathDsl::SubOp
            && MathDsl::isSubtractionOperatorAlias(prev)) {
            if (isAfterBinarySubtraction(text(), cursorPosition))
                insert(QString(MathDsl::SubOp));
            event->accept();
            return true;
        }
        if (typedForRules == MathDsl::TransOp && !squareBracketContext) {
            insertUnitConversionAtCursor(this);
            event->accept();
            return true;
        }
        if (typedForRules == MathDsl::LessThanOp || typedForRules == MathDsl::GreaterThanOp) {
            const int pos = textCursor().position();
            const QString wrappedShift =
                typedForRules == MathDsl::LessThanOp ? wrappedShiftLeftToken()
                                                     : wrappedShiftRightToken();
            if (pos >= wrappedShift.size()
                && text().mid(pos - wrappedShift.size(), wrappedShift.size()) == wrappedShift) {
                event->accept();
                return true;
            }
            if (isBlockingBinaryOperator(prev)) {
                event->accept();
                return true;
            }
        }

        if (MathDsl::isSubtractionOperatorAlias(prev)
            || isAnyAdditionOperator(prev)
            || MathDsl::isDivisionOperatorAlias(prev)) {
            const bool isRadixSeparator =
                typedForRules == MathDsl::DotSep || typedForRules == MathDsl::CommaSep;
            const bool isUnitConversionTail =
                MathDsl::isSubtractionOperatorAlias(prev)
                && typedForRules == MathDsl::GreaterThanOp;
            const bool isUnaryMinus =
                acceptsUnaryMinusAfter(prev)
                && MathDsl::isSubtractionOperatorAlias(typedForRules);
            if (!isGroupStartLetterDigitOrCurrency(typedForRules)
                && !startsExplicitReference
                && !isRadixSeparator
                && !isUnitConversionTail
                && !isUnaryMinus) {
                event->accept();
                return true;
            }
        } else if (isCaretOperatorAlias(prev)) {
            if (!(MathDsl::isSubtractionOperatorAlias(typedForRules)
                  || startsExplicitReference
                  || typedForRules == MathDsl::GroupStart
                  || typedForRules == MathDsl::ListStart
                  || typedForRules.isLetter()
                  || typedForRules.isDigit()
                  || isCurrencySymbolChar(typedForRules))) {
                event->accept();
                return true;
            }
        } else if (isAnyMultiplicationOperator(prev)) {
            if (typedForRules == MathDsl::GroupStart
                || startsExplicitReference
                || typedForRules == MathDsl::ListStart
                || typedForRules.isLetter()
                || isCurrencySymbolChar(typedForRules)
                || (typedForRules.isDigit() && !squareBracketContext)
                || (MathDsl::isSubtractionOperatorAlias(typedForRules) && !squareBracketContext)) {
                // Allowed as-is.
            } else if (isAnyMultiplicationOperator(typedForRules)) {
                const int prevIndex = previousNonSpaceIndex(text(), cursorPosition);
                const int beforePrevIndex = previousNonSpaceIndex(text(), prevIndex);
                if (beforePrevIndex >= 0 && isExponentTailBeforeIndex(text(), beforePrevIndex)) {
                    event->accept();
                    return true;
                }
                replacePreviousOperatorAtCursorWithCaret(this);
                event->accept();
                return true;
            } else {
                event->accept();
                return true;
            }
        }
    }
    return false;
}

bool Editor::typeUnitStart(const TypedKey& typed)
{
    QKeyEvent* const event = typed.event;
    const int key = typed.key;
    const bool squareBracketContext = typed.squareBracketContext;
    const QString& normalizedEventText = typed.normalizedText;

    if (typed.rightOfOpeningSquareBracket
        && (isAnyOperatorKey(key)
            || (event->text().size() == 1
                && EditorUtils::isAnyOperator(event->text().at(0)))
            || (normalizedEventText.size() == 1
                && EditorUtils::isAnyOperator(normalizedEventText.at(0))))) {
        event->accept();
        return true;
    }

    const auto implicitMulPrefixForTypedChar = [this](QChar typedChar) {
        const QString typedText(typedChar);
        const QString adjusted =
            EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
                text(),
                textCursor().position(),
                typedText);
        if (adjusted.size() > typedText.size() && adjusted.endsWith(typedText))
            return adjusted.left(adjusted.size() - typedText.size());
        return QString();
    };

    if ((event->text() == QLatin1String("[") || key == Qt::Key_BracketLeft)
        && !textCursor().hasSelection()) {
        if (squareBracketContext) {
            event->accept();
            return true;
        }
        const QChar previous = previousNonSpaceChar(text(), textCursor().position());
        if (previous == MathDsl::UnitEnd) {
            event->accept();
            return true;
        }
        QTextCursor cursor = textCursor();
        const int position = cursor.position();
        const bool shouldAutoInsertUnitEnd = hasOnlySpacesToRight(text(), position);
        const bool shouldInsertValueUnitSpace =
            previous == MathDsl::GroupEnd
            || !implicitMulPrefixForTypedChar(MathDsl::UnitStart).isEmpty();
        const QString prefix = shouldInsertValueUnitSpace
            ? QString(MathDsl::QuantSp)
            : QString();
        if (shouldInsertValueUnitSpace) {
            int left = position;
            while (left > 0 && text().at(left - 1).isSpace())
                --left;
            if (left < position) {
                cursor.setPosition(left);
                cursor.setPosition(position, QTextCursor::KeepAnchor);
                cursor.removeSelectedText();
            }
        }
        const int insertionPosition = cursor.position();
        QString insertedUnit = prefix + MathDsl::UnitStart;
        if (shouldAutoInsertUnitEnd)
            insertedUnit += MathDsl::UnitEnd;
        cursor.insertText(insertedUnit);
        cursor.setPosition(insertionPosition + prefix.size() + 1);
        setTextCursor(cursor);
        event->accept();
        return true;
    }
    return false;
}

void Editor::moveCursorHorizontally(QKeyEvent* event)
{
    const int key = event->key();
    const bool isModifiedNavigation =
        event->modifiers() & (Qt::AltModifier | Qt::ControlModifier | Qt::MetaModifier);
    const bool keepAnchor = event->modifiers() & Qt::ShiftModifier;
    QTextCursor cursor = textCursor();
    if (!isModifiedNavigation && (keepAnchor || !cursor.hasSelection())) {
        // Plain left/right movement should keep grouped spaced
        // operators atomic, so single-step arrows do not stop
        // inside "<space><operator><space>".
        const int position = cursor.position();
        int newPosition = -1;
        if (key == Qt::Key_Left) {
            const int groupedLength = groupedTokenLengthBefore(text(), position);
            if (groupedLength > 0)
                newPosition = position - groupedLength;
            else {
                const int groupedLengthAtNext = groupedTokenLengthBefore(text(), position + 1);
                if (groupedLengthAtNext > 0)
                    newPosition = position - (groupedLengthAtNext - 1);
            }
        } else if (key == Qt::Key_Right) {
            const int groupedLength = groupedTokenLengthAfter(text(), position);
            if (groupedLength > 0)
                newPosition = position + groupedLength;
            else if (position > 0) {
                const int groupedLengthAtPrev = groupedTokenLengthAfter(text(), position - 1);
                if (groupedLengthAtPrev > 0)
                    newPosition = position + (groupedLengthAtPrev - 1);
            }
        }

        if (newPosition >= 0) {
            cursor.setPosition(newPosition, keepAnchor ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
            setTextCursor(cursor);
            checkMatching();
            if (textCursor().hasSelection())
                checkSelectionAutoCalc();
            event->accept();
            return;
        }
    }
    const int oldPosition = textCursor().position();
    QPlainTextEdit::keyPressEvent(event);
    cursor = textCursor();
    int newPosition = cursor.position();
    if (isModifiedNavigation && newPosition == oldPosition) {
        // Some platforms/layouts may not move with Alt/Ctrl/Meta+arrows.
        // Still keep grouped spaced operators atomic when the cursor is
        // immediately before/after one.
        if (key == Qt::Key_Left) {
            const int groupedLength = groupedTokenLengthBefore(text(), oldPosition);
            if (groupedLength > 0)
                newPosition = oldPosition - groupedLength;
        } else if (key == Qt::Key_Right) {
            const int groupedLength = groupedTokenLengthAfter(text(), oldPosition);
            if (groupedLength > 0)
                newPosition = oldPosition + groupedLength;
        }
        if (newPosition != oldPosition) {
            cursor.setPosition(newPosition, keepAnchor ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
            setTextCursor(cursor);
            checkMatching();
            if (textCursor().hasSelection())
                checkSelectionAutoCalc();
            event->accept();
            return;
        }
    }
    if (isModifiedNavigation && newPosition != oldPosition) {
        // Alt/Ctrl/Meta navigation uses native Qt word movement first.
        // Then, if that move lands at/inside a grouped spaced operator,
        // snap to the nearest valid side of the triplet to keep it
        // atomic without changing normal word-jump semantics.
        int groupLength = 0;
        const int groupStart = groupedTokenStartAround(text(), newPosition, &groupLength);
        if (groupStart >= 0) {
            if (key == Qt::Key_Right && newPosition > oldPosition) {
                // Use strict-side comparison so repeated Alt+Right does
                // not get stuck at the same boundary.
                newPosition = (oldPosition < groupStart)
                    ? groupStart
                    : groupStart + groupLength;
            } else if (key == Qt::Key_Left && newPosition < oldPosition) {
                // Use strict-side comparison so repeated Alt+Left keeps
                // progressing past grouped operators.
                newPosition = (oldPosition > groupStart + groupLength)
                    ? groupStart + groupLength
                    : groupStart;
            }
        }
        if (newPosition != cursor.position()) {
            cursor.setPosition(newPosition, keepAnchor ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
            setTextCursor(cursor);
        }
    }
    checkMatching();
    if (textCursor().hasSelection())
        checkSelectionAutoCalc();
    event->accept();
}

// Inserts a multiplication sign, or a power sign for the second one.
void Editor::typeAsterisk(const TypedKey& typed)
{
    QKeyEvent* const event = typed.event;
    const bool squareBracketContext = typed.squareBracketContext;

    if (squareBracketContext) {
        rewriteTrailingAsciiUnitExponentToSuperscript(this, QString());
        auto position = textCursor().position();
        const QChar prev = previousNonSpaceChar(text(), position);
        if (MathDsl::isSuperscriptPowerChar(prev)) {
            insert(QString(MathDsl::MulDotOp));
            event->accept();
            return;
        }
        const int opIndex = previousNonSpaceIndex(text(), position);
        const QChar op = opIndex >= 0 ? text().at(opIndex) : QChar();
        if (op == MathDsl::MulOpAl1
            || op == MathDsl::MulCrossOp
            || op == MathDsl::MulDotOp) {
            const int beforeOpIndex = previousNonSpaceIndex(text(), opIndex);
            if (beforeOpIndex >= 0
                && isExponentTailBeforeIndex(text(), beforeOpIndex)) {
                // Do not allow "**" to become "^" after superscript exponents.
                event->accept();
                return;
            }
            auto cursor = textCursor();
            cursor.removeSelectedText();
            cursor.deletePreviousChar();
            insert(QString::fromUtf8("^"));
        } else {
            insert(QString(MathDsl::MulDotOp));
        }
        event->accept();
        return;
    }
    auto position = textCursor().position();
    const int opIndex = previousNonSpaceIndex(text(), position);
    const QChar op = opIndex >= 0 ? text().at(opIndex) : QChar();
    if (op == MathDsl::MulOpAl1
        || op == MathDsl::MulCrossOp
        || op == MathDsl::MulDotOp) {
      const int beforeOpIndex = previousNonSpaceIndex(text(), opIndex);
      if (beforeOpIndex >= 0
          && isExponentTailBeforeIndex(text(), beforeOpIndex)) {
          event->accept();
          return;
      }
    }
    // The sign that a typed '*' gives can be a dot.
    if (op == MathDsl::MulOpAl1 || op == MathDsl::MulCrossOp
        || op == MultiplicationSign::sign(MathDsl::MulCrossOp)) {
      const int beforeOpIndex = previousNonSpaceIndex(text(), opIndex);
      if (beforeOpIndex >= 0
          && MathDsl::isSuperscriptPowerChar(text().at(beforeOpIndex))) {
          event->accept();
          return;
      }
      // Replace ×* by ^ operator
      auto cursor = textCursor();
      cursor.removeSelectedText();  // just in case some text is selected
      cursor.deletePreviousChar();
      insert(QString::fromUtf8("^"));
    } else {
      insert(EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
          text(),
          textCursor().position(),
          QString(MathDsl::MulCrossOp)));
    }
    event->accept();
}

void Editor::typePlusOrEquals(const TypedKey& typed)
{
    QKeyEvent* const event = typed.event;
    const int key = typed.key;
    const bool isTypedPlus = typed.plus;

    if (key == Qt::Key_Equal && !isTypedPlus) {
        const QChar prev = previousNonSpaceChar(text(), textCursor().position());
        if (isAnyAdditionOperator(prev)
            || MathDsl::isSubtractionOperatorAlias(prev)
            || MathDsl::isDivisionOperatorAlias(prev)
            || isAnyMultiplicationOperator(prev)
            || prev == MathDsl::PowOp
            || prev == MathDsl::Equals) {
            event->accept();
            return;
        }
        insert(EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            text(),
            textCursor().position(),
            QString(MathDsl::Equals)));
        event->accept();
        return;
    }
    const QChar prev = previousNonSpaceChar(text(), textCursor().position());
    if (isAnyAdditionOperator(prev)
        || MathDsl::isSubtractionOperatorAlias(prev)
        || MathDsl::isDivisionOperatorAlias(prev)
        || isAnyMultiplicationOperator(prev)
        || prev == MathDsl::PowOp) {
        event->accept();
        return;
    }
    insert(EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
        text(),
        textCursor().position(),
        QString(MathDsl::AddOp)));
    event->accept();
}

// Inserts any other text with its normalization.
bool Editor::typeText(const TypedKey& typed)
{
    QKeyEvent* const event = typed.event;
    const bool squareBracketContext = typed.squareBracketContext;

    QString normalizedText = typed.normalizedText;
    if (!(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        && normalizedText == QLatin1String("?")
        && !isInsideCommentFromQuestionMark(text(), textCursor().position())) {
        const int cursorPos = textCursor().position();
        const int prevIndex = cursorPos - 1;
        const bool needsLeftSpace = hasAnyNonWhitespace(text())
                                    && prevIndex >= 0
                                    && !text().at(prevIndex).isSpace();
        const bool needsRightSpace = cursorPos >= text().size() || !text().at(cursorPos).isSpace();

        normalizedText = QString();
        if (needsLeftSpace)
            normalizedText += QLatin1Char(' ');
        normalizedText += MathDsl::CommentSep;
        if (needsRightSpace)
            normalizedText += QLatin1Char(' ');
    }
    const QString implicitMulAdjustedText =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            text(),
            textCursor().position(),
            normalizedText);
    const QString contextAdjustedText = squareBracketContext
        ? normalizeTypedTextForSquareBracketContext(text(), textCursor().position(), implicitMulAdjustedText)
        : implicitMulAdjustedText;
    if (squareBracketContext && contextAdjustedText != implicitMulAdjustedText) {
        if (!contextAdjustedText.isEmpty())
            insert(contextAdjustedText);
        event->accept();
        return true;
    }
    if (!contextAdjustedText.isEmpty() && contextAdjustedText != event->text()) {
        insert(contextAdjustedText);
        event->accept();
        return true;
    }

    // For printable text input, always go through Editor::insert() so all
    // normalization and operator guards are consistently applied.
    if (!normalizedText.isEmpty()) {
        insert(contextAdjustedText.isEmpty() ? normalizedText : contextAdjustedText);
        event->accept();
        return true;
    }
    return false;
}

void Editor::keyPressEvent(QKeyEvent* event)
{
    if (m_completion->isVisible())
        m_completionTimer->stop();
    if (m_completion->handleEditorKeyPress(event))
        return;

    if (dispatchKeyShortcut(event))
        return;

    const bool hasPrintableTextPayload =
        !event->text().isEmpty()
        && (event->key() < Qt::Key_Escape || event->key() == Qt::Key_unknown)
        && std::all_of(event->text().cbegin(), event->text().cend(),
                       [](const QChar& ch) { return ch.isPrint(); });

    // Keep a typed key and its automatic rewrites together, while preventing
    // consecutive digits from merging into one undo step.
    QTextCursor editCursor = textCursor();
    if (hasPrintableTextPayload)
        editCursor.beginEditBlock();
    const auto finishEdit = qScopeGuard([&]() {
        if (hasPrintableTextPayload)
            editCursor.endEditBlock();
    });
    // Restore the flag before endEditBlock() sends the layout and cursor signals.
    const QScopedValueRollback<bool> inputEdit(m_inputEditInProgress,
                                               m_inputEditInProgress || hasPrintableTextPayload);

    int key = event->key();
    if (dispatchNavigationKey(event))
        return;

    if (!Settings::instance()->automaticInputAdjustments) {
        // Keep calculator commands above, but let Qt edit every character as
        // ordinary text, including operators and incomplete expressions.
        QPlainTextEdit::keyPressEvent(event);
        return;
    }

    const int cursorPosition = textCursor().position();
    if (isInsideCommentFromQuestionMark(text(), textCursor().selectionStart())
        && !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        && hasPrintableTextPayload) {
        QPlainTextEdit::keyPressEvent(event);
        return;
    }

    const bool squareBracketContext = isInsideUnmatchedSquareBracketContext(
        text(),
        cursorPosition);
    const QString normalizedEventText = hasPrintableTextPayload
        ? normalizeExpressionTypedInEditor(event->text()) : QString();
    const bool rightOfOpeningSquareBracket = squareBracketContext
        && isRightOfOpeningSquareBracketWithOnlySpaces(text(), cursorPosition);
    const TypedKey typed{
        event,
        key,
        cursorPosition,
        normalizedEventText,
        hasPrintableTextPayload,
        squareBracketContext,
        rightOfOpeningSquareBracket,
        // Use the layout's text payload before falling back to the logical key.
        // Shift+Key_Equal can produce '=' on Portuguese keyboards, not just '+'.
        normalizedTypedCharFromEvent(event, normalizedEventText) == MathDsl::AddOp
    };

    if (rejectTypedKey(typed) || typeSuperscriptExponent(typed))
        return;

    if (key == Qt::Key_Dead_Circumflex) {
        handleDeadCircumflex(event, squareBracketContext);
        return;
    }

    if (typeTilde(typed) || typePlus(typed) || typeCaret(typed) || typeInsideUnit(typed)
        || typeParenthesis(typed) || typeRadixSeparator(typed) || applyOperatorRules(typed)
        || typeUnitStart(typed)) {
        return;
    }

    switch (key) {
    case Qt::Key_Left:
    case Qt::Key_Right:
        moveCursorHorizontally(event);
        return;

    case Qt::Key_Home:
    case Qt::Key_End:
        QPlainTextEdit::keyPressEvent(event);
        checkMatching();
        if (textCursor().hasSelection())
            checkSelectionAutoCalc();
        event->accept();
        return;

    case Qt::Key_Backspace:
        if (event->matches(QKeySequence::DeleteStartOfWord)) {
            // Preserve word-delete shortcuts (platform-dependent Alt/Ctrl+BS),
            // but still treat grouped spaced operators as a single unit.
            if (!textCursor().hasSelection()
                && isAfterGroupedSpacedOperator(text(), textCursor().position())) {
                doBackspace();
                event->accept();
                return;
            }
            QPlainTextEdit::keyPressEvent(event);
            event->accept();
            return;
        }
        doBackspace();
        event->accept();
        return;
    case Qt::Key_Delete:
        if (event->matches(QKeySequence::DeleteEndOfWord)) {
            // Preserve word-delete shortcuts (platform-dependent Alt/Ctrl+Del),
            // but still treat grouped spaced operators as a single unit.
            if (!textCursor().hasSelection()
                && isBeforeGroupedSpacedOperator(text(), textCursor().position())) {
                doDelete();
                event->accept();
                return;
            }
            QPlainTextEdit::keyPressEvent(event);
            event->accept();
            return;
        }
        doDelete();
        event->accept();
        return;

    case Qt::Key_Space:
        if (event->modifiers() == Qt::NoModifier) {
            const int pos = textCursor().position();
            if (pos > 0 && text().at(pos - 1).isSpace()) {
                event->accept();
                return;
            }
        }
        if (event->modifiers() == Qt::NoModifier
            && squareBracketContext) {
            if (appendSuffixAfterTrailingSuperscriptExponent(this, QString(MathDsl::MulDotOp))) {
                event->accept();
                return;
            }
            if (rewriteTrailingAsciiUnitExponentToSuperscript(this, QString(MathDsl::MulDotOp))) {
                event->accept();
                return;
            }
        }
        if (event->modifiers() == Qt::NoModifier && squareBracketContext) {
            const QString adjusted = normalizeTypedTextForSquareBracketContext(
                text(),
                textCursor().position(),
                QStringLiteral(" "));
            if (!adjusted.isEmpty())
                insert(adjusted);
            event->accept();
            return;
        }
        break;

    case Qt::Key_Asterisk:
        typeAsterisk(typed);
        return;

    case Qt::Key_Plus:
    case Qt::Key_Equal:
        typePlusOrEquals(typed);
        return;

    case Qt::Key_Minus:
        if (squareBracketContext) {
            const QString adjusted = normalizeTypedTextForSquareBracketContext(
                text(),
                textCursor().position(),
                QString(MathDsl::SubOp));
            if (!adjusted.isEmpty())
                insert(adjusted);
            event->accept();
            return;
        }
        if (!Settings::instance()->autoAns
            && textContainsOnlySubtractionAliases(text())) {
            event->accept();
            return;
        }
        {
            const QChar prev = previousNonSpaceChar(text(), textCursor().position());
            if (MathDsl::isSubtractionOperatorAlias(prev)
                || prev == MathDsl::PowOp) {
                event->accept();
                return;
            }
        }
        insert(EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            text(),
            textCursor().position(),
            QString(MathDsl::SubOp)));
        event->accept();
        return;
    case Qt::Key_Slash:
        if (squareBracketContext) {
            const QString adjusted = normalizeTypedTextForSquareBracketContext(
                text(),
                textCursor().position(),
                QString(MathDsl::DivOp));
            if (!adjusted.isEmpty())
                insert(adjusted);
            event->accept();
            return;
        }
        break;
    case Qt::Key_At:
        if (squareBracketContext) {
            insert(QString(MathDsl::Deg));
            event->accept();
            return;
        }
        break;
    case Qt::Key_ParenLeft:
        break;
    default:;
    }

    if (!typeText(typed))
        QPlainTextEdit::keyPressEvent(event);
}
