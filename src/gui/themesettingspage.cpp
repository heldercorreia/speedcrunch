// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/themesettingspage.h"

#include "core/settings.h"
#include "gui/editor.h"
#include "gui/mainwindow.h"
#include "gui/syntaxhighlighter.h"
#include "gui/themeappearance.h"

#include <QColorDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QItemSelectionModel>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include <utility>

using ThemeAppearance::GeneratedThemeSurfaces;
using ThemeAppearance::ThemeScrollBarColors;
using ThemeAppearance::colorSchemeDisplayName;
using ThemeAppearance::generatedSurfaceColorsForScheme;
using ThemeAppearance::paletteForThemeSurface;
using ThemeAppearance::scrollBarColorsForSurfaceIndex;

namespace {

QString colorSchemeRoleLabel(ColorScheme::Role role)
{
    switch (role) {
    case ColorScheme::Number: return QStringLiteral("number");
    case ColorScheme::Parens: return QStringLiteral("parens");
    case ColorScheme::List: return QStringLiteral("list");
    case ColorScheme::Unit: return QStringLiteral("unit");
    case ColorScheme::Result: return QStringLiteral("result");
    case ColorScheme::Comment: return QStringLiteral("comment");
    case ColorScheme::Function: return QStringLiteral("function");
    case ColorScheme::Operator: return QStringLiteral("operator");
    case ColorScheme::Variable: return QStringLiteral("variable");
    case ColorScheme::Separator: return QStringLiteral("separator");
    case ColorScheme::Background: return QStringLiteral("background");
    case ColorScheme::Primary: return QStringLiteral("primary");
    }
    return QString();
}

void updateColorButtonStyle(QPushButton* button, const QColor& color)
{
    if (!button || !color.isValid())
        return;

    const QColor textColor = aaForegroundForBackground(color);

    button->setText(color.name());
    button->setMinimumWidth(button->fontMetrics().horizontalAdvance(QStringLiteral("#000000")) + 22);
    button->setStyleSheet(QStringLiteral(R"(
        QPushButton {
            background-color: %1;
            color: %2;
            border: 1px solid %2;
            border-radius: 3px;
            padding: 2px 8px;
        }
    )").arg(color.name(), textColor.name()));
}

bool colorSchemeMatchesFilter(const ColorScheme& scheme, ThemePolarity filter)
{
    const QColor background = scheme.colorForRole(ColorScheme::Background);
    const ThemePolarity polarity = themePolarityForBackground(background);

    return filter == ThemePolarity::Dark
        ? polarity == ThemePolarity::Dark
        : polarity == ThemePolarity::Light;
}

} // namespace

ThemeSettingsPage::ThemeSettingsPage(const PreviewMetrics& metrics,
                                     std::function<void()> applyToWindows, QWidget* parent)
    : SettingsPageWidget(parent)
    , m_metrics(metrics)
    , m_applyToWindows(std::move(applyToWindows))
    , m_roleEntries(ColorScheme::roleNames())
{
    setObjectName(QStringLiteral("ThemeSettingsPage"));

    auto* lightThemesGroup = new QGroupBox(MainWindow::tr("Light Themes"), this);
    auto* lightThemesLayout = new QVBoxLayout(lightThemesGroup);
    m_lightList = new QListWidget(lightThemesGroup);
    m_lightList->setObjectName(QStringLiteral("LightThemeList"));
    lightThemesLayout->addWidget(m_lightList);

    auto* darkThemesGroup = new QGroupBox(MainWindow::tr("Dark Themes"), this);
    auto* darkThemesLayout = new QVBoxLayout(darkThemesGroup);
    m_darkList = new QListWidget(darkThemesGroup);
    m_darkList->setObjectName(QStringLiteral("DarkThemeList"));
    darkThemesLayout->addWidget(m_darkList);

    auto* importButton = new QPushButton(MainWindow::tr("Import..."), this);
    importButton->setObjectName(QStringLiteral("ImportThemeButton"));
    importButton->setAutoDefault(false);
    auto* exportButton = new QPushButton(MainWindow::tr("Export..."), this);
    exportButton->setObjectName(QStringLiteral("ExportThemeButton"));
    exportButton->setAutoDefault(false);
    auto* fileButtons = new QHBoxLayout;
    fileButtons->addWidget(importButton);
    fileButtons->addWidget(exportButton);
    fileButtons->addStretch();

    auto* themesColumn = new QVBoxLayout;
    themesColumn->addWidget(lightThemesGroup);
    themesColumn->addWidget(darkThemesGroup);
    themesColumn->addLayout(fileButtons);
    themesColumn->addStretch();

    auto* previewGroup = new QGroupBox(MainWindow::tr("Preview"), this);
    auto* previewGroupLayout = new QVBoxLayout(previewGroup);
    m_previewWidget = new QWidget(previewGroup);
    m_previewWidget->setObjectName(QStringLiteral("ThemePreview"));
    auto* previewLayout = new QVBoxLayout(m_previewWidget);
    previewLayout->setContentsMargins(0, 0, 0, 0);
    previewLayout->setSpacing(0);

    auto* mainPreviewWidget = new QWidget(m_previewWidget);
    auto* mainPreviewLayout = new QHBoxLayout(mainPreviewWidget);
    mainPreviewLayout->setContentsMargins(0, 0, 0, 0);
    mainPreviewLayout->setSpacing(0);
    m_preview = new QPlainTextEdit(mainPreviewWidget);
    m_preview->setReadOnly(true);
    m_preview->setFrameShape(QFrame::NoFrame);
    m_preview->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_preview->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_preview->setPlainText(
        QStringLiteral("cos(2 · π + (3 / 2) · π)\n"
                       "= 0.98512127610111389784\n"
                       "\n"
                       "average({1;2;3;4;5}) ? Calculate the average of the list\n"
                       "= 3\n"
                       "\n"
                       "distance = 42 [km] + 195 [m] → [km] ? Marathon distance\n"
                       "= 42.195 km"));
    m_previewHighlighter = new SyntaxHighlighter(m_preview);
    m_previewScrollbarTrack = new QWidget(mainPreviewWidget);
    m_previewScrollbarTrack->setFixedWidth(m_metrics.scrollBarWidth > 0
        ? m_metrics.scrollBarWidth
        : m_previewScrollbarTrack->style()->pixelMetric(QStyle::PM_ScrollBarExtent));
    auto* previewScrollbarLayout = new QVBoxLayout(m_previewScrollbarTrack);
    previewScrollbarLayout->setContentsMargins(0, 0, 0, 0);
    previewScrollbarLayout->setSpacing(0);
    m_previewScrollbar = new QWidget(m_previewScrollbarTrack);
    m_previewScrollbar->setFixedHeight(28);
    previewScrollbarLayout->addWidget(m_previewScrollbar);
    previewScrollbarLayout->addStretch();
    mainPreviewLayout->addWidget(m_preview);
    mainPreviewLayout->addWidget(m_previewScrollbarTrack);
    previewLayout->addWidget(mainPreviewWidget);

    m_editorPreview = new Editor(m_previewWidget);
    m_editorPreview->setReadOnly(true);
    m_editorPreview->setFrameShape(QFrame::NoFrame);
    m_editorPreview->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_editorPreview->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_editorPreview->setText(QStringLiteral("sqrt(144) + sin(π / 2)"));
    m_editorPreview->setCustomCursorVisible(true);
    previewLayout->addWidget(m_editorPreview);
    previewGroupLayout->addWidget(m_previewWidget);

    auto* rolesGroup = new QGroupBox(MainWindow::tr("Colors"), this);
    auto* roleLayout = new QGridLayout(rolesGroup);
    roleLayout->setHorizontalSpacing(10);
    roleLayout->setVerticalSpacing(6);
    int roleIndex = 0;
    constexpr int roleRowsPerColumn = 6;
    for (const auto& roleEntry : std::as_const(m_roleEntries)) {
        const ColorScheme::Role role = roleEntry.second;
        auto* roleLabel = new QLabel(colorSchemeRoleLabel(role), rolesGroup);
        auto* colorButton = new QPushButton(rolesGroup);
        colorButton->setObjectName(QStringLiteral("ThemeColorButton_%1").arg(roleEntry.first));
        colorButton->setAutoDefault(false);
        colorButton->setAccessibleName(colorSchemeRoleLabel(role));
        m_roleButtons.insert(role, colorButton);
        const int row = roleIndex % roleRowsPerColumn;
        const int column = (roleIndex / roleRowsPerColumn) * 2;
        roleLayout->addWidget(colorButton, row, column);
        roleLayout->addWidget(roleLabel, row, column + 1);
        connect(colorButton, &QPushButton::clicked, this, [this, role]() { chooseColor(role); });
        ++roleIndex;
    }
    roleLayout->setColumnStretch(roleLayout->columnCount(), 1);

    auto* previewColumn = new QVBoxLayout;
    previewColumn->addWidget(previewGroup);
    previewColumn->addWidget(rolesGroup);
    previewColumn->addStretch();

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(themesColumn, 2);
    layout->addLayout(previewColumn, 3);

    for (QListWidget* list : {m_lightList, m_darkList}) {
        connect(list, &QListWidget::itemPressed, this, [this, list](QListWidgetItem*) {
            if (list->verticalScrollBar() != nullptr)
                m_pressedScrollValues.insert(list, list->verticalScrollBar()->value());
        });
        connect(list, &QListWidget::itemClicked, this, [this, list](QListWidgetItem*) {
            restorePressedScroll(list);
        });
        // Clearing a selection leaves the current item in place, so selecting
        // that same theme again must update the preview even when the
        // current item stays.
        connect(list, &QListWidget::itemSelectionChanged, this, [this, list]() {
            QListWidget* other = list == m_lightList ? m_darkList : m_lightList;
            handleThemeSelection(list, other, list->selectedItems().value(0));
        });
    }
    connect(importButton, &QPushButton::clicked, this, [this]() { importTheme(); });
    connect(exportButton, &QPushButton::clicked, this, [this]() { exportTheme(); });

    loadFromSettings();
}

bool ThemeSettingsPage::hasPendingChanges() const
{
    if (m_isCustomScheme || m_selectedSchemeName.isEmpty())
        return m_customEdited || m_loadedChoice != QLatin1String("Custom");
    return m_selectedSchemeName != m_loadedChoice;
}

bool ThemeSettingsPage::applyChanges()
{
    Settings* settings = Settings::instance();
    if (m_isCustomScheme || m_selectedSchemeName.isEmpty()) {
        settings->customColorSchemeJson =
            QString::fromUtf8(QJsonDocument(colorSchemeJsonObject()).toJson(QJsonDocument::Compact));
        settings->colorScheme = QStringLiteral("Custom");
    } else {
        settings->colorScheme = m_selectedSchemeName;
    }
    m_loadedChoice = settings->colorScheme;
    m_loadedCustomJson = settings->customColorSchemeJson;
    m_customEdited = false;
    if (m_applyToWindows)
        m_applyToWindows();
    emit pendingChangesChanged();
    return true;
}

void ThemeSettingsPage::discardChanges()
{
    loadFromSettings();
    emit pendingChangesChanged();
}

void ThemeSettingsPage::refresh()
{
    // Follow a theme changed elsewhere, such as by Reset All Settings.
    const Settings* settings = Settings::instance();
    if (hasPendingChanges())
        return;
    if (settings->colorScheme != m_loadedChoice
            || (m_loadedChoice == QLatin1String("Custom")
                && settings->customColorSchemeJson != m_loadedCustomJson)) {
        loadFromSettings();
    }
}

void ThemeSettingsPage::updateFromDialog(const SettingsDialog& dialog)
{
    // The preview shows the font that waits for Apply too.
    const QString fontText = dialog.value(QStringLiteral("displayFont")).toString();
    if (fontText.isEmpty() || fontText == m_previewFontText)
        return;
    m_previewFontText = fontText;
    QFont font;
    font.fromString(fontText);
    m_preview->setFont(font);
    m_editorPreview->setFont(font);
    m_editorPreview->setFixedHeight(QFontMetrics(font).lineSpacing() + m_metrics.editorPadding);
}

bool ThemeSettingsPage::search(const QStringList& words, const QString& context)
{
    bool found = false;
    for (QListWidget* list : {m_lightList, m_darkList}) {
        for (int row = 0; row < list->count(); ++row) {
            QListWidgetItem* item = list->item(row);
            const bool matches = matchesSearch(item->text(), words, context);
            item->setHidden(!words.isEmpty() && !matches);
            found = found || matches;
        }
    }
    return found;
}

void ThemeSettingsPage::focusFirstMatch()
{
    for (QListWidget* list : {m_lightList, m_darkList}) {
        for (int row = 0; row < list->count(); ++row) {
            if (!list->item(row)->isHidden()) {
                list->setCurrentRow(row, QItemSelectionModel::NoUpdate);
                list->setFocus(Qt::OtherFocusReason);
                return;
            }
        }
    }
}

void ThemeSettingsPage::loadFromSettings()
{
    const Settings* settings = Settings::instance();
    m_loadedChoice = settings->colorScheme;
    m_loadedCustomJson = settings->customColorSchemeJson;
    m_customEdited = false;
    m_selectedSchemeName = settings->colorScheme == QLatin1String("Custom")
        ? QString() : settings->colorScheme;
    m_isCustomScheme = m_selectedSchemeName.isEmpty();
    ColorScheme scheme = ColorScheme::loadByName(settings->colorScheme);
    if (!scheme.isValid())
        scheme = ColorScheme(QJsonDocument::fromJson(settings->customColorSchemeJson.toUtf8()));
    if (!scheme.isValid())
        scheme = ColorScheme::loadByName(QStringLiteral("Terminal"));
    if (!scheme.isValid())
        scheme = ColorScheme(QJsonDocument(QJsonObject()));
    setColorsFromScheme(scheme);
    applyColorsToControls();
    applyPreview();
    populateThemeLists();
}

void ThemeSettingsPage::setColorsFromScheme(const ColorScheme& scheme)
{
    for (const auto& roleEntry : std::as_const(m_roleEntries))
        m_colorsByRole[roleEntry.second] = scheme.colorForRole(roleEntry.second);
    m_primaryColorExplicit = scheme.hasColorForRole(ColorScheme::Primary);
    if (!m_primaryColorExplicit) {
        const QColor generatedPrimary =
            generatePrimaryFromBackground(m_colorsByRole.value(ColorScheme::Background));
        if (generatedPrimary.isValid())
            m_colorsByRole[ColorScheme::Primary] = generatedPrimary;
    }
}

QJsonObject ThemeSettingsPage::colorSchemeJsonObject() const
{
    QJsonObject object;
    object.insert(QStringLiteral("$schema"), QString::fromLatin1(ColorScheme::SchemaDraft));
    object.insert(QStringLiteral("$id"), QString::fromLatin1(ColorScheme::SchemaId));
    for (const auto& roleEntry : std::as_const(m_roleEntries)) {
        if (roleEntry.second == ColorScheme::Primary && !m_primaryColorExplicit)
            continue;
        object.insert(roleEntry.first, m_colorsByRole.value(roleEntry.second).name());
    }
    return object;
}

void ThemeSettingsPage::applyColorsToControls()
{
    for (const auto& roleEntry : std::as_const(m_roleEntries))
        updateColorButtonStyle(m_roleButtons.value(roleEntry.second),
                               m_colorsByRole.value(roleEntry.second));
}

void ThemeSettingsPage::applyPreview()
{
    const ColorScheme scheme = ColorScheme::fromJsonObject(colorSchemeJsonObject());
    const GeneratedThemeSurfaces surfaces = generatedSurfaceColorsForScheme(scheme);
    m_previewWidget->setAutoFillBackground(true);
    m_previewWidget->setAttribute(Qt::WA_StyledBackground, true);
    m_previewWidget->setStyleSheet(QStringLiteral("QWidget#ThemePreview { background-color: %1; }")
                                       .arg(surfaces.result.background.name()));
    m_previewHighlighter->setColorScheme(ColorScheme::fromJsonObject(scheme.toJsonObject()));
    const QPalette resultPalette = paletteForThemeSurface(m_preview->palette(), surfaces.result);
    m_preview->setPalette(resultPalette);
    m_preview->viewport()->setPalette(resultPalette);
    m_preview->setStyleSheet(QStringLiteral("QPlainTextEdit { background-color: %1; color: %2; }")
                                 .arg(surfaces.result.background.name(),
                                      surfaces.result.foreground.name()));
    m_previewHighlighter->rehighlight();
    const ThemeScrollBarColors resultScrollBars = scrollBarColorsForSurfaceIndex(surfaces, 1);
    m_previewScrollbarTrack->setStyleSheet(QStringLiteral("background-color: %1;")
                                               .arg(resultScrollBars.track.name()));
    m_previewScrollbar->setStyleSheet(QStringLiteral("background-color: %1; border-radius: 4px;")
                                          .arg(resultScrollBars.thumb.name()));

    m_editorPreview->setThemeSurfaceColor(surfaces.editorAndLists.background,
                                          surfaces.result.background);
    m_editorPreview->setThemePreviewColorScheme(scheme);
    m_editorPreview->setThemePrimaryColor(surfaces.primary.background, true);
    m_editorPreview->setCustomCursorVisible(true);
    m_editorPreview->rehighlight();
}

void ThemeSettingsPage::restoreScroll(QListWidget* list, int scrollValue)
{
    if (list == nullptr || list->verticalScrollBar() == nullptr)
        return;
    list->verticalScrollBar()->setValue(scrollValue);
    QPointer<QListWidget> guardedList(list);
    QTimer::singleShot(0, this, [guardedList, scrollValue]() {
        if (guardedList != nullptr && guardedList->verticalScrollBar() != nullptr)
            guardedList->verticalScrollBar()->setValue(scrollValue);
    });
}

void ThemeSettingsPage::restorePressedScroll(QListWidget* list)
{
    if (m_pressedScrollValues.contains(list))
        restoreScroll(list, m_pressedScrollValues.take(list));
}

void ThemeSettingsPage::clearSelection(QListWidget* list)
{
    const int scrollValue = list->verticalScrollBar() ? list->verticalScrollBar()->value() : 0;
    const QSignalBlocker blocker(list);
    list->clearSelection();
    restoreScroll(list, scrollValue);
}

void ThemeSettingsPage::populateThemeList(QListWidget* list, ThemePolarity filter, const QStringList& schemeNames)
{
    const QSignalBlocker blocker(list);
    list->clear();
    for (const QString& schemeName : schemeNames) {
        const ColorScheme scheme = ColorScheme::loadByName(schemeName);
        if (!scheme.isValid() || !colorSchemeMatchesFilter(scheme, filter))
            continue;
        auto* item = new QListWidgetItem(colorSchemeDisplayName(schemeName, scheme), list);
        item->setData(Qt::UserRole, schemeName);
    }
    const int visibleRows = qMin(list->count(), 7);
    const int rowHeight = list->sizeHintForRow(0) > 0
        ? list->sizeHintForRow(0) : list->fontMetrics().height() + 6;
    list->setMaximumHeight(rowHeight * visibleRows + list->frameWidth() * 2);
}

bool ThemeSettingsPage::showSelectedTheme(QListWidget* list)
{
    if (m_selectedSchemeName.isEmpty())
        return false;
    for (int row = 0; row < list->count(); ++row) {
        QListWidgetItem* item = list->item(row);
        if (item->data(Qt::UserRole).toString() != m_selectedSchemeName)
            continue;
        const QSignalBlocker blocker(list);
        list->setCurrentItem(item);
        item->setSelected(true);
        list->scrollToItem(item);
        return true;
    }
    return false;
}

void ThemeSettingsPage::populateThemeLists()
{
    const QStringList schemeNames = ColorScheme::enumerate();
    populateThemeList(m_lightList, ThemePolarity::Light, schemeNames);
    populateThemeList(m_darkList, ThemePolarity::Dark, schemeNames);
    if (showSelectedTheme(m_lightList))
        clearSelection(m_darkList);
    else if (showSelectedTheme(m_darkList))
        clearSelection(m_lightList);
}

void ThemeSettingsPage::handleThemeSelection(QListWidget* currentList, QListWidget* otherList, QListWidgetItem* current)
{
    if (current == nullptr)
        return;
    clearSelection(otherList);
    const QString schemeName = current->data(Qt::UserRole).toString();
    const ColorScheme scheme = ColorScheme::loadByName(schemeName);
    if (!scheme.isValid())
        return;
    m_selectedSchemeName = schemeName;
    m_isCustomScheme = false;
    m_customEdited = false;
    setColorsFromScheme(scheme);
    applyColorsToControls();
    applyPreview();
    restorePressedScroll(currentList);
    emit pendingChangesChanged();
}

void ThemeSettingsPage::chooseColor(ColorScheme::Role role)
{
    const QColor chosen = QColorDialog::getColor(
        m_colorsByRole.value(role), this,
        MainWindow::tr("Select color for %1").arg(colorSchemeRoleLabel(role)));
    if (!chosen.isValid())
        return;
    m_colorsByRole[role] = chosen;
    if (role == ColorScheme::Primary)
        m_primaryColorExplicit = true;
    if (role == ColorScheme::Background && !m_primaryColorExplicit) {
        const QColor generatedPrimary = generatePrimaryFromBackground(chosen);
        if (generatedPrimary.isValid())
            m_colorsByRole[ColorScheme::Primary] = generatedPrimary;
    }
    // Changing a color makes a custom theme from the shown one.
    m_selectedSchemeName.clear();
    m_isCustomScheme = true;
    m_customEdited = true;
    clearSelection(m_lightList);
    clearSelection(m_darkList);
    applyColorsToControls();
    applyPreview();
    emit pendingChangesChanged();
}

QString ThemeSettingsPage::writableColorSchemesPath()
{
    const auto colorSchemePaths = ColorScheme::fileSystemSearchPaths();
    const QString path = colorSchemePaths.isEmpty() ? QString() : colorSchemePaths.constFirst();
    if (!path.isEmpty())
        QDir().mkpath(path);
    return path;
}

void ThemeSettingsPage::importTheme()
{
    const QString filePath = QFileDialog::getOpenFileName(
        this, MainWindow::tr("Import Theme"),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
        MainWindow::tr("Theme file (*.json);;All files (*)"));
    if (filePath.isEmpty())
        return;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::critical(this, MainWindow::tr("Error"),
                              MainWindow::tr("Can't read from file %1").arg(filePath));
        return;
    }
    const ColorScheme importedScheme(QJsonDocument::fromJson(file.readAll()));
    if (!importedScheme.isValid()) {
        QMessageBox::critical(this, MainWindow::tr("Error"), MainWindow::tr("Invalid theme file."));
        return;
    }
    const QFileInfo importFileInfo(filePath);
    const QString themeName = importFileInfo.completeBaseName();
    if (ColorScheme::isBuiltInName(themeName)) {
        QMessageBox::critical(
            this, MainWindow::tr("Error"),
            MainWindow::tr("Can't import theme \"%1\" because it conflicts with a built-in theme.")
                .arg(themeName));
        return;
    }
    const QString colorSchemesPath = writableColorSchemesPath();
    if (colorSchemesPath.isEmpty()) {
        QMessageBox::critical(this, MainWindow::tr("Error"),
                              MainWindow::tr("Can't find a writable theme folder."));
        return;
    }
    const QString destinationPath = QDir(colorSchemesPath).filePath(themeName + QLatin1String(".json"));
    if (QFileInfo::exists(destinationPath)) {
        const QMessageBox::StandardButton answer = QMessageBox::question(
            this, MainWindow::tr("Overwrite Theme"),
            MainWindow::tr("A custom theme named \"%1\" already exists. Do you want to overwrite it?")
                .arg(themeName),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return;
        const QFileInfo destinationFileInfo(destinationPath);
        if (destinationFileInfo.absoluteFilePath() != importFileInfo.absoluteFilePath()
                && !QFile::remove(destinationPath)) {
            QMessageBox::critical(this, MainWindow::tr("Error"),
                                  MainWindow::tr("Can't overwrite theme file %1").arg(destinationPath));
            return;
        }
    }
    if (QFileInfo(destinationPath).absoluteFilePath() != importFileInfo.absoluteFilePath()
            && !QFile::copy(filePath, destinationPath)) {
        QMessageBox::critical(this, MainWindow::tr("Error"),
                              MainWindow::tr("Can't copy theme file to %1").arg(destinationPath));
        return;
    }
    for (const auto& roleEntry : std::as_const(m_roleEntries))
        m_colorsByRole[roleEntry.second] = importedScheme.colorForRole(roleEntry.second);
    m_primaryColorExplicit = importedScheme.hasColorForRole(ColorScheme::Primary);
    m_selectedSchemeName = themeName;
    m_isCustomScheme = false;
    m_customEdited = false;
    applyColorsToControls();
    populateThemeLists();
    applyPreview();
    emit pendingChangesChanged();
}

void ThemeSettingsPage::exportTheme()
{
    QString colorSchemesPath;
    if (!m_selectedSchemeName.isEmpty()) {
        const QString selectedSchemePath = ColorScheme::filePathForName(m_selectedSchemeName);
        if (!selectedSchemePath.startsWith(QLatin1Char(':'))) {
            const QFileInfo selectedSchemeInfo(selectedSchemePath);
            if (selectedSchemeInfo.exists())
                colorSchemesPath = selectedSchemeInfo.absolutePath();
        }
    }
    const auto colorSchemePaths = ColorScheme::fileSystemSearchPaths();
    if (colorSchemesPath.isEmpty()) {
        for (const auto& path : colorSchemePaths) {
            if (QDir(path).exists()) {
                colorSchemesPath = path;
                break;
            }
        }
    }
    if (colorSchemesPath.isEmpty() && !colorSchemePaths.isEmpty())
        colorSchemesPath = colorSchemePaths.constFirst();
    if (!colorSchemesPath.isEmpty())
        QDir().mkpath(colorSchemesPath);
    QString filePath = QFileDialog::getSaveFileName(
        this, MainWindow::tr("Export Theme"), colorSchemesPath,
        MainWindow::tr("Theme file (*.json);;All files (*)"));
    if (filePath.isEmpty())
        return;
    if (!filePath.endsWith(QLatin1String(".json"), Qt::CaseInsensitive))
        filePath += QLatin1String(".json");
    const QFileInfo exportFileInfo(filePath);
    if (ColorScheme::isBuiltInName(exportFileInfo.completeBaseName())) {
        QMessageBox::critical(
            this, MainWindow::tr("Error"),
            MainWindow::tr("Can't export theme as \"%1\" because it conflicts with a built-in theme.")
                .arg(exportFileInfo.completeBaseName()));
        return;
    }
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::critical(this, MainWindow::tr("Error"),
                              MainWindow::tr("Can't write to file %1").arg(filePath));
        return;
    }
    file.write(QJsonDocument(colorSchemeJsonObject()).toJson(QJsonDocument::Indented));
    file.close();
    if (ColorScheme::loadFromFile(filePath).isValid()) {
        m_selectedSchemeName = exportFileInfo.completeBaseName();
        m_isCustomScheme = false;
        m_customEdited = false;
        populateThemeLists();
        emit pendingChangesChanged();
    }
}
