// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/format/mathexport.h"

#include "core/evaluator/evaluator.h"
#include "base/mathdsl.h"
#include "base/multiplicationsign.h"
#include "core/format/mathpreviewexpression.h"
#include "base/regexpatterns.h"
#include "base/unicodechars.h"

#include <QXmlStreamWriter>

namespace {

using namespace MathPreview;

QString xmlText(QString text)
{
    text.replace(RegExpPatterns::invalidXmlCharacter(), QString(QChar::ReplacementCharacter));
    return text;
}

class MathWriter
{
public:
    // Without style classes, the markup is plain MathML for other programs.
    MathWriter(QXmlStreamWriter& writer, const Evaluator& evaluator, bool styleClasses = true)
        : m_writer(writer), m_evaluator(evaluator), m_styleClasses(styleClasses)
    {}

    void styled(const QString& text, bool result)
    {
        startMath();
        attribute("dir", QStringLiteral("ltr"));
        className(result ? QStringLiteral("result") : QStringLiteral("expression"));
        start("mrow");
        printedLine(parsePrintedLine(text, result, m_evaluator));
        end();
        end();
    }

    // All lines follow one another in one row: expression = result ≈ result.
    void calculation(const QList<PrintedLine>& lines)
    {
        startMath();
        start("mrow");
        for (const PrintedLine& line : lines)
            printedLine(line);
        end();
        end();
    }

    void styledCalculation(const QStringList& lines)
    {
        startMath();
        attribute("dir", QStringLiteral("ltr"));
        start("mrow");
        for (qsizetype index = 0; index < lines.size(); ++index) {
            const QString formula = withoutComment(lines.at(index));
            if (formula.isEmpty())
                continue;
            const PrintedLine line = parsePrintedLine(formula, index > 0, m_evaluator);
            if (!line.relation.isNull())
                op(QString(line.relation));
            start("mrow");
            className(index == 0 ? QStringLiteral("expression") : QStringLiteral("result"));
            render(line.math);
            end();
        }
        end();
        end();
    }

    void stack(const QList<Expression>& lines)
    {
        startMath();
        if (lines.size() == 1) {
            start("mrow");
            render(lines.constFirst());
            end();
        } else {
            start("mtable");
            attribute("displaystyle", QStringLiteral("true"));
            for (const Expression& line : lines) {
                start("mtr");
                start("mtd");
                render(line);
                end();
                end();
            }
            end();
        }
        end();
    }

private:
    void start(const char* name) { m_writer.writeStartElement(QLatin1String(name)); }
    void end() { m_writer.writeEndElement(); }
    void attribute(const char* name, const QString& value) { m_writer.writeAttribute(QLatin1String(name), value); }

    void className(const QString& name)
    {
        if (m_styleClasses)
            attribute("class", name);
    }

    void startMath()
    {
        start("math");
        m_writer.writeDefaultNamespace(QStringLiteral("http://www.w3.org/1998/Math/MathML"));
        attribute("display", QStringLiteral("block"));
    }

    void printedLine(const PrintedLine& line)
    {
        if (!line.relation.isNull())
            op(QString(line.relation));
        render(line.math);
    }

    void token(const char* name, const QString& text)
    {
        m_writer.writeTextElement(QLatin1String(name), xmlText(text));
    }

    void op(const QString& symbol) { token("mo", symbol); }

    void identifier(const QString& text, const char* role = nullptr)
    {
        start("mi");
        if (role) {
            attribute("mathvariant", QStringLiteral("normal"));
            className(QLatin1String(role));
        }
        m_writer.writeCharacters(xmlText(text));
        end();
    }

    void fence(QChar symbol)
    {
        start("mo");
        className(QStringLiteral("delimiter"));
        attribute("fence", QStringLiteral("true"));
        attribute("stretchy", QStringLiteral("true"));
        m_writer.writeCharacters(QString(symbol));
        end();
    }

    void space()
    {
        start("mspace");
        attribute("width", QStringLiteral("0.167em"));
        end();
    }

    void missing() { op(QString(UnicodeChars::WhiteSquare)); }

