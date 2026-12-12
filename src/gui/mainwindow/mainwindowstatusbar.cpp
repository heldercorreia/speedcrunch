// SPDX-FileCopyrightText: 2007-2020, 2022, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/mainwindow/mainwindow.h"
#include "gui/mainwindow/mainwindowcontrols.h"

#include "core/evaluator/evaluator.h"
#include "base/startupdiagnostics.h"
#include "gui/mainwindow/mainwindowregistry.h"
#include "gui/theme/menustyleutils.h"
#include "gui/theme/startupappearance.h"
#include "gui/theme/themeappearance.h"
#include "gui/theme/uiconfig.h"

#include <QAction>
#include <QActionGroup>
#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>
#include <QStyleOption>
#include <QTimer>
#include <QWidgetAction>

using MainWindowRegistry::allMainWindows;
using ThemeAppearance::GeneratedThemeSurfaces;
using ThemeAppearance::ThemeSurfaceColors;
using ThemeAppearance::generatedSurfaceColors;
using ThemeAppearance::paletteForThemeSurface;
using ThemeAppearance::setStyleSheetIfChanged;
using ThemeAppearance::themeSurfaceForShadeIndex;

namespace {

class MenuPrecisionSpinBox : public QSpinBox {
public:
    using QSpinBox::QSpinBox;

    void setSystemAppearance()
    {
        m_arrowColor = QColor();
        setStyleSheet(QString());
        StartupDiagnostics::setAppearancePalette(this, MenuStyle::systemPalette(this));
        if (QLineEdit* editor = lineEdit()) {
            setStyleSheetIfChanged(editor, QString());
            StartupDiagnostics::setAppearancePalette(editor, MenuStyle::systemPalette(editor));
        }
        update();
    }

