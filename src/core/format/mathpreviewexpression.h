// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CORE_MATHPREVIEWEXPRESSION_H
#define CORE_MATHPREVIEWEXPRESSION_H

#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

class Evaluator;

namespace MathPreview {

struct Expression
{
    enum Kind {
        Text, Number, Identifier, UnitName, Missing, Prefix, Postfix, Binary,
        Group, Unit, Quantity, List, Call, Sequence
    };

    Kind kind;
    QString text;
    QList<Expression> children;
    bool closed = true;
};

Expression parse(const QString& source, const Evaluator& evaluator);
QString withoutComment(const QString& line);
// The comment of a line, from its ? on, or an empty string.
QString commentText(const QString& line);
// A comment without its ? and the spaces around it, to read as plain text in
// a document.
QString noteText(const QString& comment);
// Parses typed lines and skips comments and empty lines.
QList<Expression> parseLines(const QStringList& lines, const Evaluator&);

struct PrintedLine
{
    // = or ≈ before a result, or null for an expression.
    QChar relation;
    Expression math;
};

// Parses a line of the result display without its comment. Printed roots can
// be compact, as in √2, and a result can end with a unit, as in "3 m/s²".
PrintedLine parsePrintedLine(const QString& line, bool result, const Evaluator&);
// Parses the lines of a calculation and skips comments and empty lines. The
// first line is the expression, and the later lines are its results.
QList<PrintedLine> parseCalculation(const QStringList& lines, const Evaluator&);

const Expression& ungroup(const Expression&);
QString operatorText(const Expression&);
bool needsOperatorBodyGrouping(const Expression&);
int matrixColumnCount(const Expression&);

enum class CallType {
    Function, List, SquareRoot, CubeRoot, Root, Hypot, Exponential, Absolute, Norm,
    Integral, Derivative, Limit, Summation, Product, ListSum, ListProduct, Log, Log2, Log10
};

// The symbol of a sum or product, indexed or over a list.
QChar largeOperatorSymbol(CallType);

CallType callType(const Expression&);
// The Greek letter that names a built-in function in print, as ζ for zeta,
// or a null character.
QChar functionSymbol(const Expression& call);
// The name of a call in print. real and imag, and their aliases re and im,
// print as the upright names Re and Im. Other names keep the spelling of the
// input.
QString typesetFunctionName(const Expression& call);
bool isLargeOperator(const Expression&);
Expression hypotRadicand(const QList<Expression>& args);

struct FractionParts
{
    Expression numerator;
    Expression denominator;
    const Expression* trailingUnit = nullptr;
};

std::optional<FractionParts> fractionParts(const Expression& division);

struct LimitArguments
{
    Expression variable;
    qsizetype pointIndex;
    QString direction;
};

bool isCalculusVariable(const Expression&, const Evaluator&);
Expression calculusVariable(const Expression& body, const Expression* specified, const Evaluator&);
bool isUnboundInfinity(const Expression&, const Evaluator&);
std::optional<LimitArguments> limitArguments(const QList<Expression>& args, const Evaluator&);

} // namespace MathPreview

#endif
