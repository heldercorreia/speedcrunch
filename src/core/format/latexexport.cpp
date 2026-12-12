// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/format/mathexport.h"

#include "core/evaluator/evaluator.h"
#include "base/mathdsl.h"
#include "base/multiplicationsign.h"
#include "core/format/mathpreviewexpression.h"
#include "base/regexpatterns.h"
#include "base/unicodechars.h"

#include <QSet>

#include <algorithm>
#include <initializer_list>
#include <iterator>

namespace {

using namespace MathPreview;

// The LaTeX command for a multiplication sign.
QString latexSign(QChar sign)
{
    return sign == MathDsl::MulCrossOp ? QStringLiteral("\\times") : QStringLiteral("\\cdot");
}

bool isAsciiLetter(QChar ch)
{
    return ch.unicode() < 128 && ch.isLetter();
}

bool isEscaped(const QString& text, qsizetype index)
{
    qsizetype slashes = 0;
    while (index - slashes > 0 && text[index - slashes - 1] == UnicodeChars::ReverseSolidus)
        ++slashes;
    return slashes % 2 == 1;
}

// Adds a space where a control word such as \pi would run into a letter.
void append(QString& latex, const QString& piece)
{
    if (piece.isEmpty())
        return;
    qsizetype word = latex.size();
    while (word > 0 && isAsciiLetter(latex[word - 1]))
        --word;
    if (word < latex.size() && isEscaped(latex, word) && isAsciiLetter(piece.front()))
        latex += UnicodeChars::Space;
    latex += piece;
}

QString cat(std::initializer_list<QString> pieces)
{
    QString latex;
    for (const QString& piece : pieces)
        append(latex, piece);
    return latex;
}

// A superscript on this would make a double superscript.
bool endsWithScript(const QString& latex)
{
    if (latex.endsWith(UnicodeChars::Apostrophe))
        return true;
    if (!latex.endsWith(UnicodeChars::RightCurlyBracket) || isEscaped(latex, latex.size() - 1))
        return false;
    int depth = 0;
    for (qsizetype index = latex.size() - 1; index >= 0; --index) {
        if (isEscaped(latex, index))
            continue;
        if (latex[index] == UnicodeChars::RightCurlyBracket) {
            ++depth;
        } else if (latex[index] == UnicodeChars::LeftCurlyBracket && --depth == 0) {
            return index > 0 && !isEscaped(latex, index - 1)
                && (latex[index - 1] == UnicodeChars::CircumflexAccent || latex[index - 1] == UnicodeChars::LowLine);
        }
    }
    return false;
}

QString greekLetter(QChar ch)
{
    static const char* const small[] = {
        "\\alpha", "\\beta", "\\gamma", "\\delta", "\\varepsilon", "\\zeta", "\\eta", "\\theta",
        "\\iota", "\\kappa", "\\lambda", "\\mu", "\\nu", "\\xi", "o", "\\pi", "\\rho", "\\varsigma",
        "\\sigma", "\\tau", "\\upsilon", "\\varphi", "\\chi", "\\psi", "\\omega"};
    // U+03A2 has no letter.
    static const char* const capital[] = {
        "\\mathrm{A}", "\\mathrm{B}", "\\Gamma", "\\Delta", "\\mathrm{E}", "\\mathrm{Z}", "\\mathrm{H}",
        "\\Theta", "\\mathrm{I}", "\\mathrm{K}", "\\Lambda", "\\mathrm{M}", "\\mathrm{N}", "\\Xi",
        "\\mathrm{O}", "\\Pi", "\\mathrm{P}", nullptr, "\\Sigma", "\\mathrm{T}", "\\Upsilon", "\\Phi",
        "\\mathrm{X}", "\\Psi", "\\Omega"};
    static_assert(std::size(small) == std::size_t(UnicodeChars::GreekSmallLetterOmega.unicode()
                                                  - UnicodeChars::GreekSmallLetterAlpha.unicode() + 1));
    static_assert(std::size(capital) == std::size_t(UnicodeChars::GreekCapitalOmega.unicode()
                                                    - UnicodeChars::GreekCapitalAlpha.unicode() + 1));

    const char* name = nullptr;
    if (ch >= UnicodeChars::GreekSmallLetterAlpha && ch <= UnicodeChars::GreekSmallLetterOmega)
        name = small[ch.unicode() - UnicodeChars::GreekSmallLetterAlpha.unicode()];
    else if (ch >= UnicodeChars::GreekCapitalAlpha && ch <= UnicodeChars::GreekCapitalOmega)
        name = capital[ch.unicode() - UnicodeChars::GreekCapitalAlpha.unicode()];
    return name ? QString::fromLatin1(name) : QString();
}

QString braced(const QString& latex)
{
    return QStringLiteral("{") + latex + QStringLiteral("}");
}

// Characters without a LaTeX command, such as letters with accents, go into
// \text. Every engine takes that in math mode.
QString textCharacter(const QString& character)
{
    return QStringLiteral("\\text") + braced(character);
}

bool isSubscript(QChar ch)
{
    return ch.decompositionTag() == QChar::Sub;
}

QString symbol(QChar ch)
{
    const QString greek = greekLetter(ch);
    if (!greek.isEmpty())
        return greek;
    if (ch.isSpace())
        return QStringLiteral("\\,");
    switch (ch.unicode()) {
    case UnicodeChars::MicroSign.unicode():
        return QStringLiteral("\\mu");
    case UnicodeChars::OhmSign.unicode():
        return QStringLiteral("\\Omega");
    case UnicodeChars::PlanckConstant.unicode():
        return QStringLiteral("h");
    case UnicodeChars::PlanckConstantOverTwoPi.unicode():
    case UnicodeChars::LatinSmallLetterHWithStroke.unicode():
        return QStringLiteral("\\hbar");
    case UnicodeChars::LatinCapitalLetterAWithRingAbove.unicode():
    case UnicodeChars::AngstromSign.unicode():
        return QStringLiteral("\\mathring{\\mathrm{A}}");
    case UnicodeChars::Infinity.unicode():
        return QStringLiteral("\\infty");
    case UnicodeChars::DegreeSign.unicode():
        return QStringLiteral("{}^{\\circ}");
    case UnicodeChars::Prime.unicode():
    case UnicodeChars::Apostrophe.unicode():
        return QStringLiteral("'");
    case UnicodeChars::DoublePrime.unicode():
    case UnicodeChars::QuotationMark.unicode():
        return QStringLiteral("''");
    case UnicodeChars::MinusSign.unicode():
        return QStringLiteral("-");
    case UnicodeChars::MultiplicationSign.unicode():
        return QStringLiteral("\\times");
    case UnicodeChars::MiddleDot.unicode():
        return QStringLiteral("\\cdot");
    case UnicodeChars::DivisionSign.unicode():
        return QStringLiteral("\\div");
    case UnicodeChars::RightwardsArrow.unicode():
        return QStringLiteral("\\to");
    case UnicodeChars::AlmostEqual.unicode():
        return QStringLiteral("\\approx");
    case UnicodeChars::Angle.unicode():
        return QStringLiteral("\\angle");
    case UnicodeChars::Summation.unicode():
        return QStringLiteral("\\sum");
    case UnicodeChars::Product.unicode():
        return QStringLiteral("\\prod");
    case UnicodeChars::Integral.unicode():
        return QStringLiteral("\\int");
    case UnicodeChars::WhiteSquare.unicode():
        return QStringLiteral("\\square");
    case UnicodeChars::LowLine.unicode():
        return QStringLiteral("\\_");
    case UnicodeChars::NumberSign.unicode():
        return QStringLiteral("\\#");
    case UnicodeChars::DollarSign.unicode():
        return QStringLiteral("\\$");
    case UnicodeChars::PercentSign.unicode():
        return QStringLiteral("\\%");
    case UnicodeChars::Ampersand.unicode():
        return QStringLiteral("\\&");
    case UnicodeChars::LeftCurlyBracket.unicode():
        return QStringLiteral("\\{");
    case UnicodeChars::RightCurlyBracket.unicode():
        return QStringLiteral("\\}");
    case UnicodeChars::Tilde.unicode():
        return QStringLiteral("\\sim");
    case UnicodeChars::CircumflexAccent.unicode():
        return QStringLiteral("\\hat{}");
    case UnicodeChars::ReverseSolidus.unicode():
        return QStringLiteral("\\backslash");
    default:
        return ch.unicode() < 0x80 ? QString(ch) : textCharacter(QString(ch));
    }
}

// Subscript characters, as in v₀, become a LaTeX subscript.
QString symbols(const QString& text)
{
    QString latex;
    for (qsizetype index = 0; index < text.size(); ++index) {
        const QChar ch = text[index];
        if (isSubscript(ch)) {
            QString subscript;
            for (; index < text.size() && isSubscript(text[index]); ++index)
                subscript += text[index].decomposition();
            --index;
            latex += UnicodeChars::LowLine + braced(symbols(subscript));
        } else if (ch.isHighSurrogate() && index + 1 < text.size() && text[index + 1].isLowSurrogate()) {
            append(latex, textCharacter(text.mid(index, 2)));
            ++index;
        } else {
            append(latex, symbol(ch));
        }
    }
    return latex;
}

// The default font encoding of LaTeX shows <, > and | as other characters.
QString escapedText(const QString& text)
{
    QString latex;
    for (const QChar ch : text) {
        switch (ch.unicode()) {
        case UnicodeChars::LessThanSign.unicode():
            latex += QStringLiteral("\\textless{}");
            break;
        case UnicodeChars::GreaterThanSign.unicode():
            latex += QStringLiteral("\\textgreater{}");
            break;
        case UnicodeChars::VerticalLine.unicode():
            latex += QStringLiteral("\\textbar{}");
            break;
        case UnicodeChars::ReverseSolidus.unicode():
            latex += QStringLiteral("\\textbackslash{}");
            break;
        case UnicodeChars::Tilde.unicode():
            latex += QStringLiteral("\\textasciitilde{}");
            break;
        case UnicodeChars::CircumflexAccent.unicode():
            latex += QStringLiteral("\\textasciicircum{}");
            break;
        case UnicodeChars::LeftCurlyBracket.unicode():
        case UnicodeChars::RightCurlyBracket.unicode():
        case UnicodeChars::DollarSign.unicode():
        case UnicodeChars::Ampersand.unicode():
        case UnicodeChars::NumberSign.unicode():
        case UnicodeChars::PercentSign.unicode():
        case UnicodeChars::LowLine.unicode():
            latex += UnicodeChars::ReverseSolidus;
            latex += ch;
            break;
        default:
            latex += ch;
        }
    }
    return latex;
}

QString textMode(const QString& text)
{
    return QStringLiteral("\\text") + braced(escapedText(text));
}

QString operatorSymbol(const QString& text)
{
    if (text == MathDsl::ShiftLeftOp)
        return QStringLiteral("\\ll");
    if (text == MathDsl::ShiftRightOp)
        return QStringLiteral("\\gg");
    if (text.size() == 1) {
        switch (text.front().unicode()) {
        case MathDsl::BitAndOp.unicode():
            return QStringLiteral("\\mathbin{\\&}");
        case MathDsl::BitOrOp.unicode():
            return QStringLiteral("\\mathbin{|}");
        case MathDsl::IntDivOp.unicode():
            return QStringLiteral("\\mathbin{\\backslash}");
        case UnicodeChars::Tilde.unicode():
            return QStringLiteral("\\mathord{\\sim}");
        default:
            break;
        }
    }
    return symbols(text);
}

QString relationSymbol(QChar relation)
{
    return relation.isNull() ? QString() : symbol(relation);
}

// Part of a number. Separators must not get the spacing of punctuation.
QString digits(const QString& text)
{
    QString latex;
    bool letters = false;
    for (const QChar ch : text) {
        if (ch == MathDsl::CommaSep || ch == MathDsl::TimeSep)
            latex += QStringLiteral("{%1}").arg(ch);
        else if (ch == UnicodeChars::LowLine)
            latex += QStringLiteral("\\,");
        else
            append(latex, symbol(ch));
        letters |= isAsciiLetter(ch);
    }
    // Keep hexadecimal digits and prefixes upright.
    return letters ? QStringLiteral("\\mathrm{") + latex + UnicodeChars::RightCurlyBracket : latex;
}

bool startsWithNumber(const Expression& expr)
{
    if (expr.kind == Expression::Number)
        return true;
    const bool leftOperand = expr.kind == Expression::Binary || expr.kind == Expression::Postfix
        || expr.kind == Expression::Quantity;
    return leftOperand && !expr.children.isEmpty() && startsWithNumber(expr.children.constFirst());
}

bool isTall(const Expression& expr)
{
    if (expr.kind == Expression::Binary && Token(Token::stxOperator, expr.text).asOperator() == Token::Division
        && fractionParts(expr))
        return true;
    if (isLargeOperator(expr) || (expr.kind == Expression::List && matrixColumnCount(expr) > 0))
        return true;
    return std::any_of(expr.children.begin(), expr.children.end(), isTall);
}

bool anyTall(const QList<Expression>& values, qsizetype first = 0)
{
    return std::any_of(values.begin() + std::min(first, values.size()), values.end(), isTall);
}

QString functionName(const QString& name)
{
    static const QSet<QString> operators = {
        QStringLiteral("arccos"), QStringLiteral("arcsin"), QStringLiteral("arctan"), QStringLiteral("arg"),
        QStringLiteral("cos"), QStringLiteral("cosh"), QStringLiteral("cot"), QStringLiteral("coth"),
        QStringLiteral("csc"), QStringLiteral("det"), QStringLiteral("exp"), QStringLiteral("gcd"),
        QStringLiteral("lg"), QStringLiteral("ln"), QStringLiteral("log"), QStringLiteral("max"),
        QStringLiteral("min"), QStringLiteral("sec"), QStringLiteral("sin"), QStringLiteral("sinh"),
        QStringLiteral("tan"), QStringLiteral("tanh")};
    if (operators.contains(name))
        return UnicodeChars::ReverseSolidus + name;
    return QStringLiteral("\\operatorname{") + symbols(name) + UnicodeChars::RightCurlyBracket;
}

class LatexWriter
{
public:
    explicit LatexWriter(const Evaluator& evaluator)
        : m_evaluator(evaluator)
    {}

