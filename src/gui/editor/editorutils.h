// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

// This file is part of the SpeedCrunch project
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.

#ifndef GUI_EDITORUTILS_H
#define GUI_EDITORUTILS_H

#include "core/evaluator/expressionoperators.h"

#include <QString>
#include <QStringList>
#include <optional>

namespace EditorUtils {

using ExpressionOperators::normalizeExpressionOperators;
using ExpressionOperators::normalizeExpressionOperatorsForEditorInput;

bool isInsideUnmatchedSquareBracketContext(const QString& text, int cursorPosition);

bool isUnitIdentifierCharInEditor(const QChar& ch);

QString normalizeTypedTextForSquareBracketContext(const QString& surroundingText, int cursorPosition, QString text);

QString normalizeExpressionTypedInEditor(QString text);

bool isTypedMultiplicationCharacter(const QChar& ch);

QString wrappedShiftLeftToken();
QString wrappedShiftRightToken();

bool isAfterGroupedSpacedOperator(const QString& text, int cursorPosition);

bool isBeforeGroupedSpacedOperator(const QString& text, int cursorPosition);

int groupedTokenLengthBefore(const QString& text, int cursorPosition);

int groupedTokenLengthAfter(const QString& text, int cursorPosition);

int groupedTokenStartAround(const QString& text, int cursorPosition, int* tokenLength);

bool isRightOfOpeningSquareBracketWithOnlySpaces(const QString& text, int cursorPosition);

bool isCurrentUnitContextEmptyOrOnlySpaces(const QString& text, int cursorPosition);

bool hasOnlySpacesToRight(const QString& text, int cursorPosition);

bool isAnyMultiplicationOperator(const QChar& ch);

bool isAnyAdditionOperator(const QChar& ch);

bool acceptsUnaryMinusAfter(const QChar& ch);

bool isBlockingBinaryOperator(const QChar& ch);

bool textContainsOnlyAdditionAliases(const QString& text);

bool isCaretOperatorAlias(const QChar& ch);

bool textContainsOnlyCaretOperators(const QString& text);

bool textContainsOnlyDivisionAliases(const QString& text);

bool textContainsOnlySubtractionAliases(const QString& text);

QChar previousNonSpaceChar(const QString& text, int cursorPosition);

int previousNonSpaceIndex(const QString& text, int cursorPosition);

bool isAfterBinarySubtraction(const QString& text, int cursorPosition);

bool isExponentTailBeforeIndex(const QString& text, int index);

bool isValidUnitExponentBase(const QChar& ch);

bool isInsideCommentFromQuestionMark(const QString& text, int cursorPosition);

bool hasOnlyWhitespaceToLeft(const QString& text, int cursorPosition);

bool hasAnyNonWhitespace(const QString& text);

bool isCurrencySymbolChar(const QChar& ch);

QString renderUnitAsciiExponentsAsSuperscripts(const QString& unitText);

struct TextEdit {
    int start;
    int end;
    QString text;
};

std::optional<TextEdit> superscriptPowerEdit(const QString& text, int cursorPos, QChar typed,
                                             bool deadCaret = false, bool blockRepeatedMinus = false);
std::optional<TextEdit> decimalPowerEdit(const QString& text, int cursorPos, const QString& radix);

std::optional<TextEdit> trailingAsciiUnitExponentEdit(const QString& current, int cursorPos, const QString& suffix);

struct UnitExponent {
    int start;
    int end;
    QChar base;
};

std::optional<UnitExponent> trailingSuperscriptExponent(const QString& current, int cursorPos);

enum AutoAnsRewriteMode {
    AutoAnsNoRewrite = 0,
    AutoAnsPrependAns = 1,
    AutoAnsAppendAns = 2
};

bool shouldIgnoreTypedSpaceAfterDigit(const QString& text, int cursorPosition);

QString adjustedTypedTextForImplicitMultiplicationAfterDigit(
    const QString& text, int cursorPosition, const QString& typedText);

bool isAnyOperator(const QChar& ch);

bool endsWithIncompleteExpressionToken(const QString& text);

bool expressionWithoutIgnorableTrailingToken(const QString& text, QString* out);

QStringList parsePastedExpressions(const QString& text);

QStringList parsePastedExpressionsForEditorInput(const QString& text);
QStringList parsePastedExpressionsWithoutNormalization(const QString& text);

AutoAnsRewriteMode autoAnsRewriteModeForLeadingOperator(const QString& operatorText);

QString applyAutoAnsRewrite(const QString& expression, AutoAnsRewriteMode mode,
                            bool automaticInputAdjustments);

bool isAllowedLeadingCharAtExpressionStart(const QChar& ch, bool autoAnsEnabled);

}

#endif