    void setThemeSurface(const ThemeSurfaceColors& surface)
    {
        m_arrowColor = surface.foreground;
        StartupDiagnostics::setAppearancePalette(this, paletteForThemeSurface(palette(), surface));
        setStyleSheet(QStringLiteral(
            "QSpinBox {"
            " background-color: %1; color: %2; border: none; border-radius: 7px;"
            " padding: 1px 18px 1px 6px;"
            " selection-background-color: %2; selection-color: %1;"
            "}"
            "QSpinBox::up-button, QSpinBox::down-button {"
            " subcontrol-origin: border; width: 18px;"
            " background: transparent; border: none;"
            "}"
            "QSpinBox::up-button { subcontrol-position: top right; }"
            "QSpinBox::down-button { subcontrol-position: bottom right; }"
            "QSpinBox::up-arrow, QSpinBox::down-arrow {"
            " image: none; width: 0; height: 0;"
            "}")
                              .arg(surface.background.name(),
                                   surface.foreground.name()));

        if (QLineEdit* editor = lineEdit()) {
            StartupDiagnostics::setAppearancePalette(editor, paletteForThemeSurface(editor->palette(), surface));
            setStyleSheetIfChanged(editor, QStringLiteral(
                "QLineEdit { background: transparent; color: %1; border: none; }")
                                      .arg(surface.foreground.name()));
        }
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        QSpinBox::paintEvent(event);
        if (!m_arrowColor.isValid())
            return;

        QStyleOptionSpinBox option;
        initStyleOption(&option);

        QColor arrowColor = m_arrowColor;
        if (!isEnabled())
            arrowColor.setAlphaF(0.55f);

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(QPen(arrowColor, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);

        const auto drawArrow = [this, &option, &painter](QStyle::SubControl control, bool up) {
            const QRect rect = style()->subControlRect(QStyle::CC_SpinBox,
                                                       &option,
                                                       control,
                                                       this);
            const QPointF center = QRectF(rect).center();
            QPainterPath path;
            path.moveTo(center.x() - 3.5, center.y() + (up ? 1.5 : -1.5));
            path.lineTo(center.x(), center.y() + (up ? -1.5 : 1.5));
            path.lineTo(center.x() + 3.5, center.y() + (up ? 1.5 : -1.5));
            painter.drawPath(path);
        };

        drawArrow(QStyle::SC_SpinBoxUp, true);
        drawArrow(QStyle::SC_SpinBoxDown, false);
    }

private:
    QColor m_arrowColor;
};

} // namespace

void MainWindowControls::applyStatusBarAppearance(QStatusBar* bar, const GeneratedThemeSurfaces& surfaces)
{
    if (bar == nullptr)
        return;

    if (!bar->property("speedcrunchNativeStatusBarStyledBackground").isValid()) {
        bar->setProperty("speedcrunchNativeStatusBarStyledBackground",
                         bar->testAttribute(Qt::WA_StyledBackground));
    }
    if (Settings::instance()->statusBarAppearance == Settings::StatusBarAppearanceSystem) {
        setStyleSheetIfChanged(bar, QString());
        QList<QWidget*> widgets = bar->findChildren<QWidget*>();
        widgets.prepend(bar);
        for (QWidget* widget : widgets) {
            widget->style()->unpolish(widget);
            StartupDiagnostics::setAppearancePalette(widget, MenuStyle::systemPalette(widget));
            widget->style()->polish(widget);
            widget->updateGeometry();
            widget->update();
        }
        // Fill styles that leave the status bar transparent so the window's
        // SpeedCrunch theme cannot show through the system surface.
        bar->setAutoFillBackground(true);
        bar->setAttribute(Qt::WA_StyledBackground,
                          bar->property("speedcrunchNativeStatusBarStyledBackground").toBool());
        return;
    }

    const ThemeSurfaceColors surface =
        themeSurfaceForShadeIndex(surfaces, UiConfig::StatusBarBackgroundShade);
    StartupDiagnostics::setAppearancePalette(bar, paletteForThemeSurface(bar->palette(), surface));
    bar->setAutoFillBackground(true);
    bar->setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheetIfChanged(bar, QStringLiteral(
        "QStatusBar { background-color: %1; color: %2; }"
        "QStatusBar::item { border: none; }"
        "QStatusBar QLabel { background: transparent; color: %2; }"
        "QStatusBar QPushButton {"
        " background: transparent; color: %2; border: none;"
        " margin: 0px; padding: 0px 4px;"
        "}"
        "QStatusBar QPushButton:hover {"
        " background: transparent; color: %2;"
        "}"
        "QStatusBar QPushButton:pressed {"
        " background: transparent; color: %2;"
        "}")
                           .arg(surface.background.name(),
                                surface.foreground.name()));

    for (QWidget* child : bar->findChildren<QWidget*>())
        StartupDiagnostics::setAppearancePalette(child, paletteForThemeSurface(child->palette(), surface));
}

void MainWindow::createStatusBar()
{
    StartupDiagnostics::Scope timing("Create status bar");
    QStatusBar* bar = statusBar();
    if (m_controls->status.angleUnitSection != nullptr) {
        MainWindowControls::applyStatusBarAppearance(bar, generatedSurfaceColors(m_settings));
        bar->show();
        setStatusBarText();
        updateStatusBarSectionVisibility();
        return;
    }

    m_controls->status.angleUnitSection = new QWidget(bar);
    m_controls->status.resultFormatSection = new QWidget(bar);
    m_controls->status.resultPrecisionSection = new QWidget(bar);

    m_controls->status.angleUnitLabel = new QLabel(m_controls->status.angleUnitSection);
    m_controls->status.resultFormatLabel = new QLabel(m_controls->status.resultFormatSection);
    m_controls->status.resultPrecisionLabel = new QLabel(m_controls->status.resultPrecisionSection);
    m_controls->status.resultPrecisionSeparator = new QLabel(QStringLiteral("|"), bar);
    m_controls->status.angleUnitSeparator = new QLabel(QStringLiteral("|"), bar);

    m_controls->status.angleUnit = new QPushButton(bar);
    m_controls->status.resultFormat = new QPushButton(bar);
    m_controls->status.resultPrecision = new QPushButton(bar);

    m_controls->status.angleUnit->setParent(m_controls->status.angleUnitSection);
    m_controls->status.resultFormat->setParent(m_controls->status.resultFormatSection);
    m_controls->status.resultPrecision->setParent(m_controls->status.resultPrecisionSection);

    QHBoxLayout* angleLayout = new QHBoxLayout(m_controls->status.angleUnitSection);
    QHBoxLayout* formatLayout = new QHBoxLayout(m_controls->status.resultFormatSection);
    QHBoxLayout* precisionLayout = new QHBoxLayout(m_controls->status.resultPrecisionSection);
    angleLayout->setContentsMargins(0, 0, 0, 0);
    formatLayout->setContentsMargins(0, 0, 0, 0);
    precisionLayout->setContentsMargins(0, 0, 0, 0);
    angleLayout->setSpacing(2);
    formatLayout->setSpacing(2);
    precisionLayout->setSpacing(2);
    angleLayout->addWidget(m_controls->status.angleUnitLabel);
    angleLayout->addWidget(m_controls->status.angleUnit);
    formatLayout->addWidget(m_controls->status.resultFormatLabel);
    formatLayout->addWidget(m_controls->status.resultFormat);
    precisionLayout->addWidget(m_controls->status.resultPrecisionLabel);
    precisionLayout->addWidget(m_controls->status.resultPrecision);

    QFont boldFont = m_controls->status.angleUnitLabel->font();
    boldFont.setBold(true);
    m_controls->status.angleUnitLabel->setFont(boldFont);
    m_controls->status.resultFormatLabel->setFont(boldFont);
    m_controls->status.resultPrecisionLabel->setFont(boldFont);
    m_controls->status.resultPrecisionSeparator->setContentsMargins(2, 0, 2, 0);
    m_controls->status.angleUnitSeparator->setContentsMargins(2, 0, 2, 0);
    m_controls->status.angleUnitLabel->setCursor(Qt::PointingHandCursor);
    m_controls->status.resultFormatLabel->setCursor(Qt::PointingHandCursor);
    m_controls->status.resultPrecisionLabel->setCursor(Qt::PointingHandCursor);
    m_controls->status.angleUnitLabel->installEventFilter(this);
    m_controls->status.resultFormatLabel->installEventFilter(this);
    m_controls->status.resultPrecisionLabel->installEventFilter(this);

    m_controls->status.angleUnit->setCursor(Qt::PointingHandCursor);
    m_controls->status.resultFormat->setCursor(Qt::PointingHandCursor);
    m_controls->status.resultPrecision->setCursor(Qt::PointingHandCursor);

    m_controls->status.angleUnit->setFocusPolicy(Qt::NoFocus);
    m_controls->status.resultFormat->setFocusPolicy(Qt::NoFocus);
    m_controls->status.resultPrecision->setFocusPolicy(Qt::NoFocus);

    m_controls->status.angleUnit->setFlat(true);
    m_controls->status.resultFormat->setFlat(true);
    m_controls->status.resultPrecision->setFlat(true);

    m_controls->status.angleUnit->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_controls->status.angleUnit, SIGNAL(customContextMenuRequested(const QPoint&)),
        SLOT(showAngleModeContextMenu(const QPoint&)));

