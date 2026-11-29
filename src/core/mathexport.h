// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CORE_MATHEXPORT_H
#define CORE_MATHEXPORT_H

#include <QString>
#include <QStringList>

class Evaluator;
class QXmlStreamWriter;

// Typesets math as one MathML element or one LaTeX formula, without the
// $ or \[ delimiters. Comments and empty lines are skipped. Without any math,
// the result is empty. MathML is plain ASCII: other characters are written as
// character references such as &#x3C0; for π.
namespace MathExport {

// Lines of a calculation as the result display prints them: the expression,
// then results that start with = or ≈. The lines follow one another in one
// row, as in "expression = result ≈ result".
QString calculationMathMl(const QStringList& lines, const Evaluator&);
QString calculationLatex(const QStringList& lines, const Evaluator&);

// Typed expressions, centered one below the other as in the Expression
// Preview dock.
QString expressionMathMl(const QStringList& lines, const Evaluator&);
QString expressionLatex(const QStringList& lines, const Evaluator&);

// A calculation as a display of its own in a LaTeX document. Each result
// after the first starts a new row unless singleLine is set.
QString displayedCalculationLatex(const QStringList& lines, const Evaluator&, bool singleLine);
// Text for a LaTeX paragraph, with the special characters escaped.
QString latexText(const QString& text);

// Writes one line of the result display as a math element. Its classes let a
// style sheet color the parts, as the HTML session export does.
void writeStyledMathMl(QXmlStreamWriter&, const QString& line, bool result, const Evaluator&);
// Writes a whole calculation on one row with the same style classes.
void writeStyledCalculationMathMl(QXmlStreamWriter&, const QStringList& lines, const Evaluator&);

} // namespace MathExport

#endif
