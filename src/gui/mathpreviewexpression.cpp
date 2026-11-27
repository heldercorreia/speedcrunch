// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/mathpreviewexpression.h"

#include "core/evaluator.h"
#include "core/mathdsl.h"

#include <algorithm>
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

} // namespace

Expression parse(const QString& source, const Evaluator& evaluator)
{
    if (source.size() > MaxSourceLength)
        return {Expression::Text, source, {}};
    return Parser(source, evaluator).parseLine(source);
}

} // namespace MathPreview