    // All lines follow one another in one row: expression = result ≈ result.
    QString calculation(const QList<PrintedLine>& lines) const
    {
        QString latex;
        for (const PrintedLine& line : lines) {
            if (!latex.isEmpty())
                latex += UnicodeChars::Space;
            append(latex, printedLine(line));
        }
        return latex;
    }

    // A display of its own, for a document: each result starts a new row,
    // aligned at its sign.
    QString display(const QList<PrintedLine>& lines, bool singleLine) const
    {
        if (singleLine || (lines.size() == 1 && lines.constFirst().relation.isNull()))
            return QStringLiteral("\\[\n") + calculation(lines) + QStringLiteral("\n\\]");
        QStringList rows;
        qsizetype next = 0;
        QString left = lines.constFirst().relation.isNull() ? render(lines[next++].math) : QString();
        while (next < lines.size()) {
            const QString row = left.isEmpty() ? QString() : left + UnicodeChars::Space;
            rows.append(row + UnicodeChars::Ampersand + printedLine(lines[next++]));
            left.clear();
        }
        return environment(QStringLiteral("align*"), rows);
    }

    QString stack(const QList<Expression>& lines) const
    {
        if (lines.size() == 1)
            return render(lines.constFirst());
        QStringList rows;
        for (const Expression& line : lines)
            rows.append(render(line));
        return environment(QStringLiteral("gathered"), rows);
    }

private:
    static QString environment(const QString& name, const QStringList& rows)
    {
        return QStringLiteral("\\begin{%1}\n").arg(name) + rows.join(QStringLiteral(" \\\\\n"))
            + QStringLiteral("\n\\end{%1}").arg(name);
    }

