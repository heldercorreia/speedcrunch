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
// A corner of |F| that reaches zero, as for abs(x - 1.3) = 0, which
// parabolas through the samples approach only slowly, is followed along its
// straight sides. A single point where corners along both axes meet, as for
// max(abs(x - 0.3), abs(y - 0.3)) = 0, is found only where it is a sample,
// since following one axis at a time does not reach it.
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
//
// An inequality chain, as in 0 < x <= y < 2, gives the value of each of its
// comparisons, which holds where that value is negative, or not positive for
// <= and >=. Each value is divided by how much it changes from one point of
// the first grid to the next, typically, along the axis where it changes
// most, so that it is about the distance to its boundary in pixels. F is the
// largest of them, which holds exactly where all comparisons hold, and its
// curve is the boundary of the region. With values of the same size near
// that boundary, the comparison that bounds the region decides F there, so a
// steep comparison next to a flat one gives no false jump, and a factor on a
// comparison changes nothing. A comparison known to be constant, such as
// 1 < 2 or x <= x, bounds nothing: it keeps only whether it holds, as a
// value farther from zero than any other, so that it never decides where
// the boundary lies. One whose samples only happen not to change, as
// x - round(x) at whole x, is sized by its largest value instead, so that
// it keeps its sign and shape everywhere. No division ever changes whether a
// comparison holds, and a finite value stays finite.
// A chain that mixes strict and inclusive
// comparisons fills where F <= 0 and S < 0, with S the largest of the strict
// ones, so S <= F. Where F is zero, S tells whether a strict comparison is
// zero there too, which leaves the point out. The boundary is dashed where S
// reaches F, outside the region next to it, so that a strict comparison
// draws that part, and solid elsewhere.
class HNumber;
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
    // the inequalities F < 0 and F <= 0. Mixed fills where F is not positive
    // and S is negative, as for a chain such as -1 < x <= 1.
    enum class Region { Zero, Negative, NotPositive, Mixed };
    // Gives the value of each comparison of a chain at (x, y), NaN where it
    // has none, or nothing if the chain stopped.
    using ChainFunction = std::function<std::optional<QVector<double>>(double x, double y)>;
    // The size, in pixels, of a comparison that does not change, farther
    // from zero than any distance in a view.
    static constexpr double flatComparisonPx = 1e6;
    // The value of a comparison of a chain divided by its scale, how much it
    // changes for each pixel. Whether it holds, as a strict comparison or
    // not, never changes: zero stays zero, and the sign of any other value
    // stays, also where the quotient is too small for a double. A finite
    // value stays finite, also where the quotient is too large for one, and
    // an infinity, the sign of a value too large to tell its size, stays
    // one. A scale that is zero or not finite is for a constant comparison,
    // which gives -flatComparisonPx where it holds, or else flatComparisonPx.
    static double normalizeComparison(double value, double scale, bool strict);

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
    // F from a real number that passed those checks.
    static WideValue wideValueOf(const HNumber& value);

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
    // Starts a pass for a chain with comparisons that are strict or not, and
    // known to be constant or not. Its region is Negative where all of them
    // are strict, NotPositive where none is, and Mixed otherwise.
    void startChain(const Viewport& view, double cellPx, const QVector<bool>& strict,
                    const QVector<bool>& constant = {});
    // Lowers the number of evaluations the pass can make, such as for an F
    // that takes long to evaluate. Later levels then stop at bigger cells.
    void setEvaluationLimit(qsizetype limit);
    bool atEnd() const;
    // Evaluates the next point. Returns false if the function stopped.
    bool step(const Function& function);
    // The same for a pass of startChain().
    bool stepChain(const ChainFunction& function);
    Region region() const { return m_region; }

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
    // For Region::Mixed, the parts of the boundary that are not part of the
    // region, as polylines in the same form. The curve has the other parts.
    const QVector<QPointF>& dashedCurve() const { return m_dashedCurve; }
    QVector<QPointF> takeDashedCurve();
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
        // Not part of the region, for Region::Mixed.
        bool strict = false;
    };

    struct Segment {
        Vertex a;
        QPointF pa;
        Vertex b;
        QPointF pb;
        bool strict;
    };

    struct Touch {
        QPointF point;
        bool strict;
    };

    // F at a point, and S for Region::Mixed.
    struct Value {
        double f;
        double strict;
    };
    using ValueFunction = std::function<std::optional<Value>(double x, double y)>;

    enum class Phase { Base, Areas, Split, Edges, Touches, Done };
    // Jump is a sign change without a zero, at a pole or a jump, at a known
    // place.
    enum class Status { NeedValue, Found, None, Jump };

    double xAt(qint64 i) const { return double(i) * m_xStep; }
    double yAt(qint64 j) const { return double(j) * m_yStep; }
    Point at(qint64 i, qint64 j) const { return {xAt(i), yAt(j)}; }
    bool stepValues(const ValueFunction& function);
    // F and S from the values of the comparisons of a chain.
    Value combine(const QVector<double>& comparisons) const;
    // Sizes the comparisons of a chain from the first grid.
    void scaleChain();
    std::optional<double> value(const Point& point);
    double known(qint64 i, qint64 j) const;
    bool budgetSpent() const;
    // Notes that the budget keeps the cells at the current level.
    void stayAtLevel();
    // Whether the point is known, or the budget allows evaluating it.
    // Otherwise the pass is incomplete.
    bool affordable(const Point& point);
    bool active(const double corners[4], double curvature) const;
    // Whether the relation holds at a point where F has this value.
    bool holds(const Point& point, double f) const;
    // Whether S reaches F at a point, for Region::Mixed. Next to the region,
    // a strict comparison then draws the boundary.
    bool strictAt(const Point& point) const;
    // Whether S is zero too, or as good as zero, where F has a minimum or a
    // maximum of zero, for Region::Mixed. The neighbors tell its size.
    bool strictTouch(const Point& point, const Point neighbors[4]) const;
    // Whether a cell where the relation holds at all corners may be an area.
    bool areaCandidate(const double corners[4], const Point points[4], bool active) const;
    // Whether a zero without a sign change shows, where F has a minimum of
    // zero, or else a maximum, and where a strict comparison is zero or not.
    bool showsTouch(bool minimum, bool strict) const;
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
    void fillCell(const Crossing crossings[], int count, const double samples[], const Point points[],
                  int sampleCount, const int after[], const int partner[], bool star, const Point& middle);
    Status edgeCrossing(const Vertex& edge, Crossing& crossing);
    Status edgeSplit(const Vertex& edge, Point& split);
    Status halfEdgeCrossing(const Vertex& edge, int half, const Point& split, Crossing& crossing);
    bool hasSplitEdge(const Cell& cell) const;
    // Outside is the end of the last interval where F is not negative, or
    // the zero found.
    Status findCrossing(Point lo, double flo, Point hi, double fhi, double widthPx, Point& result,
                        Point& outside);
    Status findDomainCrossing(Point defined, double fd, Point undefinedEnd, double widthPx, Point& result,
                              Point& outside);
    void collectTouchCandidates();
    bool followTouch(const Cell& candidate);
    Status minimize(const Point& origin, const Point& direction, double sign, double ref,
                    double below, double at, double above, double& bestOffset, double& best);
    Status staysAboveZero(const Point& point, double sign, double best, const Point directions[2],
                          const double bends[2], bool& above);
    void linkTouches();
    void addSegment(const Vertex& a, const QPointF& pa, const Vertex& b, const QPointF& pb, bool strict);
    void assemble();
    void assembleSegments(const QVector<Segment>& segments, QVector<QPointF>& curve);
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
    // S at each point, for Region::Mixed.
    QHash<Point, double> m_strictValues;
    // Which comparisons of a chain are strict, and what each one is divided
    // by, once the first grid gave it. The values of the first grid until
    // then.
    QVector<bool> m_chainStrict;
    QVector<bool> m_chainConstant;
    QVector<double> m_chainScales;
    QHash<Point, QVector<double>> m_chainBase;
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
    // Samples where F is zero that lines between crossings reach, which
    // need no touch.
    QSet<Cell> m_segmentSamples;
    QVector<Cell> m_candidates;
    QHash<Cell, Touch> m_touches;
    QVector<Cell> m_touchOrder;
    QVector<QPointF> m_curve;
    QVector<QPointF> m_dashedCurve;
    QVector<QRectF> m_areas;
    QVector<QPolygonF> m_polygons;
};

size_t qHash(const ImplicitPlotSampler::Point& point, size_t seed = 0);

#endif
