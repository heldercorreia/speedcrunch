// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_MATHPREVIEWEXPRESSION_H
#define GUI_MATHPREVIEWEXPRESSION_H

#include <QList>
#include <QString>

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

} // namespace MathPreview

#endif
