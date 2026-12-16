// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef PLOTTOOLTIP_H
#define PLOTTOOLTIP_H

#include "gui/theme/tooltipstyleutils.h"

#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QWidget>

#include <optional>

// Shows the plain text tooltips of the widgets it watches at once, in the
// tooltip style chosen in the settings.
class PlotToolTip : public QObject {
    Q_OBJECT

public:
    PlotToolTip(const QString& objectName, QWidget* parent);
    void watch(QWidget* widget);
    void setTheme(const ToolTipStyleUtils::PopupTheme& theme);
    void hide();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void show(QWidget* widget, const QPoint& globalPosition);

    ToolTipStyleUtils::PopupTheme m_theme;
    QFrame* m_popup = nullptr;
    QLabel* m_label = nullptr;
    QTimer m_timer;
    // The widget and the pointer position that the popup was last shown for.
    QPointer<QWidget> m_widget;
    QPoint m_position;
    // Where the pointer was at the last key press, click or scroll. The popup
    // stays away until the pointer moves from there.
    std::optional<QPoint> m_dismissedAt;
};

#endif // PLOTTOOLTIP_H