    void number(const QString& text)
    {
        const auto match = RegExpPatterns::decimalScientificLiteral().match(text);
        if (!match.hasMatch()) {
            token("mn", text);
            return;
        }
        start("mrow");
        token("mn", match.captured(1));
        op(QString(MultiplicationSign::sign(MathDsl::MulCrossOp)));
        start("msup");
        token("mn", QStringLiteral("10"));
        start("mrow");
        QString exponent = match.captured(2).mid(1);
        if (MathDsl::isAdditionOperator(exponent.front()) || MathDsl::isSubtractionOperator(exponent.front())) {
            const QChar sign = exponent.front();
            op(QString(sign == MathDsl::SubOpAl1 ? MathDsl::SubOp : sign));
            exponent.remove(0, 1);
        }
        token("mn", exponent);
        end();
        end();
        end();
    }

    void arguments(const QList<Expression>& values, qsizetype first = 0)
    {
        for (qsizetype index = first; index < values.size(); ++index) {
            if (index > first)
                op(QString(MathDsl::FunArgSep));
            render(values[index]);
        }
    }

    void matrix(const Expression& expr)
    {
        start("mtable");
        for (const Expression& row : expr.children) {
            start("mtr");
            for (const Expression& cell : row.children) {
                start("mtd");
                render(cell);
                end();
            }
            end();
        }
        end();
    }

    void delimited(const Expression& expr, QChar open, QChar close)
    {
        start("mrow");
        fence(open);
        arguments(expr.children);
        if (expr.closed)
            fence(close);
        else
            missing();
        end();
    }

    void list(const Expression& expr)
    {
        if (matrixColumnCount(expr) == 0) {
            delimited(expr, MathDsl::ListStart, MathDsl::ListEnd);
            return;
        }
        start("mrow");
        fence(UnicodeChars::LeftSquareBracket);
        matrix(expr);
        if (expr.closed)
            fence(UnicodeChars::RightSquareBracket);
        else
            missing();
        end();
    }

    void binary(const Expression& expr)
    {
        const auto operation = Token(Token::stxOperator, expr.text).asOperator();
        const Expression& left = expr.children[0];
        const Expression& right = expr.children[1];
        if (operation == Token::Division) {
            if (const auto parts = fractionParts(expr)) {
                start("mrow");
                start("mfrac");
                render(parts->numerator);
                render(parts->denominator);
                end();
                if (parts->trailingUnit) {
                    space();
                    render(*parts->trailingUnit);
                }
                end();
                return;
            }
        }
        if (operation == Token::Exponentiation) {
            start("msup");
            if (isLargeOperator(left)) {
                start("mrow");
                fence(MathDsl::GroupStart);
                render(left);
                fence(MathDsl::GroupEnd);
                end();
            } else {
                render(left);
            }
            render(ungroup(right));
            end();
            return;
        }
        start("mrow");
        render(left);
        QString symbol = operatorText(expr);
        if (expr.text.isEmpty())
            symbol = QString(UnicodeChars::InvisibleTimes);
        else if (operation == Token::Division)
            symbol = QString(MathDsl::DivOp);
        else if (operation == Token::Multiplication)
            symbol = MultiplicationSign::signForOperands(
                left.kind == Expression::Number && right.kind == Expression::Number);
        op(symbol);
        render(right);
        end();
    }

    void operatorBody(const Expression& body)
    {
        if (needsOperatorBodyGrouping(body)) {
            start("mrow");
            fence(MathDsl::GroupStart);
            render(body);
            fence(MathDsl::GroupEnd);
            end();
        } else {
            render(body);
        }
    }

    void bound(const Expression& value)
    {
        const Expression& expr = ungroup(value);
        if (isUnboundInfinity(expr, m_evaluator)) {
            op(QString(UnicodeChars::Infinity));
        } else if (expr.kind == Expression::Prefix) {
            start("mrow");
            op(operatorText(expr));
            bound(expr.children.constFirst());
            end();
        } else {
            render(expr);
        }
    }

    void integral(const QList<Expression>& args)
    {
        const bool definite = args.size() >= 3;
        const bool explicitVariable = args.size() == 2 || args.size() == 4;
        const Expression& body = args[0];
        if (definite)
            start("msubsup");
        op(QString(UnicodeChars::Integral));
        if (definite) {
            bound(args[args.size() - 2]);
            bound(args.constLast());
            end();
        }
        operatorBody(body);
        space();
        identifier(QStringLiteral("d"), "function");
        render(calculusVariable(body, explicitVariable ? &args[1] : nullptr, m_evaluator));
    }