    m_controls->status.resultFormat->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_controls->status.resultFormat, SIGNAL(customContextMenuRequested(const QPoint&)),
        SLOT(showResultFormatContextMenu(const QPoint&)));
    m_controls->status.resultPrecision->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_controls->status.resultPrecision, SIGNAL(customContextMenuRequested(const QPoint&)),
        SLOT(showPrecisionContextMenu(const QPoint&)));

    connect(m_controls->status.angleUnit, &QPushButton::clicked, this, [this]() {
        showAngleModeContextMenu(QPoint(0, m_controls->status.angleUnit->height()));
    });
    connect(m_controls->status.resultFormat, &QPushButton::clicked, this, [this]() {
        showResultFormatContextMenu(QPoint(0, m_controls->status.resultFormat->height()));
    });
    connect(m_controls->status.resultPrecision, &QPushButton::clicked, this, [this]() {
        showPrecisionContextMenu(QPoint(0, m_controls->status.resultPrecision->height()));
    });

    bar->addWidget(m_controls->status.resultFormatSection);
    bar->addWidget(m_controls->status.resultPrecisionSeparator);
    bar->addWidget(m_controls->status.resultPrecisionSection);
    bar->addWidget(m_controls->status.angleUnitSeparator);
    bar->addWidget(m_controls->status.angleUnitSection);
    MainWindowControls::applyStatusBarAppearance(bar, generatedSurfaceColors(m_settings));
    bar->show();

    setStatusBarText();
    // When the status bar is recreated via View > Status Bar, geometry might not
    // be updated yet and width can be 0, which hides all sections. Recompute
    // once the event loop lays out the status bar.
    QTimer::singleShot(0, this, [this]() {
        updateStatusBarSectionVisibility();
    });
}

