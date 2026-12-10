// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plotpolargridfields.h"

#include "core/anglemode.h"
#include "gui/plotpolarlabels.h"
#include "gui/plotsampler.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>

#include <utility>

namespace {

using Spacing = PlotPolarGridSettings::Spacing;

bool isCustom(const QComboBox* field)
{
    return field->currentData().toInt() == int(Spacing::Custom);
}

}

PlotPolarGridFields::PlotPolarGridFields(const PlotPolarGridSettings& settings, char angleUnit, Calculate calculate,
                                         const MakeField& makeField, QWidget* parent)
    : QGroupBox(tr("Polar Grid"), parent)
    , m_angleUnit(angleUnit)
    , m_calculate(std::move(calculate))
{
    setObjectName(QStringLiteral("plotPolarGridFields"));
    auto* layout = new QGridLayout(this);
    layout->addWidget(new QLabel(tr("Step"), this), 0, 1);
    layout->addWidget(new QLabel(tr("Value"), this), 0, 2);
    layout->setColumnStretch(2, 1);

    const auto addSpacing = [&](const QString& name, const QString& objectName, int row) {
        auto* field = new QComboBox(this);
        field->addItem(tr("Automatic"), int(Spacing::Automatic));
        field->addItem(tr("Custom"), int(Spacing::Custom));
        field->setAccessibleName(name);
        field->setObjectName(objectName);
        auto* label = new QLabel(name, this);
        label->setBuddy(field);
        layout->addWidget(label, row, 0);
        layout->addWidget(field, row, 1);
        return field;
    };
    const auto addStep = [&](const QComboBox* spacing, const QString& name, const QString& objectName,
                             const QString& toolTip, int row) {
        QLineEdit* field = makeField(this);
        field->setAccessibleName(name);
        field->setAccessibleDescription(toolTip);
        field->setToolTip(toolTip);
        field->setObjectName(objectName);
        layout->addWidget(field, row, 2);
        field->setEnabled(false);
        connect(spacing, &QComboBox::currentIndexChanged, field,
                [spacing, field]() { field->setEnabled(isCustom(spacing)); });
        return field;
    };
    // Created in the order that Tab follows.
    m_radialSpacing = addSpacing(tr("Radial spacing"), QStringLiteral("plotRadialSpacing"), 1);
    m_radialStep = addStep(m_radialSpacing, tr("Radial step"), QStringLiteral("plotRadialStep"),
                           tr("The distance between circles, such as 0.5 or π"), 1);
    m_angularSpacing = addSpacing(tr("Angular spacing"), QStringLiteral("plotAngularSpacing"), 2);
    m_angularStep = addStep(m_angularSpacing, tr("Angular step"), QStringLiteral("plotAngularStep"),
                            angleUnitToolTip(), 2);

    auto* shown = new QGridLayout;
    const auto addCheckBox = [&](const QString& text, const QString& objectName, int row, int column) {
        auto* field = new QCheckBox(text, this);
        field->setObjectName(objectName);
        shown->addWidget(field, row, column);
        return field;
    };
    m_circles = addCheckBox(tr("Radial circles"), QStringLiteral("plotRadialCircles"), 0, 0);
    m_rays = addCheckBox(tr("Angular rays"), QStringLiteral("plotAngularRays"), 0, 1);
    m_radialLabels = addCheckBox(tr("Radial labels"), QStringLiteral("plotRadialLabels"), 1, 0);
    m_angularLabels = addCheckBox(tr("Angular labels"), QStringLiteral("plotAngularLabels"), 1, 1);
    layout->addLayout(shown, 3, 0, 1, 3);

    setSettings(settings);
}

