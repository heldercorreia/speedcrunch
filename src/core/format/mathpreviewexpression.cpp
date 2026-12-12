// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/format/mathpreviewexpression.h"

#include "core/evaluator/evaluator.h"
#include "base/mathdsl.h"
#include "base/regexpatterns.h"
#include "core/evaluator/symboliccalculus.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace MathPreview {
namespace {

constexpr int MaxTokens = 1024;
constexpr int MaxDepth = 64;
constexpr int MaxSourceLength = 8192;

bool isPrefix(Token::Operator op)
{
    return op == Token::Addition || op == Token::Subtraction || op == Token::BitwiseLogicalNOT;
}

bool isPostfix(Token::Operator op)
{
    return op == Token::Factorial || op == Token::Percent;
}

bool startsOperand(const Token& token)
{
    return token.isOperand() || token.asOperator() == Token::AssociationStart;
}

bool endsGroup(Token::Operator op)
{
    return op == Token::AssociationEnd || op == Token::ListSeparator;
}

int bindingPower(Token::Operator op)
{
    if (op == Token::Assignment)
        return -1;
    return Token::precedence(op);
}

class Parser
{
public:
    Parser(const QString& source, const Evaluator& evaluator)
        : m_evaluator(evaluator)
    {
        const QString expanded = Evaluator::expandListBraces(Evaluator::expandSuperscriptPowers(source));
        m_tokens = evaluator.scan(expanded, &m_source);
        int sourceEnd = 0;
        for (const Token& token : std::as_const(m_tokens))
            sourceEnd = std::max(sourceEnd, token.pos() + token.size());

        // The scanner adds a unit to sexagesimal literals. Keep their typed form.
        m_tokens.removeIf([](const Token& token) { return token.size() == 0; });
        m_tokens = evaluator.resolveUnitSyntax(m_tokens, m_source);
        const QString tail = m_source.mid(sourceEnd).trimmed();
        if (!tail.isEmpty())
            m_tokens.append(Token(Token::stxUnknown, tail, sourceEnd, tail.size()));
    }

    Expression parseLine(const QString& source)
    {
        if (m_tokens.size() > MaxTokens)
            return {Expression::Text, source, {}};

        QList<Expression> parts;
        while (!atEnd() && !m_tooDeep) {
            const Token& token = peek();
            if (endsGroup(token.asOperator()))
                parts.append({Expression::Text, take().text(), {}});
            else
                parts.append(expression(bindingPower(Token::Assignment), 0));
        }

        if (m_tooDeep || parts.isEmpty())
            return {Expression::Text, source, {}};
        if (parts.size() == 1)
            return parts.takeFirst();
        return {Expression::Sequence, {}, std::move(parts)};
    }

private:
    bool atEnd() const { return m_index >= m_tokens.size(); }

    const Token& peek(int offset = 0) const
    {
        const int index = m_index + offset;
        return index < m_tokens.size() ? m_tokens.at(index) : Token::null;
    }

    const Token& take() { return m_tokens.at(m_index++); }

    bool accept(QChar symbol)
    {
        if (peek().text() != QString(symbol))
            return false;
        take();
        return true;
    }

    Expression expression(int minBindingPower, int depth)
    {
        if (depth >= MaxDepth) {
            m_tooDeep = true;
            return {Expression::Missing, {}, {}};
        }
        Expression left = operand(depth);
        const int unitBinding = Token::precedence(Token::Exponentiation) - 1;
        // Limit long left-associative chains as well as recursive groups and powers.
        int chainLength = 0;
        while (!atEnd() && !m_tooDeep && !endsGroup(peek().asOperator())) {
            if (++chainLength >= MaxDepth) {
                m_tooDeep = true;
                break;
            }
            const Token& next = peek();
            const Token::Operator op = next.asOperator();
            if (isPostfix(op)) {
                if (Token::precedence(op) < minBindingPower)
                    break;
                left = {Expression::Postfix, take().text(), {std::move(left)}};
                continue;
            }
            if (next.text() == QString(MathDsl::UnitStart)) {
                if (unitBinding < minBindingPower)
                    break;
                Expression unit = delimited(Expression::Unit, {}, MathDsl::UnitEnd, depth + 1);
                left = {Expression::Quantity, {}, {std::move(left), std::move(unit)}};
                continue;
            }

            const bool implicit = startsOperand(next);
            const Token::Operator infix = implicit ? Token::Multiplication : op;
            const int power = bindingPower(infix);
            if (power < minBindingPower || op == Token::BitwiseLogicalNOT)
                break;
            QString symbol = implicit ? QString() : take().text();
            // A completed unit conversion ends before a following sum or difference.
            int rightBindingPower = power + 1;
            if (infix == Token::Exponentiation)
                rightBindingPower = power;
            else if (infix == Token::UnitConversion)
                rightBindingPower = Token::precedence(Token::Addition) + 1;
            Expression right = expression(rightBindingPower, depth + 1);
            left = {Expression::Binary, std::move(symbol), {std::move(left), std::move(right)}};
        }
        return left;
    }