    QString printedLine(const PrintedLine& line) const
    {
        if (line.relation.isNull())
            return render(line.math);
        return cat({relationSymbol(line.relation), QString(UnicodeChars::Space), render(line.math)});
    }

    static QString fenced(const QString& open, const QString& body, const QString& close,
                          bool tall, bool closed = true)
    {
        QString latex = tall ? QStringLiteral("\\left") + open + UnicodeChars::Space : open;
        append(latex, body);
        if (!closed)
            append(latex, QStringLiteral(" \\square"));
        if (tall)
            append(latex, QStringLiteral(" \\right") + (closed ? close : QStringLiteral(".")));
        else if (closed)
            append(latex, close);
        return latex;
    }

    static QString group(const QString& latex) { return braced(latex); }

    QString number(const QString& text) const
    {
        const auto match = RegExpPatterns::decimalScientificLiteral().match(text);
        if (!match.hasMatch())
            return digits(text);
        QString exponent = match.captured(2).mid(1);
        if (MathDsl::isSubtractionOperator(exponent.front()))
            exponent.replace(0, 1, QStringLiteral("-"));
        return digits(match.captured(1).trimmed()) + QStringLiteral(" ")
            + latexSign(MultiplicationSign::sign(MathDsl::MulCrossOp)) + QStringLiteral(" 10^")
            + group(exponent);
    }