void MainWindow::deleteStatusBar()
{
    QStatusBar* existingStatusBar = findChild<QStatusBar*>(QString(), Qt::FindDirectChildrenOnly);
    if (existingStatusBar != nullptr)
        existingStatusBar->hide();

    if (m_controls->status.angleUnitSection)
        m_controls->status.angleUnitSection->deleteLater();
    m_controls->status.angleUnit = 0;
    m_controls->status.angleUnitSection = 0;
    m_controls->status.angleUnitLabel = 0;

    if (m_controls->status.resultFormatSection)
        m_controls->status.resultFormatSection->deleteLater();
    m_controls->status.resultFormat = 0;
    m_controls->status.resultFormatSection = 0;
    m_controls->status.resultFormatLabel = 0;
    if (m_controls->status.resultPrecisionSeparator)
        m_controls->status.resultPrecisionSeparator->deleteLater();
    m_controls->status.resultPrecisionSeparator = 0;
    if (m_controls->status.resultPrecisionSection)
        m_controls->status.resultPrecisionSection->deleteLater();
    m_controls->status.resultPrecision = 0;
    m_controls->status.resultPrecisionSection = 0;
    m_controls->status.resultPrecisionLabel = 0;
    if (m_controls->status.angleUnitSeparator)
        m_controls->status.angleUnitSeparator->deleteLater();
    m_controls->status.angleUnitSeparator = 0;

    if (existingStatusBar != nullptr) {
        setStatusBar(0);
        // Deferred deletion must not leave the old bar in state lookups.
        existingStatusBar->setParent(nullptr);
    }
}

void MainWindow::setStatusBarVisible(bool b)
{
    b ? createStatusBar() : deleteStatusBar();
}

void MainWindow::setStatusBarAppearance(QAction* action)
{
    if (action == nullptr)
        return;
    m_settings->statusBarAppearance = action->data().toInt() == Settings::StatusBarAppearanceSystem
        ? Settings::StatusBarAppearanceSystem : Settings::StatusBarAppearanceSpeedCrunch;
    const GeneratedThemeSurfaces surfaces = generatedSurfaceColors(m_settings);
    for (const QPointer<MainWindow>& window : allMainWindows()) {
        if (!window)
            continue;
        window->m_controls->actions.settingsStatusBarAppearanceSystem->setChecked(
            m_settings->statusBarAppearance == Settings::StatusBarAppearanceSystem);
        window->m_controls->actions.settingsStatusBarAppearanceSpeedCrunch->setChecked(
            m_settings->statusBarAppearance == Settings::StatusBarAppearanceSpeedCrunch);
        window->updateAppearancePresetActions();
        MainWindowControls::applyStatusBarAppearance(window->findChild<QStatusBar*>(QString(), Qt::FindDirectChildrenOnly),
                                 surfaces);
        window->updateStatusBarSectionVisibility();
    }
}