    Expression operand(int depth)
    {
        if (atEnd() || endsGroup(peek().asOperator()))
            return {Expression::Missing, {}, {}};

        const Token& token = peek();
        const QString text = token.text();
        if (text == QString(MathDsl::GroupStart))
            return delimited(Expression::Group, {}, MathDsl::GroupEnd, depth + 1);
        if (text == QString(MathDsl::UnitStart))
            return delimited(Expression::Unit, {}, MathDsl::UnitEnd, depth + 1);

        take();
        if (isPrefix(token.asOperator())) {
            return {Expression::Prefix, text,
                {expression(Token::precedence(Token::Multiplication) + 1, depth + 1)}};
        }
        if (token.isNumber()) {
            const QString spelling = m_source.mid(token.pos(), token.size()).trimmed();
            return {Expression::Number, spelling, {}};
        }
        if (token.isIdentifier())
            return identifier(text, depth);
        if (token.isExplicitVariable())
            return {Expression::Identifier, text, {}};
        if (token.isUnitIdentifier())
            return {Expression::UnitName, text, {}};
        return {Expression::Text, text, {}};
    }

    Expression identifier(const QString& name, int depth)
    {
        if (peek().text() == QString(MathDsl::GroupStart)) {
            const Expression::Kind kind = name.compare(QLatin1String("list"), Qt::CaseInsensitive) == 0
                ? Expression::List : Expression::Call;
            return delimited(kind, name, MathDsl::GroupEnd, depth + 1);
        }

        // Both f^2(x) and f²(x) apply the power to the function result.
        const int exponentLength = functionExponentLength();
        if (exponentLength > 0) {
            const QString power = take().text();
            const int start = m_index;
            QString exponent;
            while (m_index < start + exponentLength)
                exponent += take().text();
            if (exponent.startsWith(MathDsl::GroupStart))
                exponent = exponent.mid(1, exponent.size() - 2);
            Expression call = delimited(Expression::Call, name, MathDsl::GroupEnd, depth + 1);
            Expression value{Expression::Number, exponent, {}};
            return {Expression::Binary, power, {std::move(call), std::move(value)}};
        }
        const bool knownFunction = FunctionRepo::instance()->find(name) || m_evaluator.hasUserFunction(name);
        if (knownFunction && (startsOperand(peek()) || isPrefix(peek().asOperator()))) {
            return {Expression::Call, name,
                {expression(Token::precedence(Token::Function) + 1, depth + 1)}};
        }
        return {Expression::Identifier, name, {}};
    }

    int functionExponentLength() const
    {
        if (peek().asOperator() != Token::Exponentiation)
            return 0;
        int pos = 1;
        const bool grouped = peek(pos).text() == QString(MathDsl::GroupStart);
        if (grouped)
            ++pos;
        if (peek(pos).asOperator() == Token::Addition || peek(pos).asOperator() == Token::Subtraction)
            ++pos;
        const QString digits = peek(pos).text();
        if (!peek(pos).isNumber() || digits.isEmpty()
            || !std::all_of(digits.begin(), digits.end(), [](QChar ch) { return ch.isDigit(); }))
            return 0;
        ++pos;
        if (grouped && peek(pos++).text() != QString(MathDsl::GroupEnd))
            return 0;
        return peek(pos).text() == QString(MathDsl::GroupStart) ? pos - 1 : 0;
    }

    Expression delimited(Expression::Kind kind, const QString& name, QChar close, int depth)
    {
        take();
        Expression result{kind, name, {}};
        if (accept(close))
            return result;
        do {
            result.children.append(expression(bindingPower(Token::Assignment), depth));
        } while (!m_tooDeep && accept(MathDsl::FunArgSep));
        result.closed = accept(close);
        return result;
    }