    void derivative(const QList<Expression>& args)
    {
        const Expression& body = args[0];
        const bool explicitVariable = args.size() == 3
            || (args.size() == 2 && isCalculusVariable(ungroup(args[1]), m_evaluator));
        const bool hasOrder = args.size() == 3 || (args.size() == 2 && !explicitVariable);
        const auto order = [&]() { render(ungroup(args.constLast())); };
        start("mfrac");
        if (hasOrder)
            start("msup");
        identifier(QStringLiteral("d"), "function");
        if (hasOrder) {
            order();
            end();
        }
        start("mrow");
        identifier(QStringLiteral("d"), "function");
        if (hasOrder)
            start("msup");
        render(calculusVariable(body, explicitVariable ? &args[1] : nullptr, m_evaluator));
        if (hasOrder) {
            order();
            end();
        }
        end();
        end();
        operatorBody(body);
    }

    void limit(const QList<Expression>& args, const LimitArguments& limit)
    {
        start("munder");
        identifier(QStringLiteral("lim"), "function");
        start("mrow");
        render(limit.variable);
        op(QString(UnicodeChars::RightwardsArrow));
        if (!limit.direction.isEmpty())
            start("msup");
        bound(args[limit.pointIndex]);
        if (!limit.direction.isEmpty()) {
            op(limit.direction);
            end();
        }
        end();
        end();
        operatorBody(args[0]);
    }

    void indexed(QChar symbol, const QList<Expression>& args)
    {
        start("munderover");
        op(QString(symbol));
        start("mrow");
        identifier(QStringLiteral("n"));
        op(QString(MathDsl::Equals));
        bound(args[0]);
        end();
        bound(args[1]);
        end();
        operatorBody(args[2]);
    }

    void call(const Expression& expr)
    {
        const auto& args = expr.children;
        const CallType type = callType(expr);
        const auto argument = [&](qsizetype index) {
            if (index < args.size())
                render(ungroup(args[index]));
            else
                missing();
        };

        start("mrow");
        switch (type) {
        case CallType::List:
            list(expr);
            break;
        case CallType::SquareRoot:
        case CallType::Hypot:
            start("msqrt");
            if (type == CallType::Hypot)
                render(hypotRadicand(args));
            else
                argument(0);
            end();
            break;
        case CallType::CubeRoot:
        case CallType::Root:
            start("mroot");
            argument(type == CallType::Root ? 1 : 0);
            if (type == CallType::Root)
                argument(0);
            else
                token("mn", QString(MathDsl::Dig3));
            end();
            break;
        case CallType::Exponential:
            start("msup");
            identifier(QStringLiteral("e"));
            argument(0);
            end();
            break;
        case CallType::Absolute:
        case CallType::Norm: {
            const QChar mark = type == CallType::Absolute ? UnicodeChars::VerticalLine : UnicodeChars::DoubleVerticalLine;
            fence(mark);
            argument(0);
            fence(mark);
            break;
        }
        case CallType::Integral:
            integral(args);
            break;
        case CallType::Derivative:
            derivative(args);
            break;
        case CallType::Limit:
            if (const auto notation = limitArguments(args, m_evaluator))
                limit(args, *notation);
            else
                function(expr, CallType::Function);
            break;
        case CallType::Summation:
        case CallType::Product:
            indexed(largeOperatorSymbol(type), args);
            break;
        case CallType::ListSum:
        case CallType::ListProduct:
        case CallType::Log:
        case CallType::Log2:
        case CallType::Log10:
        case CallType::Function:
            function(expr, type);
            break;
        }
        end();
    }