void MainWindow::setStatusBarText()
{
    if (m_controls->status.angleUnit) {
        m_controls->status.angleUnitLabel->setText(MainWindow::tr("Angle Mode:"));
        m_controls->status.resultFormatLabel->setText(MainWindow::tr("Notation:"));
        m_controls->status.resultPrecisionLabel->setText(MainWindow::tr("Precision:"));
        m_controls->status.angleUnit->setText(statusBarAngleUnitValue());
        m_controls->status.resultFormat->setText(statusBarResultFormatValue());
        m_controls->status.resultPrecision->setText(statusBarResultPrecisionValue());
        updateStatusBarSectionVisibility();
    }
}

void MainWindow::updateStatusBarSectionVisibility()
{
    if (!m_controls->status.angleUnit)
        return;

    QStatusBar* bar = statusBar();
    const int availableWidth = bar->contentsRect().width();
    const int spacing = qMax(0, bar->style()->pixelMetric(QStyle::PM_LayoutHorizontalSpacing, nullptr, bar));

    struct Section {
        QWidget* widget;
        QWidget* separatorBefore;
        bool enabled;
    };

    const Section sections[] = {
        { m_controls->status.resultFormatSection, nullptr, true },
        { m_controls->status.resultPrecisionSection, m_controls->status.resultPrecisionSeparator, true },
        { m_controls->status.angleUnitSection, m_controls->status.angleUnitSeparator, true }
    };

    int usedWidth = 0;
    bool hasVisibleSection = false;
    for (const Section& section : sections) {
        if (!section.enabled) {
            section.widget->setVisible(false);
            if (section.separatorBefore != nullptr)
                section.separatorBefore->setVisible(false);
            continue;
        }

        const int sectionWidth = section.widget->sizeHint().width();
        const int separatorWidth =
            hasVisibleSection && section.separatorBefore != nullptr
                ? section.separatorBefore->sizeHint().width()
                : 0;
        const int gap = hasVisibleSection
            ? spacing + (section.separatorBefore != nullptr ? separatorWidth + spacing : 0)
            : 0;
        if (usedWidth + gap + sectionWidth <= availableWidth) {
            if (section.separatorBefore != nullptr)
                section.separatorBefore->setVisible(hasVisibleSection);
            section.widget->setVisible(true);
            usedWidth += gap + sectionWidth;
            hasVisibleSection = true;
        } else {
            if (section.separatorBefore != nullptr)
                section.separatorBefore->setVisible(false);
            section.widget->setVisible(false);
        }
    }
}

QString MainWindow::statusBarAngleUnitValue() const
{
    return (m_controls->status.selectedAngleUnit == 'r' ? MainWindow::tr("Radian")
        : (m_controls->status.selectedAngleUnit == 'g') ? MainWindow::tr("Gradian")
        : (m_controls->status.selectedAngleUnit == 't') ? MainWindow::tr("Turn")
        : (m_controls->status.selectedAngleUnit == 'v') ? MainWindow::tr("Revolution")
        : MainWindow::tr("Degree"));
}

QString MainWindow::statusBarResultFormatValue() const
{
    switch (m_controls->status.selectedResultFormat) {
        case 'b': return MainWindow::tr("Binary");
        case 'o': return MainWindow::tr("Octal");
        case 'h': return MainWindow::tr("Hexadecimal");
        case 's': return MainWindow::tr("Sexagesimal");
        case 'f': return MainWindow::tr("Fixed-point decimal");
        case 'n': return MainWindow::tr("Engineering decimal");
        case 'e': return MainWindow::tr("Scientific decimal");
        case 'r': return MainWindow::tr("Rational");
        case 'g': return MainWindow::tr("Automatic decimal");
        default : return QString();
    }
}

QString MainWindow::statusBarResultPrecisionValue() const
{
    if (m_controls->status.selectedResultPrecision < 0)
        return MainWindow::tr("Automatic");
    return QString::number(m_controls->status.selectedResultPrecision);
}