    QString identifier(const QString& name) const
    {
        if (name == QLatin1String("pi") && m_evaluator.isBuiltInVariable(name))
            return symbol(UnicodeChars::Pi);
        qsizetype end = name.size();
        while (end > 0 && isSubscript(name[end - 1]))
            --end;
        const QString base = name.left(end);
        QString latex = symbols(base);
        if (base.size() > 1)
            latex = QStringLiteral("\\mathit") + braced(latex);
        return latex + symbols(name.mid(end));
    }

    QString arguments(const QList<Expression>& values, qsizetype first = 0) const
    {
        QString latex;
        for (qsizetype index = first; index < values.size(); ++index) {
            if (index > first)
                latex += QStringLiteral("; ");
            append(latex, render(values[index]));
        }
        return latex;
    }

    QString delimited(const Expression& expr, const QString& open, const QString& close) const
    {
        return fenced(open, arguments(expr.children), close, anyTall(expr.children), expr.closed);
    }

    QString list(const Expression& expr) const
    {
        const int columns = matrixColumnCount(expr);
        if (columns == 0)
            return delimited(expr, QStringLiteral("\\{"), QStringLiteral("\\}"));
        QStringList rows;
        for (const Expression& row : expr.children) {
            QStringList cells;
            for (const Expression& cell : row.children)
                cells.append(render(cell));
            rows.append(cells.join(QStringLiteral(" & ")));
        }
        const QString body = rows.join(QStringLiteral(" \\\\ "));
        if (expr.closed)
            return QStringLiteral("\\begin{bmatrix} ") + body + QStringLiteral(" \\end{bmatrix}");
        return QStringLiteral("\\left[\\begin{matrix} ") + body + QStringLiteral(" \\end{matrix} \\square \\right.");
    }