    void function(const Expression& expr, CallType type)
    {
        if (type == CallType::Function) {
            const QChar letter = functionSymbol(expr);
            if (letter.isNull()) {
                identifier(typesetFunctionName(expr), "function");
            } else {
                // A single letter is italic, as \zeta is in LaTeX.
                start("mi");
                className(QStringLiteral("function"));
                m_writer.writeCharacters(QString(letter));
                end();
            }
        } else if (type == CallType::ListSum || type == CallType::ListProduct) {
            op(QString(largeOperatorSymbol(type)));
        } else {
            start("msub");
            identifier(QStringLiteral("log"), "function");
            if (type == CallType::Log)
                render(ungroup(expr.children.constFirst()));
            else
                token("mn", type == CallType::Log2 ? QString(MathDsl::Dig2) : QStringLiteral("10"));
            end();
        }
        if (type != CallType::ListSum && type != CallType::ListProduct)
            op(QString(UnicodeChars::FunctionApplication));
        start("mrow");
        fence(MathDsl::GroupStart);
        arguments(expr.children, type == CallType::Log ? 1 : 0);
        if (expr.closed)
            fence(MathDsl::GroupEnd);
        else
            missing();
        end();
    }

    void render(const Expression& expr)
    {
        switch (expr.kind) {
        case Expression::Text:
            token("mtext", expr.text);
            break;
        case Expression::Number:
            number(expr.text);
            break;
        case Expression::Identifier:
            identifier(expr.text == QLatin1String("pi") && m_evaluator.isBuiltInVariable(expr.text)
                           ? QString(UnicodeChars::Pi) : expr.text);
            break;
        case Expression::UnitName:
            identifier(expr.text, "unit");
            break;
        case Expression::Missing:
            missing();
            break;
        case Expression::Prefix:
        case Expression::Postfix:
            start("mrow");
            if (expr.kind == Expression::Prefix)
                op(operatorText(expr));
            render(expr.children.constFirst());
            if (expr.kind == Expression::Postfix)
                op(operatorText(expr));
            end();
            break;
        case Expression::Binary:
            binary(expr);
            break;
        case Expression::Group:
            delimited(expr, MathDsl::GroupStart, MathDsl::GroupEnd);
            break;
        case Expression::Unit:
            delimited(expr, MathDsl::UnitStart, MathDsl::UnitEnd);
            break;
        case Expression::Quantity:
            start("mrow");
            render(expr.children[0]);
            space();
            render(expr.children[1]);
            end();
            break;
        case Expression::List:
            list(expr);
            break;
        case Expression::Call:
            call(expr);
            break;
        case Expression::Sequence:
            start("mrow");
            for (const Expression& child : expr.children)
                render(child);
            end();
            break;
        }
    }

    QXmlStreamWriter& m_writer;
    const Evaluator& m_evaluator;
    bool m_styleClasses;
};

// The markup has no encoding declaration, and some programs read pasted text
// with a legacy encoding. Characters outside ASCII only occur in text and
// attribute values, so character references can replace them there.
QString asciiXml(const QString& xml)
{
    QString ascii;
    ascii.reserve(xml.size());
    for (const char32_t code : xml.toUcs4()) {
        if (code < 0x80)
            ascii += QChar(code);
        else
            ascii += QStringLiteral("&#x%1;").arg(QString::number(code, 16).toUpper());
    }
    return ascii;
}

template<typename Lines, typename Write>
QString mathElement(const Lines& lines, const Evaluator& evaluator, Write write)
{
    if (lines.isEmpty())
        return {};
    QString xml;
    QXmlStreamWriter writer(&xml);
    writer.setAutoFormatting(true);
    MathWriter math(writer, evaluator, false);
    write(math, lines);
    return asciiXml(xml.trimmed());
}

} // namespace

QString MathExport::calculationMathMl(const QStringList& lines, const Evaluator& evaluator)
{
    return mathElement(parseCalculation(lines, evaluator), evaluator,
                       [](MathWriter& math, const QList<PrintedLine>& calculation) {
                           math.calculation(calculation);
                       });
}

QString MathExport::expressionMathMl(const QStringList& lines, const Evaluator& evaluator)
{
    return mathElement(parseLines(lines, evaluator), evaluator,
                       [](MathWriter& math, const QList<Expression>& expressions) {
                           math.stack(expressions);
                       });
}

void MathExport::writeStyledMathMl(QXmlStreamWriter& writer, const QString& line, bool result,
                                   const Evaluator& evaluator)
{
    MathWriter(writer, evaluator).styled(line, result);
}

void MathExport::writeStyledCalculationMathMl(QXmlStreamWriter& writer, const QStringList& lines,
                                              const Evaluator& evaluator)
{
    MathWriter(writer, evaluator).styledCalculation(lines);
}