void MainWindow::setStatusBarSelectionActionState(char angleUnit, char resultFormat,
                                                  int resultPrecision)
{
    switch (angleUnit) {
    case 'r': m_controls->actions.settingsAngleUnitRadian->setChecked(true); break;
    case 'g': m_controls->actions.settingsAngleUnitGradian->setChecked(true); break;
    case 't': m_controls->actions.settingsAngleUnitTurn->setChecked(true); break;
    case 'v': m_controls->actions.settingsAngleUnitRevolution->setChecked(true); break;
    default: m_controls->actions.settingsAngleUnitDegree->setChecked(true); break;
    }

    switch (resultFormat) {
    case 'g': m_controls->actions.settingsResultFormatGeneral->setChecked(true); break;
    case 'n': m_controls->actions.settingsResultFormatEngineering->setChecked(true); break;
    case 'e': m_controls->actions.settingsResultFormatScientific->setChecked(true); break;
    case 'r': m_controls->actions.settingsResultFormatRational->setChecked(true); break;
    case 'h': m_controls->actions.settingsResultFormatHexadecimal->setChecked(true); break;
    case 'o': m_controls->actions.settingsResultFormatOctal->setChecked(true); break;
    case 'b': m_controls->actions.settingsResultFormatBinary->setChecked(true); break;
    case 's': m_controls->actions.settingsResultFormatSexagesimal->setChecked(true); break;
    default: m_controls->actions.settingsResultFormatFixed->setChecked(true); break;
    }

    switch (resultPrecision) {
    case 0: m_controls->actions.settingsResultFormat0Digits->setChecked(true); break;
    case 2: m_controls->actions.settingsResultFormat2Digits->setChecked(true); break;
    case 3: m_controls->actions.settingsResultFormat3Digits->setChecked(true); break;
    case 8: m_controls->actions.settingsResultFormat8Digits->setChecked(true); break;
    case 15: m_controls->actions.settingsResultFormat15Digits->setChecked(true); break;
    case 50: m_controls->actions.settingsResultFormat50Digits->setChecked(true); break;
    case -1: m_controls->actions.settingsResultFormatAutoPrecision->setChecked(true); break;
    default: m_controls->actions.settingsResultFormatCustomDigits->setChecked(true); break;
    }
}

void MainWindow::syncStatusBarSelectionMenuActionState()
{
    for (const QPointer<MainWindow>& ptr : allMainWindows()) {
        MainWindow* window = ptr.data();
        if (window == nullptr)
            continue;
        window->setStatusBarSelectionActionState(m_controls->status.selectedAngleUnit,
                                                 m_controls->status.selectedResultFormat,
                                                 m_controls->status.selectedResultPrecision);
    }
}

void MainWindow::applyStatusBarSelectionState()
{
    // Evaluators still consume the shared Settings values. Window activation
    // projects this window's durable selection into that shared runtime without
    // overwriting the selections retained by inactive windows.
    const bool angleChanged = m_settings->angleUnit != m_controls->status.selectedAngleUnit;
    const bool formatChanged = m_settings->resultFormat != m_controls->status.selectedResultFormat;
    const bool precisionChanged =
        m_settings->resultPrecision != m_controls->status.selectedResultPrecision;

    m_settings->angleUnit = m_controls->status.selectedAngleUnit;
    m_settings->resultFormat = m_controls->status.selectedResultFormat;
    m_settings->resultPrecision = m_controls->status.selectedResultPrecision;
    syncStatusBarSelectionMenuActionState();

    if (angleChanged) {
        m_evaluator->initializeAngleUnits();
        emit angleUnitChanged();
    }
    if (formatChanged)
        emit resultFormatChanged();
    if (precisionChanged)
        emit resultPrecisionChanged();
}

void MainWindow::setAngleModeDegree()
{
    if (m_settings->angleUnit == 'd' && m_controls->status.selectedAngleUnit == 'd')
        return;

    m_settings->angleUnit = 'd';
    m_controls->status.selectedAngleUnit = 'd';
    setStatusBarText();
    syncStatusBarSelectionMenuActionState();

    m_evaluator->initializeAngleUnits();
    emit angleUnitChanged();
}