    QString binary(const Expression& expr) const
    {
        const auto operation = Token(Token::stxOperator, expr.text).asOperator();
        const Expression& left = expr.children[0];
        const Expression& right = expr.children[1];
        if (operation == Token::Division) {
            if (const auto parts = fractionParts(expr)) {
                QString fraction = QStringLiteral("\\frac") + group(render(parts->numerator))
                    + group(render(parts->denominator));
                if (parts->trailingUnit)
                    fraction = cat({fraction, QStringLiteral("\\,"), render(*parts->trailingUnit)});
                return fraction;
            }
        }
        if (operation == Token::Exponentiation) {
            QString base = render(left);
            const bool scientific = left.kind == Expression::Number
                && RegExpPatterns::decimalScientificLiteral().match(left.text).hasMatch();
            if (isLargeOperator(left) || scientific)
                base = fenced(QStringLiteral("("), base, QStringLiteral(")"), isTall(left));
            else if (endsWithScript(base))
                base = group(base);
            return base + UnicodeChars::CircumflexAccent + group(render(ungroup(right)));
        }

        QString symbol;
        if (expr.text.isEmpty())
            symbol = startsWithNumber(right) ? QStringLiteral("\\,") : QString();
        else if (operation == Token::Division)
            symbol = QString(MathDsl::DivOp);
        else if (operation == Token::Multiplication)
            symbol = latexSign(MultiplicationSign::signForOperands(
                left.kind == Expression::Number && right.kind == Expression::Number));
        else
            symbol = operatorSymbol(operatorText(expr));
        const QString space(UnicodeChars::Space);
        if (symbol.isEmpty())
            return cat({render(left), space, render(right)});
        return cat({render(left), space, symbol, space, render(right)});
    }

