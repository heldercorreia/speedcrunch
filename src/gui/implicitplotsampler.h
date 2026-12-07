// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_IMPLICITPLOTSAMPLER_H
#define GUI_IMPLICITPLOTSAMPLER_H

#include "gui/plotsampler.h"

#include <QHash>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QSet>
#include <QSizeF>
#include <QVector>

#include <functional>
#include <optional>

// Traces the curve F(x, y) = 0 for a plot view, such as the curve of the
// equation x^2 + y^2 = 1 with F = x^2 + y^2 - 1. Each step evaluates at most
// one point, so the caller can spread the work over several event loop passes.
//
// F is first sampled on a grid of cells tied to the axes, 8 to 16 pixels wide
// and high, so panning and zooming by powers of two reuse earlier values. X
// and Y have their own cell sizes, so each axis can have its own scale. A
// cell is split in four where F changes sign, where its second differences
// could take it to zero between the samples, or next to a point without a
// value. All such cells are split one level at a time, until they are at
// most a pixel wide and high, or the next level would cost more evaluations
// than a pass can make. Marching squares then joins the points where F
// changes sign along the edges of these cells. In an ambiguous cell, with
// the same sign on opposite corners, F at the saddle tells which corners
// join, or that the curve crosses itself there. Where cells stay bigger than
// asked for, an edge between corners of the same sign can still hide two
// sign changes, as where the curve crosses itself close to the edge. Such an
// edge is checked in the middle and at the lowest point of a parabola
// through its samples, and split where F changes sign.
//
// Before a sign change counts, its edge is halved until F looks straight
// there. Across a pole the middle lies past both ends again and again, and
// across a jump the change stays the same, so neither gives a point of the
// curve. Toward a point without a value, the edge is halved until F changes
// sign or the domain ends. Where F does not change sign but its samples have
// a minimum close to zero, as for x^2 + y^2 = 0 or (y - x)^2 = 0, the
// minimum is followed between the samples, and kept if F reaches zero there.
//
// Where F is exactly zero at the corners and the center of a cell, as
// everywhere for 0 = 0 or x/x = 1, the cell is part of an area of solutions.
// It is not split further, and its edges draw no lines. Only exact zeros
// count, so multiplying F by a constant other than zero gives the same
// curve, and a tiny value such as in 1e-30 = 0 is no solution.
//
// For an inequality, F < 0 or F <= 0, the curve is the boundary of the
// region. Cells where F has the matching sign at the corners and the center,
// far from the boundary, fill the region the same way. Cells of the last
// level that the boundary crosses fill the part on its side, cut along the
// curve. Cells next to a point without a value stay empty, because the edge
// of the domain lies somewhere between the samples.
class Quantity;

class ImplicitPlotSampler {
public:
    using Viewport = PlotSampler::Viewport;
    // Gives F at (x, y) as PlotSampler::Function does for a function of x.
    using Function = std::function<std::optional<double>(double x, double y)>;

    struct Point {
        double x;
        double y;
        bool operator==(const Point& other) const { return x == other.x && y == other.y; }
    };

    // What a pass fills besides the curve F = 0: where F is zero everywhere,
    // as for an equation, or where F is negative, or not positive, as for
    // the inequalities F < 0 and F <= 0.
    enum class Region { Zero, Negative, NotPositive };

    // The first grid has cells at most this many pixels wide and high.
    static constexpr double baseCellPx = 16;
    // Full passes split cells down to this size, and rough passes to a
    // coarser one that shows the curve sooner.
    static constexpr double fineCellPx = 1;
    static constexpr double roughCellPx = 4;

    // The most evaluations a pass can make for a graph of this size.
    static qsizetype maxEvaluations(double width, double height);
    // A value of F as a mantissa and a power of ten, so that values past the
    // range of a double keep their size. The mantissa is zero, NaN where F
    // has no real value, or at least 1 and less than 10 in size.
    struct WideValue {
        double mantissa = 0;
        int exponent = 0;
    };
    // F from an evaluation result, with the checks of PlotSampler::valueOf.
    static WideValue wideValueOf(const Quantity& result);