void MainWindow::setAngleModeRadian()
{
    if (m_settings->angleUnit == 'r' && m_controls->status.selectedAngleUnit == 'r')
        return;

    m_settings->angleUnit = 'r';
    m_controls->status.selectedAngleUnit = 'r';
    setStatusBarText();
    syncStatusBarSelectionMenuActionState();

    m_evaluator->initializeAngleUnits();
    emit angleUnitChanged();
}

void MainWindow::setAngleModeGradian()
{
    if (m_settings->angleUnit == 'g' && m_controls->status.selectedAngleUnit == 'g')
        return;

    m_settings->angleUnit = 'g';
    m_controls->status.selectedAngleUnit = 'g';
    setStatusBarText();
    syncStatusBarSelectionMenuActionState();

    m_evaluator->initializeAngleUnits();
    emit angleUnitChanged();
}

void MainWindow::setAngleModeTurn()
{
    if (m_settings->angleUnit == 't' && m_controls->status.selectedAngleUnit == 't')
        return;

    m_settings->angleUnit = 't';
    m_controls->status.selectedAngleUnit = 't';

    setStatusBarText();
    syncStatusBarSelectionMenuActionState();

    m_evaluator->initializeAngleUnits();
    emit angleUnitChanged();
}

void MainWindow::setAngleModeRevolution()
{
    if (m_settings->angleUnit == 'v' && m_controls->status.selectedAngleUnit == 'v')
        return;

    m_settings->angleUnit = 'v';
    m_controls->status.selectedAngleUnit = 'v';

    setStatusBarText();
    syncStatusBarSelectionMenuActionState();

    m_evaluator->initializeAngleUnits();
    emit angleUnitChanged();
}

void MainWindow::setResultFormat(char c)
{
    if (m_settings->resultFormat == c && m_controls->status.selectedResultFormat == c)
        return;

    m_settings->resultFormat = c;
    m_controls->status.selectedResultFormat = c;
    setStatusBarText();
    syncStatusBarSelectionMenuActionState();
    emit resultFormatChanged();
}

void MainWindow::setResultPrecision(int p)
{
    if (m_settings->resultPrecision == p && m_controls->status.selectedResultPrecision == p)
        return;

    m_settings->resultPrecision = p;
    m_controls->status.selectedResultPrecision = p;
    setStatusBarText();
    syncStatusBarSelectionMenuActionState();
    emit resultPrecisionChanged();
}

void MainWindow::showAngleModeContextMenu(const QPoint& point)
{
    m_controls->menus.angleUnit->popup(m_controls->status.angleUnit->mapToGlobal(point));
}

void MainWindow::showResultFormatContextMenu(const QPoint& point)
{
    m_controls->menus.resultFormat->popup(m_controls->status.resultFormat->mapToGlobal(point));
}

