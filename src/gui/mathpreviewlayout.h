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
    Layout(const QStringList& lines, const Evaluator&, const QFont& fallback, int pixelSize);
    ~Layout();

    QSizeF size() const;
    void paint(QPainter&, QPointF topLeft) const;

private:
    struct Data;
    std::unique_ptr<Data> m_data;
};

} // namespace MathPreview

#endif