    // Turns the wide values of one pass into doubles, all divided by the
    // same power of ten: that of the first value other than zero. F only
    // matters up to a positive factor, so 1e400 * (x^2 + y^2 - 1) = 0 draws
    // the same curve as x^2 + y^2 = 1. Values more than about 300 powers of
    // ten above or below that first value keep only their sign, as
    // infinities or as the smallest double, which no longer tell how far
    // they are from zero. Which values lose their size depends on that
    // reference, not only on the range of all values: a range under 600
    // powers of ten still loses some when the first value lies near one end.
    // A value that is not zero never becomes zero.
    class Scale {
    public:
        double operator()(const WideValue& value);

    private:
        std::optional<int> m_exponent;
    };

    void start(const Viewport& view, double cellPx = fineCellPx, Region region = Region::Zero);
    // Lowers the number of evaluations the pass can make, such as for an F
    // that takes long to evaluate. Later levels then stop at bigger cells.
    void setEvaluationLimit(qsizetype limit);
    bool atEnd() const;
    // Evaluates the next point. Returns false if the function stopped.
    bool step(const Function& function);

    qsizetype evaluations() const { return m_evaluations; }
    // Width and height of the smallest cells, in pixels.
    QSizeF cellSize() const;
    // Whether F has a finite value somewhere in the view.
    bool hasValue() const { return m_hasValue; }
    // Whether the pass ran out of evaluations before it checked all places
    // where the curve could be, so that parts of it may be missing. A
    // complete pass checked all the places its samples point to, but can
    // still miss solutions between them.
    bool incomplete() const { return m_incomplete; }
    // Whether values too large for a double, which keep only their sign,
    // hid where some sign changes lie, so that parts of the curve may be
    // missing.
    bool overflow() const { return m_overflow; }
    // Whether the evaluations a pass can make kept its cells more than twice
    // as big as asked for, so that the curve shows less detail.
    bool limited() const { return m_limited; }
    // The curve as polylines in plot coordinates, each one followed by a
    // point with NaN coordinates. A polyline with a single point is a point
    // of the curve with no other points near it, such as the only point of
    // x^2 + y^2 = 0. A closed polyline ends with its first point.
    const QVector<QPointF>& curve() const { return m_curve; }
    QVector<QPointF> takeCurve();
    // Rectangles in plot coordinates where the relation holds everywhere,
    // such as all of the view for 0 = 0, or inside the circle for
    // x^2 + y^2 < 1.
    const QVector<QRectF>& areas() const { return m_areas; }
    QVector<QRectF> takeAreas();
    // The parts of the cells along the boundary of an inequality where it
    // holds, in plot coordinates. With the areas, they fill the region.
    const QVector<QPolygonF>& polygons() const { return m_polygons; }
    QVector<QPolygonF> takePolygons();

private:
    struct Cell {
        qint64 i;
        qint64 j;
        bool operator==(const Cell& other) const { return i == other.i && j == other.j; }
        friend size_t qHash(const Cell& cell, size_t seed = 0) { return qHashMulti(seed, cell.i, cell.j); }
    };

    // Identifies an end of a segment, so that segments of neighboring cells
    // join into polylines.
    struct Vertex {
        // A half edge has twice the index of its edge along the edge, plus
        // one for the half farther from the axes origin of the index.
        enum Kind : quint8 { LatticePoint, HorizontalEdge, VerticalEdge, HorizontalHalf, VerticalHalf, CellCenter,
                             Touch };
        qint64 i;
        qint64 j;
        Kind kind;
        bool operator==(const Vertex& other) const
        {
            return i == other.i && j == other.j && kind == other.kind;
        }
        friend size_t qHash(const Vertex& vertex, size_t seed = 0)
        {
            return qHashMulti(seed, vertex.i, vertex.j, int(vertex.kind));
        }
    };

    struct Crossing {
        // On the curve.
        bool found;
        // The place where F changes sign is known, also at a pole or a jump.
        bool placed;
        Vertex vertex;
        QPointF point;
    };

    struct Segment {
        Vertex a;
        QPointF pa;
        Vertex b;
        QPointF pb;
    };

    enum class Phase { Base, Areas, Split, Edges, Touches, Done };
    // Jump is a sign change without a zero, at a pole or a jump, at a known
    // place.
    enum class Status { NeedValue, Found, None, Jump };

