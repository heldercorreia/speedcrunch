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
// The grid depends on the settings, the view and the size of the graph
// alone, never on the curves, so the same view always gets the same grid.
// The number of circles and rays is limited, whatever the settings.
class PlotPolarGrid {
public:
    struct Circle {
        double radius;
        // Its place among the circles drawn, counted from 1 at the origin.
        double index;
        // The whole circle where the graph shows all of it, and else the
        // parts in the graph.
        QRectF whole;
        QList<QPolygonF> arcs;
    };
    struct Ray {
        PlotTurn angle;
        // Its place among the rays drawn, counted from 0 at the X axis.
        qint64 index;
        // The part in the graph, away from the origin.
        QLineF line;
        double cosine;
        double sine;

        // Along the X or the Y axis.
        bool horizontal() const { return sine == 0; }
        bool vertical() const { return cosine == 0; }
    };

    // Circles closer than this, in pixels where they are closest, and rays
    // closer than this where they are farthest apart, show only some of the
    // steps of custom spacing.
    static constexpr double minimumLinePx = 8;
    // More than any view needs at that distance on a usual screen.
    static constexpr int maxCircles = 400;
    static constexpr int maxRays = 360;
    // How far lines may stray from a circle, in pixels.
    static constexpr double tolerancePx = 0.05;

    PlotPolarGrid(const PlotPolarGridSettings& settings, const PlotRange& view, const QRectF& graph);

    const QList<Circle>& circles() const { return m_circles; }
    const QList<Ray>& rays() const { return m_rays; }
    // The steps between the circles and rays drawn: for custom spacing, a
    // whole multiple of the step in the settings.
    double radialStep() const { return m_radialStep; }
    const PlotTurn& angularStep() const { return m_angularStep; }
    const QRectF& graph() const { return m_graph; }
    // The place of a point of the plot, given by its distance from the
    // origin and the cosine and sine of its angle.
    QPointF pixelAt(double radius, double cosine, double sine) const;
    // The direction of the middle of the view, seen from the origin, and
    // those of its corners, the farthest first, as cosines and sines.
    QList<std::pair<double, double>> viewDirections() const;

    // The steps of automatic spacing.
    static double automaticRadialStep(const PlotRange& view, const QRectF& graph);
    static PlotTurn automaticAngularStep(const PlotRange& view, const QRectF& graph);
    // How many steps apart the lines drawn are.
    static double radialStride(double step, const PlotRange& view, const QRectF& graph);
    static qint64 angularStride(const PlotTurn& step, const PlotRange& view, const QRectF& graph);

private:
    void addCircles(double step, double stride, bool withArcs);
    void addRays();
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
    bool m_valid = false;

    QList<Circle> m_circles;
    QList<Ray> m_rays;
    double m_radialStep = 0;
    PlotTurn m_angularStep;
};

#endif
