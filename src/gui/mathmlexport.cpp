// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/resultdisplay.h"

#include "core/evaluator.h"
#include "core/mathdsl.h"
#include "core/regexpatterns.h"
#include "core/session.h"
#include "core/unicodechars.h"
#include "gui/mathpreviewexpression.h"
#include "gui/syntaxhighlighter.h"

#include <QLocale>
#include <QRegularExpression>
#include <QXmlStreamWriter>

#include <algorithm>

namespace {

using namespace MathPreview;

QString xmlText(QString text)
{
    static const QRegularExpression invalid(
        QStringLiteral(R"([\x{0}-\x{8}\x{B}\x{C}\x{E}-\x{1F}\x{FFFE}\x{FFFF}])"));
    text.replace(invalid, QString(QChar::ReplacementCharacter));
    return text;
}

QString stylesheet(const SyntaxHighlighter* theme)
{
    QString css = QStringLiteral(R"CSS(
body {
    box-sizing: border-box;
    max-width: 65rem;
    margin: 0 auto;
    padding: 1.5rem clamp(1rem, 4vw, 3rem);
    background: var(--background, white);
    color: var(--result, #181818);
    font: 1rem/1.5 system-ui, sans-serif;
}
h1 { margin: 0 0 1.25rem; font-size: 1.4rem; overflow-wrap: anywhere; }
article {
    padding: .75rem 0;
    border-block-start: 1px solid currentColor;
    border-color: color-mix(in srgb, currentColor 25%, transparent);
}
math { margin: 0; font-size: 1.3em; }
.math-line { overflow: auto hidden; padding-block: .35rem; }
.comment { margin: .35rem 0; white-space: pre-wrap; overflow-wrap: anywhere; }
@media print {
    body { max-width: none; padding: 0; }
    article { break-inside: avoid; }
    .math-line { overflow: visible; }
}
)CSS");
    if (!theme)
        return css;

    css += QStringLiteral(":root {\n");
    for (const auto& role : ColorScheme::roleNames())
        css += QStringLiteral("    --") + role.first + QStringLiteral(": ")
            + theme->colorForRole(role.second).name() + QStringLiteral(";\n");
    css += QStringLiteral(R"CSS(}
.expression mn { color: var(--number); }
.expression mi { color: var(--variable); }
.expression mo { color: var(--operator); }
.expression .delimiter { color: var(--parens); }
.expression .function { color: var(--function); }
.expression .unit { color: var(--unit); }
.comment { color: var(--comment); }
)CSS");
    return css;
}

QString commentText(const QString& line)
{
    const qsizetype start = line.indexOf(MathDsl::CommentSep);
    return start < 0 ? QString() : line.mid(start);
}

QString withoutComment(const QString& line)
{
    return line.section(MathDsl::CommentSep, 0, 0).trimmed();
}

bool containsUnitName(const Expression& expr)
{
    return expr.kind == Expression::UnitName
        || std::any_of(expr.children.begin(), expr.children.end(), containsUnitName);
}

Expression parsePrintedMath(QString text, const Evaluator& evaluator)
{
    // Printed symbolic results use compact roots such as √2 and √π.
    static const QRegularExpression compactRoot(
        QStringLiteral(R"(([%1%2])([\p{L}_][\p{L}\p{Nd}_]*|[0-9]+(?:[.,][0-9]+)?(?:[eE][+−-]?[0-9]+)?))")
            .arg(QString(UnicodeChars::SquareRoot), QString(UnicodeChars::CubeRoot)));
    text.replace(compactRoot, QStringLiteral(R"(\1(\2))"));
    return parse(text, evaluator);
}

class MathWriter
{
public:
    MathWriter(QXmlStreamWriter& writer, const Evaluator& evaluator)
        : m_writer(writer), m_evaluator(evaluator)
    {}

    void line(QString text, bool result)
    {
        start("div");
        attribute("class", QStringLiteral("math-line"));
        start("math");
        m_writer.writeDefaultNamespace(QStringLiteral("http://www.w3.org/1998/Math/MathML"));
        attribute("display", QStringLiteral("block"));
        attribute("dir", QStringLiteral("ltr"));
        attribute("class", result ? QStringLiteral("result") : QStringLiteral("expression"));
        start("mrow");
        if (result && (text.front() == MathDsl::Equals || text.front() == MathDsl::Approximate)) {
            op(QString(text.front()));
            text = text.mid(1).trimmed();
        }
        if (!result || !renderResultWithUnit(text))
            render(parsePrintedMath(text, m_evaluator));
        end();
        end();
        end();
    }

private:
    void start(const char* name) { m_writer.writeStartElement(QLatin1String(name)); }
    void end() { m_writer.writeEndElement(); }
    void attribute(const char* name, const QString& value) { m_writer.writeAttribute(QLatin1String(name), value); }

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
            attribute("class", QLatin1String(role));
        }
        m_writer.writeCharacters(xmlText(text));
        end();
    }