void MainWindow::showPrecisionContextMenu(const QPoint& point)
{
    QMenu menu(this);
    QActionGroup modeGroup(&menu);
    modeGroup.setExclusive(true);

    QAction* automaticAction = menu.addAction(MainWindow::tr("Automatic"));
    automaticAction->setCheckable(true);
    automaticAction->setChecked(m_settings->resultPrecision < 0);
    modeGroup.addAction(automaticAction);
    connect(automaticAction, &QAction::triggered, this, [this]() {
        setResultPrecision(-1);
    });

    QAction* customAction = menu.addAction(MainWindow::tr("Custom"));
    customAction->setCheckable(true);
    customAction->setChecked(m_settings->resultPrecision >= 0);
    modeGroup.addAction(customAction);

    menu.addSeparator();

    QWidget* precisionEditor = new QWidget(&menu);
    QHBoxLayout* precisionLayout = new QHBoxLayout(precisionEditor);
    precisionLayout->setContentsMargins(8, 4, 8, 4);
    precisionLayout->setSpacing(6);

    QLabel* precisionLabel = new QLabel(MainWindow::tr("Decimal places:"), precisionEditor);
    MenuPrecisionSpinBox* precisionSpin = new MenuPrecisionSpinBox(precisionEditor);
    precisionSpin->setRange(0, 50);
    precisionSpin->setValue(m_settings->resultPrecision < 0 ? 8 : m_settings->resultPrecision);
    precisionSpin->setEnabled(m_settings->resultPrecision >= 0);

    connect(precisionSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int value) {
        setResultPrecision(value);
    });
    connect(precisionSpin, QOverload<int>::of(&QSpinBox::valueChanged), customAction, [customAction](int) {
        customAction->setChecked(true);
    });
    connect(customAction, &QAction::triggered, this, [this, precisionSpin]() {
        setResultPrecision(precisionSpin->value());
    });
    connect(automaticAction, &QAction::toggled, precisionSpin, [precisionSpin](bool automatic) {
        precisionSpin->setEnabled(!automatic);
    });

    precisionLayout->addWidget(precisionLabel);
    precisionLayout->addWidget(precisionSpin);

    QWidgetAction* editorAction = new QWidgetAction(&menu);
    editorAction->setDefaultWidget(precisionEditor);
    menu.addAction(editorAction);

    const auto updateAppearance = [this, &menu, precisionEditor, precisionLabel, precisionSpin]() {
        MenuStyle::apply(&menu);
        precisionEditor->setPalette(menu.palette());
        precisionLabel->setPalette(menu.palette());
        if (m_settings->menuAppearance == Settings::MenuAppearanceSpeedCrunch)
            precisionSpin->setThemeSurface(generatedSurfaceColors(m_settings).inputs);
        else
            precisionSpin->setSystemAppearance();
    };
    connect(this, &MainWindow::menuAppearanceChanged, &menu, updateAppearance);
    connect(this, &MainWindow::colorSchemeChanged, &menu, updateAppearance);
    updateAppearance();
    menu.exec(m_controls->status.resultPrecision->mapToGlobal(point));
}

bool MainWindowControls::filterStatusControl(QObject* o, QEvent* e)
{
    if (o == status.angleUnitLabel || o == status.resultFormatLabel
            || o == status.resultPrecisionLabel) {
        if (e->type() == QEvent::MouseButtonPress) {
            QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(e);
            if (mouseEvent->button() == Qt::LeftButton) {
                const QPoint popupPoint(0, static_cast<QWidget*>(o)->height());
                if (o == status.angleUnitLabel)
                    m_window.showAngleModeContextMenu(status.angleUnit->mapFromGlobal(static_cast<QWidget*>(o)->mapToGlobal(popupPoint)));
                else if (o == status.resultPrecisionLabel)
                    m_window.showPrecisionContextMenu(status.resultPrecision->mapFromGlobal(static_cast<QWidget*>(o)->mapToGlobal(popupPoint)));
                else
                    m_window.showResultFormatContextMenu(status.resultFormat->mapFromGlobal(static_cast<QWidget*>(o)->mapToGlobal(popupPoint)));
                return true;
            }
            if (mouseEvent->button() == Qt::RightButton) {
                const QPoint globalPoint = static_cast<QWidget*>(o)->mapToGlobal(mouseEvent->pos());
                if (o == status.angleUnitLabel)
                    m_window.showAngleModeContextMenu(status.angleUnit->mapFromGlobal(globalPoint));
                else if (o == status.resultPrecisionLabel)
                    m_window.showPrecisionContextMenu(status.resultPrecision->mapFromGlobal(globalPoint));
                else
                    m_window.showResultFormatContextMenu(status.resultFormat->mapFromGlobal(globalPoint));
                return true;
            }
        }
        if (e->type() == QEvent::ContextMenu) {
            QContextMenuEvent* contextMenuEvent = static_cast<QContextMenuEvent*>(e);
            const QPoint globalPoint = contextMenuEvent->globalPos();
            if (o == status.angleUnitLabel)
                m_window.showAngleModeContextMenu(status.angleUnit->mapFromGlobal(globalPoint));
            else if (o == status.resultPrecisionLabel)
                m_window.showPrecisionContextMenu(status.resultPrecision->mapFromGlobal(globalPoint));
            else
                m_window.showResultFormatContextMenu(status.resultFormat->mapFromGlobal(globalPoint));
            return true;
        }
    }

    return false;
}
