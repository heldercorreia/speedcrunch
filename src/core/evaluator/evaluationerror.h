// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CORE_EVALUATIONERROR_H
#define CORE_EVALUATIONERROR_H

#include <QString>

#include <type_traits>
#include <utility>

// The translated message of a failed evaluation, and what went wrong where
// other code needs to know it. Code must not search the message for that.
class EvaluationError {
public:
    enum class Kind {
        None,
        // Most errors. Only their message matters.
        Other,
        // A function, variable or unit that does not exist.
        UnknownName,
        // A function that the evaluator was told not to allow.
        UnavailableFunction,
        WrongArgumentCount
    };

    EvaluationError() = default;
    EvaluationError(Kind kind, QString message) : m_kind(kind), m_message(std::move(message)) {}
    // Also takes the unfinished concatenations of QStringBuilder.
    template <class Text, class = std::enable_if_t<std::is_convertible_v<Text, QString>>>
    EvaluationError(Text&& message)
        : m_message(std::forward<Text>(message))
    {
        m_kind = m_message.isEmpty() ? Kind::None : Kind::Other;
    }

    Kind kind() const { return m_kind; }
    const QString& message() const { return m_message; }
    bool isEmpty() const { return m_message.isEmpty(); }
    void clear() { *this = EvaluationError(); }

    // The same error, with the name of the function where it happened.
    EvaluationError inFunction(const QString& name) const
    {
        return {m_kind, QStringLiteral("<b>%1</b>: ").arg(name) + m_message};
    }

private:
    Kind m_kind = Kind::None;
    QString m_message;
};

#endif
