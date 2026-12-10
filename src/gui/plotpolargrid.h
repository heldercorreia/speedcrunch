// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTPOLARGRID_H
#define GUI_PLOTPOLARGRID_H

#include "gui/plotaxis.h"
#include "gui/plotpolargridsettings.h"

#include <QLineF>
#include <QList>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>

// The circles and rays of a polar grid that a view with linear axes shows,
// in pixels. Circles lie around the origin of the plot, and rays start there,
// wherever the view is, also where the origin is far outside of it. Angles
// start at the positive X axis and grow counterclockwise. Where the two axes
// differ in scale, circles look like ellipses and rays keep to the points
// they pass through, not to their angles on the screen.
//
// The grid depends on the settings, the view and the size of the graph in
// pixels alone, never on the curves or on how long painting takes, so the
// same view always gets the same grid. However small the steps, circles and
// rays keep a distance on the screen, which grows with very large graphs so
// that they stay fast to paint. Lines left out never move the others.
class PlotPolarGrid {
public:
    struct Circle {
        double radius;
        // Its place among the circles drawn, counted from 1 at the origin.
        double index;
        // The parts in the graph.
        QList<QPolygonF> arcs;
    };
    struct Ray {
        PlotTurn angle;
        // Its place among the rays drawn, counted from 0 at the X axis.
        qint64 index;
        // The part in the graph, away from the origin. Where rays are dense,
        // only some start at the origin. Others fade in where there is room
        // between their neighbors, so that no rays merge and none seems to
        // start anywhere in particular.
        QLineF line;
        double cosine;
        double sine;
        // Where the ray starts to show and where it shows in full, in pixels
        // along its line. The same for rays that do not fade in.
        double fadeStart = 0;
        double fadeEnd = 0;

        // How much of its color the ray has at a place along its line, from
        // 0 to 1.
        double strengthAt(double distance) const;
        // Along the X or the Y axis.
        bool horizontal() const { return sine == 0; }
        bool vertical() const { return cosine == 0; }
    };

    // The distance between lines, in pixels. Lines closer than this show
    // only some of the steps of custom spacing.
    static constexpr double minimumLinePx = 8;
    // Limits that no setting or view passes.
    static constexpr int maxCircles = 400;
    static constexpr int maxRays = 360;
    // How far lines may stray from a circle, in device pixels.
    static constexpr double tolerancePx = 0.1;

    PlotPolarGrid(const PlotPolarGridSettings& settings, const PlotRange& view, const QRectF& graph,
                  double devicePixelRatio = 1);

    const QList<Circle>& circles() const { return m_circles; }
    const QList<Ray>& rays() const { return m_rays; }
    // The places, as in Ray::index, of rays that cross the graph but are too
    // close to others to show there.
    const QList<qint64>& hiddenRays() const { return m_hiddenRays; }
    // The steps between the circles and rays drawn: for custom spacing, a
    // whole multiple of the step in the settings.
    double radialStep() const { return m_radialStep; }
    double radialStride() const { return m_radialStride; }
    const PlotTurn& angularStep() const { return m_angularStep; }
    const QRectF& graph() const { return m_graph; }
    // The place of a point of the plot, given by its distance from the
    // origin and the cosine and sine of its angle.
    QPointF pixelAt(double radius, double cosine, double sine) const;
    // The direction of the middle of the view, seen from the origin, and
    // those of its corners, the farthest first, as cosines and sines.
    QList<std::pair<double, double>> viewDirections() const;

    // The distance between lines in a graph: the minimum, or more where the
    // graph has so many device pixels that they would take long to paint.
    static double lineDistance(const QRectF& graph, double devicePixelRatio = 1);
    // The steps of automatic spacing.
    static double automaticRadialStep(const PlotRange& view, const QRectF& graph, double devicePixelRatio = 1);
    static PlotTurn automaticAngularStep(const PlotRange& view, const QRectF& graph);
    // How many steps apart the circles drawn are.
    static double radialStride(double step, const PlotRange& view, const QRectF& graph, double devicePixelRatio = 1);
    // How many steps apart the rays drawn are at most, where they are
    // farthest apart on the screen.
    static qint64 angularStride(const PlotTurn& step, const PlotRange& view, const QRectF& graph,
                                double devicePixelRatio = 1);

private:
    void addCircles(double step, bool withArcs);
    void addRays(const PlotTurn& step, qint64 stride);
    // The pixel of a point given by its distance from the reference point.
    QPointF pixelNear(double x, double y) const;

    QRectF m_graph;
    // The view divided by a power of two, so that no product overflows.
    PlotRange m_view;
    int m_exponent = 0;
    // A point of the plot near the view, with the same divisor, and its
    // pixel. Distances from it give exact pixels even where the origin is so
    // far away that distances from there would round to whole pixels.
    QPointF m_reference;
    QPointF m_referencePixel;
    // Pixels per unit of the divided view.
    double m_xScale = 0;
    double m_yScale = 0;
    double m_devicePixelRatio = 1;
    bool m_valid = false;

    QList<Circle> m_circles;
    QList<Ray> m_rays;
    QList<qint64> m_hiddenRays;
    double m_radialStep = 0;
    double m_radialStride = 1;
    PlotTurn m_angularStep;
};

#endif
