// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_MATHPREVIEWLAYOUT_H
#define GUI_MATHPREVIEWLAYOUT_H

#include <QPointF>
#include <QSizeF>
#include <QStringList>

#include <memory>

class Evaluator;
class QFont;
class QPainter;

namespace MathPreview {

class Layout
{
public:
    enum class Lines {
        // Typed expressions, centered one below the other.
        Typed,
        // Lines of a calculation as the result display prints them: the
        // expression, then results that start with = or ≈. The first result
        // follows the expression, and each later result starts a new row,
        // aligned at its sign.
        Calculation,
        // The expression and all its results on one row.
        InlineCalculation
    };

    Layout(const QStringList& lines, const Evaluator&, const QFont& fallback, int pixelSize,
           Lines kind = Lines::Typed);
    ~Layout();

    QSizeF size() const;
    void paint(QPainter&, QPointF topLeft) const;

private:
    struct Data;
    std::unique_ptr<Data> m_data;
};

// Whether STIX Two Math can be used: the copy in the app, or the font on the
// system when the app is built without it.
bool hasMathFont();

} // namespace MathPreview

#endif