    const Evaluator& m_evaluator;
    QString m_source;
    Tokens m_tokens;
    int m_index = 0;
    bool m_tooDeep = false;
};

Expression sumOfSquares(const QList<Expression>& args, qsizetype first, qsizetype end)
{
    // Keep the expression tree shallow even when hypot has many arguments.
    if (end - first > 1) {
        const qsizetype middle = first + (end - first + 1) / 2;
        return {Expression::Binary, QString(MathDsl::AddOp),
                {sumOfSquares(args, first, middle), sumOfSquares(args, middle, end)}};
    }

    Expression base = args[first];
    const bool needsGrouping = base.kind == Expression::Number
        ? RegExpPatterns::decimalScientificLiteral().match(base.text).hasMatch()
        : base.kind != Expression::Identifier && base.kind != Expression::Group
            && base.kind != Expression::Missing;
    if (needsGrouping)
        base = {Expression::Group, {}, {std::move(base)}};
    return {Expression::Binary, QString(MathDsl::PowOp),
            {std::move(base), {Expression::Number, QString(MathDsl::Dig2), {}}}};
}

bool containsUnitName(const Expression& expr)
{
    return expr.kind == Expression::UnitName
        || std::any_of(expr.children.begin(), expr.children.end(), containsUnitName);
}

Expression parsePrintedMath(QString text, const Evaluator& evaluator)
{
    // Printed symbolic results use compact roots such as √2 and √π.
    text.replace(RegExpPatterns::compactRootOperand(), QStringLiteral(R"(\1(\2))"));
    return parse(text, evaluator);
}

std::optional<Expression> printedQuantity(const QString& text, const Evaluator& evaluator)
{
    const qsizetype split = text.lastIndexOf(MathDsl::QuantSp);
    if (split <= 0 || split == text.size() - 1)
        return std::nullopt;
    const QString suffix = text.mid(split + 1);
    if (suffix.startsWith(MathDsl::UnitStart))
        return std::nullopt;
    Expression unit = parse(MathDsl::UnitStart + suffix + MathDsl::UnitEnd, evaluator);
    if (unit.kind != Expression::Unit || !unit.closed || unit.children.size() != 1
        || !containsUnitName(unit))
        return std::nullopt;
    return Expression{Expression::Quantity, {},
                      {parsePrintedMath(text.left(split).trimmed(), evaluator), unit.children.takeFirst()}};
}

} // namespace

Expression parse(const QString& source, const Evaluator& evaluator)
{
    if (source.size() > MaxSourceLength)
        return {Expression::Text, source, {}};
    return Parser(source, evaluator).parseLine(source);
}

QString withoutComment(const QString& line)
{
    return line.section(MathDsl::CommentSep, 0, 0).trimmed();
}

QString commentText(const QString& line)
{
    const qsizetype start = line.indexOf(MathDsl::CommentSep);
    return start < 0 ? QString() : line.mid(start);
}

QString noteText(const QString& comment)
{
    QString note = comment.trimmed();
    if (note.startsWith(MathDsl::CommentSep))
        note.remove(0, 1);
    return note.trimmed();
}

QList<Expression> parseLines(const QStringList& lines, const Evaluator& evaluator)
{
    QList<Expression> parsed;
    for (const QString& line : lines) {
        const QString formula = withoutComment(line);
        if (!formula.isEmpty())
            parsed.append(parse(formula, evaluator));
    }
    return parsed;
}

PrintedLine parsePrintedLine(const QString& line, bool result, const Evaluator& evaluator)
{
    QString text = withoutComment(line);
    QChar relation;
    if (result && !text.isEmpty() && (text.front() == MathDsl::Equals || text.front() == MathDsl::Approximate)) {
        relation = text.front();
        text = text.mid(1).trimmed();
    }
    if (result) {
        if (auto quantity = printedQuantity(text, evaluator))
            return {relation, std::move(*quantity)};
    }
    return {relation, parsePrintedMath(text, evaluator)};
}

QList<PrintedLine> parseCalculation(const QStringList& lines, const Evaluator& evaluator)
{
    QList<PrintedLine> parsed;
    for (qsizetype index = 0; index < lines.size(); ++index) {
        if (!withoutComment(lines[index]).isEmpty())
            parsed.append(parsePrintedLine(lines[index], index > 0, evaluator));
    }
    return parsed;
}

