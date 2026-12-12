// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTPOLARGRIDFIELDS_H
#define GUI_PLOTPOLARGRIDFIELDS_H

#include "gui/plots/plotpolargridsettings.h"
#include "math/quantity.h"

#include <QGroupBox>
#include <QString>

#include <functional>
#include <optional>

class QCheckBox;
class QComboBox;
class QLineEdit;

// The fields of the Axes & Grid dialog that edit the polar grid.
class PlotPolarGridFields : public QGroupBox {
    Q_OBJECT

public:
    // The value of a calculation, or the error that left it without one.
    struct Calculation {
        std::optional<Quantity> value;
        QString error;
    };
    using Calculate = std::function<Calculation(const QString& text)>;
    // Makes a field for a calculation.
    using MakeField = std::function<QLineEdit*(QWidget* parent)>;

    // Angles are in the angle unit, which must be the one of the
    // calculations.
    PlotPolarGridFields(const PlotPolarGridSettings& settings, char angleUnit, Calculate calculate,
                        const MakeField& makeField, QWidget* parent);

    void setSettings(const PlotPolarGridSettings& settings);
    // What the fields say, with the last good step in place of a wrong one.
    const PlotPolarGridSettings& settings() const { return m_settings; }
    // Where a step that shows is wrong, returns false, gives an error and puts
    // the focus on its field.
    bool validate(QString& error) const;

signals:
    void settingsEdited();

private:
    void readSpacing();
    void readShownParts();
    void readRadialStep();
    void readAngularStep();
    QString angleUnitToolTip() const;
    QString fullTurnText() const;
    // The step a field gives, or nothing and an error.
    std::optional<double> radialStep(QString& error) const;
    std::optional<PlotTurn> angularStep(QString& error) const;

    const char m_angleUnit;
    const Calculate m_calculate;
    PlotPolarGridSettings m_settings;
    // The steps shown at first, which fields without changes keep.
    PlotPolarGridSettings m_shown;
    QString m_radialText;
    QString m_angularText;
    QComboBox* m_radialSpacing;
    QLineEdit* m_radialStep;
    QComboBox* m_angularSpacing;
    QLineEdit* m_angularStep;
    QCheckBox* m_circles;
    QCheckBox* m_rays;
    QCheckBox* m_radialLabels;
    QCheckBox* m_angularLabels;
};

#endif