    void fence(QChar symbol)
    {
        start("mo");
        attribute("class", QStringLiteral("delimiter"));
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
        op(QString(MathDsl::MulCrossOp));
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
            symbol = QString(left.kind == Expression::Number && right.kind == Expression::Number
                                 ? MathDsl::MulCrossOp : MathDsl::MulDotOp);
        op(symbol);
        render(right);
        end();
    }

    bool renderResultWithUnit(const QString& text)
    {
        const qsizetype split = text.lastIndexOf(MathDsl::QuantSp);
        if (split <= 0 || split == text.size() - 1)
            return false;
        const QString suffix = text.mid(split + 1);
        if (suffix.startsWith(MathDsl::UnitStart))
            return false;
        const Expression unit = parse(MathDsl::UnitStart + suffix + MathDsl::UnitEnd, m_evaluator);
        if (unit.kind != Expression::Unit || !unit.closed || unit.children.size() != 1
            || !containsUnitName(unit))
            return false;
        render(parsePrintedMath(text.left(split).trimmed(), m_evaluator));
        space();
        render(unit.children.constFirst());
        return true;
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
            identifier(expr.text, "function");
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
};

} // namespace

QString ResultDisplay::exportMathMl(bool useCurrentTheme) const
{
    if (!m_session)
        return {};

    QString html;
    QXmlStreamWriter writer(&html);
    writer.setAutoFormatting(true);
    writer.writeDTD(QStringLiteral("<!DOCTYPE html>"));
    writer.writeStartElement(QStringLiteral("html"));
    writer.writeAttribute(QStringLiteral("lang"), QLocale().bcp47Name());
    writer.writeStartElement(QStringLiteral("head"));
    writer.writeEmptyElement(QStringLiteral("meta"));
    writer.writeAttribute(QStringLiteral("charset"), QStringLiteral("utf-8"));
    writer.writeEmptyElement(QStringLiteral("meta"));
    writer.writeAttribute(QStringLiteral("name"), QStringLiteral("viewport"));
    writer.writeAttribute(QStringLiteral("content"), QStringLiteral("width=device-width, initial-scale=1"));
    const QString title = xmlText(m_session->name());
    writer.writeTextElement(QStringLiteral("title"), title);
    writer.writeTextElement(QStringLiteral("style"), stylesheet(useCurrentTheme ? m_highlighter : nullptr));
    writer.writeEndElement();
    writer.writeStartElement(QStringLiteral("body"));
    writer.writeStartElement(QStringLiteral("main"));
    writer.writeTextElement(QStringLiteral("h1"), title);

    MathWriter math(writer, *m_session->evaluator());
    const int count = m_session->historySize();
    for (int index = 0; index < count; ++index) {
        const HistoryEntry& entry = m_session->historyEntryAtRef(index);
        const QString source = entry.expr();
        const QStringList lines = Evaluator::isCommentOnlyExpression(source)
            ? QStringList{source} : historyLinesForExport(entry);
        bool startedArticle = false;
        for (qsizetype lineIndex = 0; lineIndex < lines.size(); ++lineIndex) {
            const QString& line = lines[lineIndex];
            const QString formula = withoutComment(line);
            QString comment = lineIndex == 0 ? commentText(source) : QString();
            if (comment.isEmpty())
                comment = commentText(line);
            if (formula.isEmpty() && comment.isEmpty())
                continue;
            if (!startedArticle) {
                writer.writeStartElement(QStringLiteral("article"));
                startedArticle = true;
            }
            if (!formula.isEmpty())
                math.line(formula, lineIndex > 0);
            if (!comment.isEmpty()) {
                writer.writeStartElement(QStringLiteral("p"));
                writer.writeAttribute(QStringLiteral("class"), QStringLiteral("comment"));
                writer.writeCharacters(xmlText(comment));
                writer.writeEndElement();
            }
        }
        if (startedArticle)
            writer.writeEndElement();
    }
    writer.writeEndDocument();
    return html;
}