const Expression& ungroup(const Expression& expr)
{
    if (expr.kind == Expression::Group && expr.closed && expr.children.size() == 1)
        return ungroup(expr.children.constFirst());
    return expr;
}

QString operatorText(const Expression& expr)
{
    switch (Token(Token::stxOperator, expr.text).asOperator()) {
    case Token::Subtraction:
        return QString(MathDsl::SubOp);
    case Token::UnitConversion:
        return QString(MathDsl::TransOp);
    default:
        return expr.text;
    }
}

bool needsOperatorBodyGrouping(const Expression& expr)
{
    const Token::Operator op = Token(Token::stxOperator, expr.text).asOperator();
    return expr.kind == Expression::Binary && op != Token::Invalid
        && Token::precedence(op) <= Token::precedence(Token::Addition);
}

int matrixColumnCount(const Expression& expr)
{
    const auto& rows = expr.children;
    if (rows.isEmpty())
        return 0;
    const int columns = rows.constFirst().children.size();
    const bool matrix = std::all_of(rows.begin(), rows.end(), [columns](const Expression& row) {
        return row.kind == Expression::List && row.closed && row.children.size() == columns;
    });
    return matrix ? columns : 0;
}

CallType callType(const Expression& expr)
{
    const Function* function = FunctionRepo::instance()->find(expr.text);
    if (!function)
        return CallType::Function;

    struct Entry {
        const char* name;
        CallType type;
        int minArgs;
        int maxArgs;
    };
    static constexpr Entry entries[] = {
        {"list", CallType::List, 0, std::numeric_limits<int>::max()},
        {"sqrt", CallType::SquareRoot, 0, 1},
        {"cbrt", CallType::CubeRoot, 0, 1},
        {"root", CallType::Root, 0, 2},
        {"hypot", CallType::Hypot, 2, std::numeric_limits<int>::max()},
        {"exp", CallType::Exponential, 0, 1},
        {"abs", CallType::Absolute, 0, 1},
        {"norm", CallType::Norm, 0, 1},
        {"integrate", CallType::Integral, 1, 4},
        {"diff", CallType::Derivative, 1, 3},
        {"lim", CallType::Limit, 2, 4},
        {"sum", CallType::Summation, 3, 3},
        {"sum", CallType::ListSum, 0, std::numeric_limits<int>::max()},
        {"prod", CallType::Product, 3, 3},
        {"prod", CallType::ListProduct, 0, std::numeric_limits<int>::max()},
        {"log", CallType::Log, 2, 2},
        {"log2", CallType::Log2, 1, 1},
        {"log10", CallType::Log10, 1, 1}
    };
    for (const Entry& entry : entries) {
        if (function->identifier() == QLatin1String(entry.name)
            && expr.children.size() >= entry.minArgs && expr.children.size() <= entry.maxArgs) {
            return entry.type;
        }
    }
    return CallType::Function;
}

QChar functionSymbol(const Expression& call)
{
    const Function* function = FunctionRepo::instance()->find(call.text);
    if (!function)
        return QChar();
    if (function->identifier() == QLatin1String("zeta"))
        return UnicodeChars::GreekSmallLetterZeta;
    if (function->identifier() == QLatin1String("eta"))
        return UnicodeChars::GreekSmallLetterEta;
    return QChar();
}

QString typesetFunctionName(const Expression& call)
{
    // The lookup ignores case and finds aliases, so REAL(z) and re(z) are
    // both Re(z).
    const Function* function = FunctionRepo::instance()->find(call.text);
    if (!function)
        return call.text;
    if (function->identifier() == QLatin1String("real"))
        return QStringLiteral("Re");
    if (function->identifier() == QLatin1String("imag"))
        return QStringLiteral("Im");
    return call.text;
}

bool isLargeOperator(const Expression& expr)
{
    if (expr.kind != Expression::Call)
        return false;
    const CallType type = callType(expr);
    return type == CallType::Integral || type == CallType::Derivative
        || type == CallType::Limit || type == CallType::Summation || type == CallType::Product
        || type == CallType::ListSum || type == CallType::ListProduct;
}

QChar largeOperatorSymbol(CallType type)
{
    return type == CallType::Product || type == CallType::ListProduct ? UnicodeChars::Product
                                                                       : UnicodeChars::Summation;
}

