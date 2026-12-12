// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTSTRIPS_H
#define GUI_PLOTSTRIPS_H

#include <QPainterPath>
#include <QRectF>
#include <QTransform>

#include <vector>

// Fills large paths in narrow upright strips, with the same pixels as filling
// them whole.
//
// To smooth the edges of a path, Qt keeps the pixels that they touch in each
// row in a sorted list, which it searches from its start for each one. Where
// hundreds of edges cross a row, as in a region with many lobes, nearly all
// the time goes into that search. A strip only has the few pixels of its own.
//
// Each strip gets the edges that touch it, unchanged, so that they cover its
// pixels as before. Only long straight edges end a little past the strip,
// where rounding can move them by a small part of a pixel. Between two of
// them, the path runs on one side of the strip, where only how far up or down
// it goes counts, so one upright line replaces all of it. The strips can be
// painted one at a time, with other work between them.
namespace PlotStrips {

struct Strip {
    QPainterPath path;
    // To paint the path in, as a part of any other clip.
    QRectF clip;
};

// Paths with fewer elements gain nothing. Neither do larger ones with few
// edges in each row, such as a smooth circle.
constexpr int minElements = 2000;

// The strips of the path that meet the visible rectangle, for a painter with
// this device transform. A single one with the whole path where that takes as
// little time, or where the strips would not line up with the pixels.
std::vector<Strip> split(const QPainterPath& path, const QTransform& device, const QRectF& visible);

}

#endif