void PlotPolarGridFields::setSettings(const PlotPolarGridSettings& settings)
{
    m_settings = settings;
    // The calculation as it was typed, unless it has come to mean another
    // number, as after a change of a variable.
    m_radialText = settings.radialStepText;
    m_radialStep->setText(m_radialText);
    QString error;
    if (m_radialText.isEmpty() || radialStep(error) != settings.radialStep) {
        m_radialText = PlotPolarLabels::distanceText(settings.radialStep);
        m_radialStep->setText(m_radialText);
    }
    m_angularText = PlotPolarLabels::angleText(settings.angularStep, m_angleUnit);
    m_angularStep->setText(m_angularText);
    m_radialSpacing->setCurrentIndex(m_radialSpacing->findData(int(settings.radialSpacing)));
    m_angularSpacing->setCurrentIndex(m_angularSpacing->findData(int(settings.angularSpacing)));
    m_circles->setChecked(settings.circles);
    m_rays->setChecked(settings.rays);
    m_radialLabels->setChecked(settings.radialLabels);
    m_angularLabels->setChecked(settings.angularLabels);
}

std::optional<PlotPolarGridSettings> PlotPolarGridFields::settings(QString& error) const
{
    PlotPolarGridSettings settings = m_settings;
    settings.radialSpacing = isCustom(m_radialSpacing) ? Spacing::Custom : Spacing::Automatic;
    settings.angularSpacing = isCustom(m_angularSpacing) ? Spacing::Custom : Spacing::Automatic;
    settings.circles = m_circles->isChecked();
    settings.rays = m_rays->isChecked();
    settings.radialLabels = m_radialLabels->isChecked();
    settings.angularLabels = m_angularLabels->isChecked();

    // Reading back text that nobody changed could only round the steps. A
    // wrong step that automatic spacing does not use changes nothing.
    if (m_radialStep->text() != m_radialText) {
        if (const std::optional<double> step = radialStep(error)) {
            settings.radialStep = *step;
            settings.radialStepText = m_radialStep->text().trimmed();
        } else if (settings.radialSpacing == Spacing::Custom) {
            m_radialStep->setFocus();
            m_radialStep->selectAll();
            return std::nullopt;
        }
    }
    if (m_angularStep->text() != m_angularText) {
        if (const std::optional<PlotTurn> step = angularStep(error)) {
            settings.angularStep = *step;
        } else if (settings.angularSpacing == Spacing::Custom) {
            m_angularStep->setFocus();
            m_angularStep->selectAll();
            return std::nullopt;
        }
    }
    error.clear();
    return settings;
}

std::optional<double> PlotPolarGridFields::radialStep(QString& error) const
{
    const Calculation result = m_calculate(m_radialStep->text());
    if (!result.value) {
        //: %1 is the error of the calculation.
        error = tr("The radial step has no value: %1").arg(result.error);
        return std::nullopt;
    }
    const double step = PlotSampler::valueOf(*result.value);
    if (!PlotPolarGridSettings::validRadialStep(step)) {
        error = tr("The radial step must be a finite real number above 0, without a unit.");
        return std::nullopt;
    }
    return step;
}

std::optional<PlotTurn> PlotPolarGridFields::angularStep(QString& error) const
{
    const Calculation result = m_calculate(m_angularStep->text());
    if (!result.value) {
        //: %1 is the error of the calculation.
        error = tr("The angular step has no value: %1").arg(result.error);
        return std::nullopt;
    }
    if (PlotPolarGridSettings::validRadialStep(PlotSampler::valueOf(*result.value))) {
        const PlotTurn step = PlotTurn::fromAngle(result.value->numericValue().real, m_angleUnit);
        if (PlotPolarGridSettings::validAngularStep(step))
            return step;
    }
    //: %1 is one full turn in the current angle unit, such as 2π or 360.
    error = tr("The angular step must be a real number above 0 and at most one full turn, %1, without a unit.")
                .arg(fullTurnText());
    return std::nullopt;
}

QString PlotPolarGridFields::fullTurnText() const
{
    return PlotPolarLabels::angleText(PlotTurn::fraction(1, 1), m_angleUnit);
}

QString PlotPolarGridFields::angleUnitToolTip() const
{
    switch (m_angleUnit) {
    case AngleMode::Degree:
        return tr("The angle between rays in degrees, such as 30");
    case AngleMode::Gradian:
        return tr("The angle between rays in gradians, such as 50");
    case AngleMode::Turn:
    case AngleMode::Revolution:
        return tr("The angle between rays in turns, such as 1/12");
    default:
        return tr("The angle between rays in radians, such as π/6");
    }
}
