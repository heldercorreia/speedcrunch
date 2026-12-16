// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef PLOTTOOLBAR_H
#define PLOTTOOLBAR_H

#include "gui/theme/tooltipstyleutils.h"

#include <QWidget>

#include <array>

class PlotCanvas;
class PlotToolTip;
class QPushButton;

class PlotToolbar : public QWidget {
    Q_OBJECT

public:
    enum Tool { FitCurves, ResetView, EqualAxes, Trace, Intersections, AngleUnit, AxesAndGrid };

    explicit PlotToolbar(PlotCanvas* canvas);
    QPushButton* button(Tool tool) const { return m_buttons[tool]; }
    void updatePosition();
    void setToolTipTheme(const ToolTipStyleUtils::PopupTheme& theme);

protected:
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    PlotCanvas* m_canvas;
    std::array<QPushButton*, AxesAndGrid + 1> m_buttons{};
    PlotToolTip* m_toolTip;
};

#endif // PLOTTOOLBAR_H
