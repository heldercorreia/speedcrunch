// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/format/factoredformformat.h"

#include "base/mathdsl.h"
#include "base/regexpatterns.h"
#include "base/unicodechars.h"
#include "core/evaluator/evaluator.h"
#include "core/settings/settings.h"
#include "math/algebra/factoredform.h"

#include <QCoreApplication>
#include <QStringList>

namespace {

class Text {
    Q_DECLARE_TR_FUNCTIONS(FactoredFormFormat)
};

// Long numbers are shortened in the note; the result line has them whole.
QString shortened(const QString& base)
{
    constexpr int Keep = 8;
    if (base.size() <= 3 * Keep)
        return base;
    return base.left(Keep) + UnicodeChars::HorizontalEllipsis + base.right(Keep);
}

QString joined(const QStringList& bases)
{
    QStringList parts;
    for (const QString& base : bases)
        parts.append(shortened(base));
    return parts.join(QStringLiteral(", "));
}

} // namespace

QString FactoredFormFormat::text(const FactoredForm& form, const Evaluator* evaluator)
{
    QString expression = form.expression();
    // The imaginary unit follows the setting, as in numeric results.
    const QChar unit = QLatin1Char(Settings::instance()->imaginaryUnit);
    if (unit != QLatin1Char('i'))
        expression.replace(RegExpPatterns::imaginaryUnitName(), QString(unit));
    return Evaluator::formatInterpretedExpressionForDisplay(expression, evaluator);
}

QString FactoredFormFormat::note(const FactoredForm& form)
{
    QStringList parts;
    const QStringList composite = form.basesWithStatus(FactoredForm::Status::Composite);
    if (!composite.isEmpty()) {
        parts.append(Text::tr("incomplete: %n composite factor(s) not split in time (%1)", nullptr,
                              int(composite.size()))
                         .arg(joined(composite)));
    }
    const QStringList probable = form.basesWithStatus(FactoredForm::Status::ProbablePrime);
    if (!probable.isEmpty()) {
        parts.append(Text::tr("%n probable prime(s) without a proof (%1)", nullptr, int(probable.size()))
                         .arg(joined(probable)));
    }
    const QStringList unresolved = form.basesWithStatus(FactoredForm::Status::Unresolved);
    if (!unresolved.isEmpty()) {
        parts.append(Text::tr("incomplete: %n factor(s) not proven irreducible", nullptr,
                              int(unresolved.size())));
    }
    if (parts.isEmpty())
        return QString();
    return QString(MathDsl::CommentSep) + UnicodeChars::Space + parts.join(QStringLiteral("; "));
}