    QString operatorBody(const Expression& body) const
    {
        if (needsOperatorBodyGrouping(body))
            return fenced(QStringLiteral("("), render(body), QStringLiteral(")"), isTall(body));
        return render(body);
    }

    QString bound(const Expression& value) const
    {
        const Expression& expr = ungroup(value);
        if (isUnboundInfinity(expr, m_evaluator))
            return symbol(UnicodeChars::Infinity);
        if (expr.kind == Expression::Prefix)
            return cat({operatorSymbol(operatorText(expr)), bound(expr.children.constFirst())});
        return render(expr);
    }

    QString differential(const Expression& body, const Expression* specified) const
    {
        return cat({QStringLiteral("\\mathrm{d}"), render(calculusVariable(body, specified, m_evaluator))});
    }

    QString integral(const QList<Expression>& args) const
    {
        const bool definite = args.size() >= 3;
        const bool explicitVariable = args.size() == 2 || args.size() == 4;
        const Expression& body = args[0];
        QString sign = symbol(UnicodeChars::Integral);
        if (definite)
            sign += UnicodeChars::LowLine + group(bound(args[args.size() - 2]))
                + UnicodeChars::CircumflexAccent + group(bound(args.constLast()));
        return cat({sign, QStringLiteral(" "), operatorBody(body), QStringLiteral(" \\,"),
                    differential(body, explicitVariable ? &args[1] : nullptr)});
    }

    QString derivative(const QList<Expression>& args) const
    {
        const Expression& body = args[0];
        const bool explicitVariable = args.size() == 3
            || (args.size() == 2 && isCalculusVariable(ungroup(args[1]), m_evaluator));
        const bool hasOrder = args.size() == 3 || (args.size() == 2 && !explicitVariable);
        QString numerator = QStringLiteral("\\mathrm{d}");
        QString denominator = differential(body, explicitVariable ? &args[1] : nullptr);
        if (hasOrder) {
            const QString order = UnicodeChars::CircumflexAccent + group(render(ungroup(args.constLast())));
            numerator += order;
            denominator = (endsWithScript(denominator) ? group(denominator) : denominator) + order;
        }
        return cat({QStringLiteral("\\frac"), group(numerator), group(denominator), QStringLiteral(" "),
                    operatorBody(body)});
    }

    QString limit(const QList<Expression>& args, const LimitArguments& limit) const
    {
        QString point = bound(args[limit.pointIndex]);
        if (!limit.direction.isEmpty())
            point = (endsWithScript(point) ? group(point) : point) + UnicodeChars::CircumflexAccent
                + group(operatorSymbol(limit.direction));
        const QString under = cat({render(limit.variable), QStringLiteral(" \\to "), point});
        return cat({QStringLiteral("\\lim_"), group(under), QStringLiteral(" "), operatorBody(args[0])});
    }

    QString indexed(QChar operation, const QList<Expression>& args) const
    {
        const QString lower = cat({QStringLiteral("n = "), bound(args[0])});
        return cat({symbol(operation), UnicodeChars::LowLine + group(lower), UnicodeChars::CircumflexAccent
                    + group(bound(args[1])), QStringLiteral(" "), operatorBody(args[2])});
    }

    QString call(const Expression& expr) const
    {
        const auto& args = expr.children;
        const CallType type = callType(expr);
        const auto argument = [&](qsizetype index) {
            return index < args.size() ? render(ungroup(args[index])) : symbol(UnicodeChars::WhiteSquare);
        };

        switch (type) {
        case CallType::List:
            return list(expr);
        case CallType::SquareRoot:
            return QStringLiteral("\\sqrt") + group(argument(0));
        case CallType::Hypot:
            return QStringLiteral("\\sqrt") + group(render(hypotRadicand(args)));
        case CallType::CubeRoot:
            return QStringLiteral("\\sqrt[3]") + group(argument(0));
        case CallType::Root:
            return QStringLiteral("\\sqrt[") + argument(0) + QStringLiteral("]") + group(argument(1));
        case CallType::Exponential:
            return QStringLiteral("e^") + group(argument(0));
        case CallType::Absolute:
            return fenced(QStringLiteral("\\lvert"), argument(0), QStringLiteral("\\rvert"), anyTall(args));
        case CallType::Norm:
            return fenced(QStringLiteral("\\lVert"), argument(0), QStringLiteral("\\rVert"), anyTall(args));
        case CallType::Integral:
            return integral(args);
        case CallType::Derivative:
            return derivative(args);
        case CallType::Limit:
            if (const auto notation = limitArguments(args, m_evaluator))
                return limit(args, *notation);
            return function(expr, CallType::Function);
        case CallType::Summation:
        case CallType::Product:
            return indexed(largeOperatorSymbol(type), args);
        case CallType::ListSum:
        case CallType::ListProduct:
        case CallType::Log:
        case CallType::Log2:
        case CallType::Log10:
        case CallType::Function:
            return function(expr, type);
        }
        return {};
    }