Expression hypotRadicand(const QList<Expression>& args)
{
    Q_ASSERT(args.size() >= 2);
    return sumOfSquares(args, 0, args.size());
}

std::optional<FractionParts> fractionParts(const Expression& division)
{
    const Expression& left = division.children[0];
    const Expression& right = division.children[1];
    const bool hasPrefix = right.kind == Expression::Prefix;
    const Expression& typedDenominator = hasPrefix ? right.children[0] : right;
    if (typedDenominator.kind != Expression::Quantity)
        return FractionParts{ungroup(left), ungroup(right)};

    // An ungrouped unit on the divisor can apply to the quotient.
    const Expression& numerator = ungroup(left);
    const Token::Operator sign = Token(Token::stxOperator, numerator.text).asOperator();
    const bool signedLiteral = numerator.kind == Expression::Prefix
        && (sign == Token::Addition || sign == Token::Subtraction)
        && ungroup(numerator.children.constFirst()).kind == Expression::Number;
    if (numerator.kind != Expression::Number && !signedLiteral)
        return std::nullopt;

    Expression denominator = typedDenominator.children[0];
    if (hasPrefix)
        denominator = {Expression::Prefix, right.text, {std::move(denominator)}};
    return FractionParts{numerator, std::move(denominator), &typedDenominator.children[1]};
}

bool isCalculusVariable(const Expression& expr, const Evaluator& evaluator)
{
    return expr.kind == Expression::Identifier && expr.text != QLatin1String("ans")
        && expr.text != QString(UnicodeChars::Infinity) && !evaluator.isBuiltInVariable(expr.text)
        && !FunctionRepo::instance()->find(expr.text) && !evaluator.hasUserFunction(expr.text);
}

bool isUnboundInfinity(const Expression& expr, const Evaluator& evaluator)
{
    return expr.kind == Expression::Identifier && SymbolicCalculus::isNamedInfinity(expr.text)
        && !evaluator.hasVariable(expr.text);
}

namespace {

void collectVariables(const Expression& expr, const Evaluator& evaluator, QSet<QString>& names)
{
    if (isCalculusVariable(expr, evaluator))
        names.insert(expr.text);
    for (const Expression& child : expr.children)
        collectVariables(child, evaluator, names);
}

QString approachDirection(const Expression& value)
{
    const Expression& direction = ungroup(value);
    if (direction.kind == Expression::Number) {
        if (direction.text == QLatin1String("1"))
            return QString(MathDsl::AddOp);
        if (direction.text == QLatin1String("0"))
            return QStringLiteral("");
    }
    if (direction.kind == Expression::Prefix && ungroup(direction.children[0]).kind == Expression::Number
        && ungroup(direction.children[0]).text == QLatin1String("1"))
        return operatorText(direction);
    return {};
}

} // namespace

Expression calculusVariable(const Expression& body, const Expression* specified, const Evaluator& evaluator)
{
    if (specified)
        return ungroup(*specified);
    QSet<QString> names;
    collectVariables(body, evaluator, names);
    if (names.size() == 1)
        return {Expression::Identifier, *names.constBegin(), {}};
    if (names.isEmpty())
        return {Expression::Identifier, QStringLiteral("x"), {}};
    return {Expression::Missing, {}, {}};
}

std::optional<LimitArguments> limitArguments(const QList<Expression>& args, const Evaluator& evaluator)
{
    const Expression& body = args[0];
    bool hasVariable = args.size() == 4;
    QString direction;
    if (args.size() == 3) {
        const Expression& second = ungroup(args[1]);
        direction = approachDirection(args[2]);
        hasVariable = isCalculusVariable(second, evaluator) && !isUnboundInfinity(second, evaluator);
        if (hasVariable && !direction.isNull()) {
            QSet<QString> names;
            collectVariables(body, evaluator, names);
            if (names.size() <= 1 && !names.contains(second.text))
                return std::nullopt;
        }
    }
    if (args.size() == 4)
        direction = approachDirection(args[3]);
    else if (hasVariable)
        direction = QStringLiteral("");
    if (direction.isNull() && (args.size() == 4 || (args.size() == 3 && !hasVariable)))
        return std::nullopt;

    return LimitArguments{calculusVariable(body, hasVariable ? &args[1] : nullptr, evaluator),
                          hasVariable ? 2 : 1, direction};
}

} // namespace MathPreview