    double xAt(qint64 i) const { return double(i) * m_xStep; }
    double yAt(qint64 j) const { return double(j) * m_yStep; }
    Point at(qint64 i, qint64 j) const { return {xAt(i), yAt(j)}; }
    std::optional<double> value(const Point& point);
    double known(qint64 i, qint64 j) const;
    bool budgetSpent() const;
    // Notes that the budget keeps the cells at the current level.
    void stayAtLevel();
    // Whether the point is known, or the budget allows evaluating it.
    // Otherwise the pass is incomplete.
    bool affordable(const Point& point);
    bool active(const double corners[4], double curvature) const;
    // Whether the relation holds where F has this value.
    bool holds(double f) const;
    // Whether a cell where the relation holds at all corners may be an area.
    bool areaCandidate(const double corners[4], bool active) const;
    // Whether a zero without a sign change shows, where F has a minimum of
    // zero, or else a maximum.
    bool showsTouch(bool minimum) const;
    void addArea(int level, const Cell& cell);
    bool onArea(qint64 i, qint64 j) const;
    bool onArea(const Vertex& vertex) const;

    void classifyBaseCells();
    void beginLevel();
    bool splitFits() const;
    bool splitCell(const Cell& cell);
    bool traceCell(const Cell& cell);
    bool pairCrossings(const Cell& cell, const Crossing crossings[], const bool found[], int count,
                       const double samples[], int sampleCount, const int after[], int partner[], bool& star,
                       Point& middle);
    void fillCell(const Crossing crossings[], int count, const double samples[], const QPointF places[],
                  int sampleCount, const int after[], const int partner[], bool star, const Point& middle);
    Status edgeCrossing(const Vertex& edge, Crossing& crossing);
    Status edgeSplit(const Vertex& edge, Point& split);
    Status halfEdgeCrossing(const Vertex& edge, int half, const Point& split, Crossing& crossing);
    bool hasSplitEdge(const Cell& cell) const;
    Status findCrossing(Point lo, double flo, Point hi, double fhi, double widthPx, Point& result);
    Status findDomainCrossing(Point defined, double fd, Point undefinedEnd, double widthPx, Point& result);
    void collectTouchCandidates();
    bool followTouch(const Cell& candidate);
    Status minimize(const Point& origin, const Point& direction, double sign, double ref,
                    double below, double at, double above, double& bestOffset, double& best);
    Status staysAboveZero(const Point& point, double sign, double best, const Point directions[2],
                          const double bends[2], bool& above);
    void linkTouches();
    void addSegment(const Vertex& a, const QPointF& pa, const Vertex& b, const QPointF& pb);
    void assemble();
    void collectAreas();

    Viewport m_view{};
    double m_xScale = 0;
    double m_yScale = 0;
    double m_xStep = 0;
    double m_yStep = 0;
    double m_xBaseStep = 0;
    double m_yBaseStep = 0;
    double m_cellPx = fineCellPx;
    int m_level = 0;
    int m_lastLevel = 0;
    qint64 m_i0 = 0;
    qint64 m_i1 = 0;
    qint64 m_j0 = 0;
    qint64 m_j1 = 0;
    Phase m_phase = Phase::Done;
    qsizetype m_index = 0;
    QVector<Cell> m_cells;
    QVector<Cell> m_nextCells;
    QHash<Point, double> m_values;
    std::optional<Point> m_request;
    qsizetype m_evaluations = 0;
    qsizetype m_maxEvaluations = 0;
    // Evaluations before the last split, and how many cells it split.
    qsizetype m_splitStart = 0;
    qsizetype m_splitCells = 0;
    bool m_hasValue = false;
    bool m_incomplete = false;
    bool m_overflow = false;
    bool m_limited = false;
    Region m_region = Region::Zero;
    // Cells where the relation holds at all corners, before their centers
    // are checked.
    QVector<Cell> m_areaCandidates;
    // Cells inside areas of solutions, by level.
    QVector<QSet<Cell>> m_areaCells;
    QHash<Vertex, Crossing> m_crossings;
    // Where an edge with the same sign at both ends changes sign, or a NaN
    // point where it does not.
    QHash<Vertex, Point> m_splits;
    QVector<Segment> m_segments;
    QVector<Cell> m_candidates;
    QHash<Cell, QPointF> m_touches;
    QVector<Cell> m_touchOrder;
    QVector<QPointF> m_curve;
    QVector<QRectF> m_areas;
    QVector<QPolygonF> m_polygons;
};

size_t qHash(const ImplicitPlotSampler::Point& point, size_t seed = 0);

#endif