    QString function(const Expression& expr, CallType type) const
    {
        QString name;
        if (type == CallType::Function) {
            const QChar letter = functionSymbol(expr);
            name = letter.isNull() ? functionName(typesetFunctionName(expr)) : symbol(letter);
        }
        else if (type == CallType::ListSum || type == CallType::ListProduct)
            name = symbol(largeOperatorSymbol(type));
        else if (type == CallType::Log)
            name = QStringLiteral("\\log_") + group(render(ungroup(expr.children.constFirst())));
        else
            name = QStringLiteral("\\log_") + group(type == CallType::Log2 ? QStringLiteral("2") : QStringLiteral("10"));
        const qsizetype first = type == CallType::Log ? 1 : 0;
        return cat({name, fenced(QStringLiteral("("), arguments(expr.children, first), QStringLiteral(")"),
                                 anyTall(expr.children, first), expr.closed)});
    }

    QString render(const Expression& expr) const
    {
        switch (expr.kind) {
        case Expression::Text:
            return textMode(expr.text);
        case Expression::Number:
            return number(expr.text);
        case Expression::Identifier:
            return identifier(expr.text);
        case Expression::UnitName:
            return QStringLiteral("\\mathrm{") + symbols(expr.text) + UnicodeChars::RightCurlyBracket;
        case Expression::Missing:
            return symbol(UnicodeChars::WhiteSquare);
        case Expression::Prefix:
            return cat({operatorSymbol(operatorText(expr)), render(expr.children.constFirst())});
        case Expression::Postfix:
            return cat({render(expr.children.constFirst()), operatorSymbol(operatorText(expr))});
        case Expression::Binary:
            return binary(expr);
        case Expression::Group:
            return delimited(expr, QString(MathDsl::GroupStart), QString(MathDsl::GroupEnd));
        case Expression::Unit:
            return delimited(expr, QString(MathDsl::UnitStart), QString(MathDsl::UnitEnd));
        case Expression::Quantity:
            return cat({render(expr.children[0]), QStringLiteral("\\,"), render(expr.children[1])});
        case Expression::List:
            return list(expr);
        case Expression::Call:
            return call(expr);
        case Expression::Sequence: {
            QString latex;
            for (const Expression& child : expr.children) {
                if (!latex.isEmpty())
                    latex += UnicodeChars::Space;
                append(latex, render(child));
            }
            return latex;
        }
        }
        return {};
    }

    const Evaluator& m_evaluator;
};

} // namespace

QString MathExport::calculationLatex(const QStringList& lines, const Evaluator& evaluator)
{
    return LatexWriter(evaluator).calculation(parseCalculation(lines, evaluator));
}

QString MathExport::expressionLatex(const QStringList& lines, const Evaluator& evaluator)
{
    const QList<Expression> expressions = parseLines(lines, evaluator);
    return expressions.isEmpty() ? QString() : LatexWriter(evaluator).stack(expressions);
}

QString MathExport::displayedCalculationLatex(const QStringList& lines, const Evaluator& evaluator, bool singleLine)
{
    const QList<PrintedLine> calculation = parseCalculation(lines, evaluator);
    return calculation.isEmpty() ? QString() : LatexWriter(evaluator).display(calculation, singleLine);
}

QString MathExport::latexText(const QString& text)
{
    return escapedText(text);
}
