// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "tests/ui/mainwindowtesthelpers.h"
#include "gui/settings/settingsdialog.h"

#include <algorithm>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QWheelEvent>
#include <QtTest/qtestspontaneevent.h>

using namespace MainWindowTestHelpers;

class TestBitfieldUi : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void init() { UiTestFixture::resetSettings(); }
    void bitfield_selected_bit_keeps_primary_fill_while_hovered();
    void themed_bit_keeps_system_summary_popup_colors();
    void system_bitfield_keeps_on_and_off_bits_distinct_data();
    void system_bitfield_keeps_on_and_off_bits_distinct();
    void system_bitfield_paints_background_data();
    void system_bitfield_paints_background();
    void system_bitfield_background_is_visible_in_window_data();
    void system_bitfield_background_is_visible_in_window();
    void system_bitfield_hover_shows_when_button_matches_base();
    void bitfield_buttons_use_configured_generated_shades();
    void repeated_bit_theme_keeps_state_repainting();
    void system_bitfield_repeated_theme_refresh_keeps_current_bit_colors_data();
    void system_bitfield_repeated_theme_refresh_keeps_current_bit_colors();
    void bitfield_rows_never_overlap_data();
    void bitfield_rows_never_overlap();
    void bitfield_buttons_follow_dock_shape_data();
    void bitfield_buttons_follow_dock_shape();
    void opened_bitfield_uses_minimum_height_data();
    void opened_bitfield_uses_minimum_height();
    void side_bitfield_narrows_to_one_byte();
    void bottom_bitfield_moves_buttons_below_for_fewer_rows();
    void bits_follow_result_after_evaluation_data();
    void bits_follow_result_after_evaluation();
    void bit_changes_replace_expression_or_selection();
    void shifting_zero_keeps_editor();
    void bitfield_scales_with_dock_size_data();
    void bitfield_scales_with_dock_size();
    void bitfield_wheel_shifts_without_scaling();
    void bitfield_width_change_fits_buttons_beside_bits();
    void bitfield_width_choice_survives_relaunch();
    void bitfield_width_settings_follow_menu_and_apply_to_all_windows();
    void bitfield_operations_use_selected_width_data();
    void bitfield_operations_use_selected_width();
    void bitfield_width_switch_preserves_wider_value();
    void bitfield_follows_active_pane_data();
    void bitfield_follows_active_pane();
};

void TestBitfieldUi::initTestCase()
{
    // Fail before a file-operation test can open an unhandled error dialog.
    for (const QString& path : {Settings::getConfigPath(), Settings::getDataPath(),
                                Settings::getCachePath()}) {
        QVERIFY2(QDir().mkpath(path),
                 qPrintable(QStringLiteral("Cannot create test storage at %1").arg(path)));
        QTemporaryFile probe(QDir(path).filePath(QStringLiteral("storage-probe-XXXXXX")));
        QVERIFY2(probe.open(),
                 qPrintable(QStringLiteral("Cannot write test storage at %1: %2")
                                .arg(path, probe.errorString())));
    }
}

void TestBitfieldUi::bitfield_selected_bit_keeps_primary_fill_while_hovered()
{
    const QColor background(QStringLiteral("#202124"));
    const QColor foreground(QStringLiteral("#d6d8dc"));
    const QColor hoverBackground(QStringLiteral("#4a5568"));
    const QColor hoverForeground(QStringLiteral("#f8fafc"));
    const QColor primaryBackground(QStringLiteral("#2f80ed"));
    const QColor primaryForeground(QStringLiteral("#ffffff"));
    const QColor popupBackground(QStringLiteral("#30384a"));
    const QColor popupForeground(QStringLiteral("#f4f7ff"));
    const QColor popupOutline(QStringLiteral("#596274"));

    BitWidget bit(3);
    bit.setThemeColors(background,
                       foreground,
                       hoverBackground,
                       hoverForeground,
                       primaryBackground,
                       primaryForeground);
    bit.setToolTipThemeColors(popupBackground, popupForeground, popupOutline, 8);
    bit.resize(48, 48);
    bit.show();
    QVERIFY(QTest::qWaitForWindowExposed(&bit));

    const QPoint sampledFill(4, 4);
    // Test the hover response without depending on desktop cursor placement
    // or activation of this small top-level widget.
    const QPoint center = bit.rect().center();
    QEnterEvent enter(center, center, bit.mapToGlobal(center));
    QApplication::sendEvent(&bit, &enter);
    QTRY_VERIFY(bit.underMouse());
    QCOMPARE(bit.toolTip(), QString());
    QFrame* summaryPopup = bit.findChild<QFrame*>(QStringLiteral("bitSummaryPopup"));
    QTRY_VERIFY(summaryPopup != nullptr && summaryPopup->isVisible());
    QLabel* summaryPopupLabel =
        summaryPopup->findChild<QLabel*>(QStringLiteral("bitSummaryPopupLabel"));
    QVERIFY(summaryPopupLabel != nullptr);
    QCOMPARE(summaryPopupLabel->text(), QStringLiteral("2<sup>3</sup> = 8"));
    QVERIFY(summaryPopup->styleSheet().contains(popupBackground.name()));
    QVERIFY(summaryPopup->styleSheet().contains(popupForeground.name()));
    QVERIFY(summaryPopup->styleSheet().contains(QStringLiteral("border: %1px solid %2")
                                                    .arg(UiConfig::PopupOutlineStrokeWidth)
                                                    .arg(popupOutline.name())));
    QVERIFY(!summaryPopup->mask().isEmpty());
    QTRY_COMPARE(bit.grab().toImage().pixelColor(sampledFill).name(),
                 hoverBackground.name());

    bit.setState(true);
    QTRY_COMPARE(bit.grab().toImage().pixelColor(sampledFill).name(),
                 primaryBackground.name());
}

void TestBitfieldUi::themed_bit_keeps_system_summary_popup_colors()
{
    // Hybrid themes the bitfield but leaves tooltips to the system style.
    const QColor background(QStringLiteral("#202124"));
    const QColor hoverBackground(QStringLiteral("#4a5568"));
    BitWidget bit(3);
    bit.setThemeColors(background,
                       QColor(QStringLiteral("#d6d8dc")),
                       hoverBackground,
                       QColor(QStringLiteral("#f8fafc")),
                       QColor(QStringLiteral("#2f80ed")),
                       QColor(QStringLiteral("#ffffff")));
    bit.setToolTipThemeColors(QColor(), QColor(), QColor(), 0);
    bit.resize(48, 48);
    bit.show();
    QVERIFY(QTest::qWaitForWindowExposed(&bit));

    const QPoint center = bit.rect().center();
    QEnterEvent enter(center, center, bit.mapToGlobal(center));
    QApplication::sendEvent(&bit, &enter);
    QFrame* summaryPopup = bit.findChild<QFrame*>(QStringLiteral("bitSummaryPopup"));
    QTRY_VERIFY(summaryPopup != nullptr && summaryPopup->isVisible());
    QLabel* summaryPopupLabel =
        summaryPopup->findChild<QLabel*>(QStringLiteral("bitSummaryPopupLabel"));
    QVERIFY(summaryPopupLabel != nullptr);
    QVERIFY(summaryPopup->styleSheet().isEmpty());
    // The bit's own stylesheet must not reach the popup label.
    const QColor labelFill = summaryPopup->grab().toImage().pixelColor(
        summaryPopupLabel->geometry().topLeft() + QPoint(1, 1));
    QVERIFY2(labelFill != background && labelFill != hoverBackground,
             qPrintable(labelFill.name()));
}

void TestBitfieldUi::system_bitfield_keeps_on_and_off_bits_distinct_data()
{
    QTest::addColumn<bool>("dark");
    QTest::addColumn<bool>("switchFromTheme");
    QTest::newRow("dark-system-startup") << true << false;
    QTest::newRow("light-system-startup") << false << false;
    QTest::newRow("dark-switch-from-theme") << true << true;
    QTest::newRow("light-switch-from-theme") << false << true;
}

void TestBitfieldUi::system_bitfield_keeps_on_and_off_bits_distinct()
{
    QFETCH(bool, dark);
    QFETCH(bool, switchFromTheme);
    MainWindowStateGuard guard;
    const QPalette originalPalette = QApplication::palette();
    const auto restorePalette = qScopeGuard([originalPalette]() { QApplication::setPalette(originalPalette); });
    const auto systemPalette = [originalPalette](bool dark) {
        QPalette palette = originalPalette;
        palette.setColor(QPalette::Window, QColor(dark ? "#202020" : "#eeeeee"));
        palette.setColor(QPalette::WindowText, QColor(dark ? "#ffffff" : "#000000"));
        palette.setColor(QPalette::Base, QColor(dark ? "#2b2b2b" : "#ffffff"));
        palette.setColor(QPalette::Text, palette.color(QPalette::WindowText));
        // Some system palettes use the same neutral shade for both roles.
        palette.setColor(QPalette::Mid, palette.color(QPalette::Window));
        palette.setColor(QPalette::Button, QColor(dark ? "#383838" : "#dddddd"));
        palette.setColor(QPalette::ButtonText, palette.color(QPalette::WindowText));
        palette.setColor(QPalette::Highlight, QColor(dark ? "#246fc0" : "#185ca8"));
        palette.setColor(QPalette::HighlightedText, QColor("#ffffff"));
        return palette;
    };
    QApplication::setPalette(systemPalette(dark));
    guard.settings->dockAppearance = switchFromTheme ? Settings::DockAppearanceSpeedCrunch : Settings::DockAppearanceSystem;
    guard.settings->bitfieldVisible = true;
    guard.settings->windowState.clear();
    guard.settings->sessionLayoutJson.clear();
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QActionGroup* appearance = window.findChild<QActionGroup*>(QStringLiteral("DockAppearanceActions"));
    QVERIFY(appearance);
    if (switchFromTheme)
        appearance->actions().at(0)->trigger();
    BitFieldWidget* field = window.findChild<BitFieldWidget*>();
    QVERIFY(field);
    QDockWidget* dock = window.findChild<QDockWidget*>(QStringLiteral("BitfieldDock"));
    QVERIFY(dock);
    dock->setFloating(true);
    dock->resize(700, 240);
    dock->move(20, 20);
    dock->show();
    QVERIFY(QTest::qWaitForWindowExposed(dock));
    BitWidget* onBit = nullptr;
    BitWidget* offBit = nullptr;
    for (BitWidget* bit : field->findChildren<BitWidget*>()) {
        if (bit->text() == QStringLiteral("0"))
            onBit = bit;
        if (bit->text() == QStringLiteral("1"))
            offBit = bit;
    }
    QVERIFY(onBit);
    QVERIFY(offBit);
    field->clear();
    onBit->setState(true);
    offBit->setState(false);
    const auto fill = [](BitWidget* bit) {
        const QImage image = bit->grab().toImage();
        const int inset = qRound(2 * bit->devicePixelRatioF());
        return image.pixelColor(inset, inset).rgba();
    };
    // Hover the bits without depending on desktop cursor placement, as above.
    // The floating dock is a separate native window, and crossing events for
    // the real pointer, such as X11 sends while windows are mapped and stacked,
    // can arrive after a synthesized move and undo its hover.
    const auto hover = [onBit, offBit](BitWidget* bit) {
        for (BitWidget* other : {onBit, offBit}) {
            if (other != bit && other->underMouse()) {
                QEvent leave(QEvent::Leave);
                QApplication::sendEvent(other, &leave);
            }
        }
        if (bit) {
            const QPoint center = bit->rect().center();
            QEnterEvent enter(center, center, bit->mapToGlobal(center));
            QApplication::sendEvent(bit, &enter);
        }
        return onBit->underMouse() == (bit == onBit) && offBit->underMouse() == (bit == offBit);
    };
    for (bool useDark : {dark, !dark}) {
        const QPalette palette = systemPalette(useDark);
        QApplication::setPalette(palette);
        QVERIFY(hover(nullptr));
        QTRY_COMPARE(fill(onBit), palette.color(QPalette::Highlight).rgba());
        QTRY_COMPARE(fill(offBit), palette.color(QPalette::Base).rgba());
        QVERIFY(fill(onBit) != fill(offBit));
        QCOMPARE(onBit->palette().color(QPalette::WindowText).rgba(), palette.color(QPalette::HighlightedText).rgba());

        QVERIFY(hover(offBit));
        QTRY_COMPARE(fill(offBit), palette.color(QPalette::Button).rgba());
        QVERIFY(fill(onBit) != fill(offBit));
        QVERIFY(hover(onBit));
        QTRY_COMPARE(fill(onBit), palette.color(QPalette::Highlight).rgba());

        QSignalSpy changes(field, &BitFieldWidget::bitsChanged);
        QTest::mouseClick(onBit, Qt::LeftButton);
        QVERIFY(!onBit->state());
        QTRY_COMPARE(fill(onBit), palette.color(QPalette::Button).rgba());
        QCOMPARE(changes.count(), 1);
        QCOMPARE(changes.takeFirst().at(0).toString(), QStringLiteral("0b0"));
        QTest::mouseClick(onBit, Qt::LeftButton);
        QVERIFY(onBit->state());
        QTRY_COMPARE(fill(onBit), palette.color(QPalette::Highlight).rgba());
        QCOMPARE(changes.count(), 1);
        QCOMPARE(changes.takeFirst().at(0).toString(), QStringLiteral("0b1"));
    }
}

void TestBitfieldUi::system_bitfield_paints_background_data()
{
    QTest::addColumn<bool>("dark");
    QTest::addColumn<bool>("floating");
    QTest::addColumn<bool>("switchFromTheme");
    for (bool dark : {false, true}) {
        for (bool floating : {false, true}) {
            for (bool switchFromTheme : {false, true}) {
                const QString name = QStringLiteral("%1-%2-%3")
                    .arg(dark ? "dark" : "light", floating ? "floating" : "attached",
                         switchFromTheme ? "switch-from-theme" : "system-startup");
                QTest::newRow(qPrintable(name)) << dark << floating << switchFromTheme;
            }
        }
    }
}

void TestBitfieldUi::system_bitfield_paints_background()
{
    QFETCH(bool, dark);
    QFETCH(bool, floating);
    QFETCH(bool, switchFromTheme);
    MainWindowStateGuard guard;
    const QPalette original = QApplication::palette();
    const auto restorePalette = qScopeGuard([original]() { QApplication::setPalette(original); });
    QPalette native = original;
    native.setColor(QPalette::Window, QColor(dark ? "#202020" : "#eeeeee"));
    native.setColor(QPalette::WindowText, QColor(dark ? "#ffffff" : "#000000"));
    native.setColor(QPalette::Base, QColor(dark ? "#2b2b2b" : "#ffffff"));
    QApplication::setPalette(native);
    guard.settings->dockAppearance = switchFromTheme ? Settings::DockAppearanceSpeedCrunch : Settings::DockAppearanceSystem;
    guard.settings->colorScheme = QStringLiteral("Custom");
    guard.settings->customColorSchemeJson = themeJsonString(
        QJsonObject{{QStringLiteral("background"), QStringLiteral("#631840")}});
    guard.settings->bitfieldVisible = true;
    guard.settings->windowState.clear();
    guard.settings->sessionLayoutJson.clear();
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QDockWidget* dock = window.findChild<QDockWidget*>(QStringLiteral("BitfieldDock"));
    BitFieldWidget* field = window.findChild<BitFieldWidget*>();
    QActionGroup* appearance = window.findChild<QActionGroup*>(QStringLiteral("DockAppearanceActions"));
    QVERIFY(dock);
    QVERIFY(field);
    QVERIFY(appearance);
    dock->setFloating(floating);
    dock->show();
    dock->raise();
    const auto background = [field]() {
        const QImage image = field->grab().toImage();
        const int inset = qRound(2 * field->devicePixelRatioF());
        return image.pixelColor(inset, inset).rgba();
    };
    if (!switchFromTheme)
        QTRY_COMPARE(background(), native.color(QPalette::Base).rgba());
    else
        QTRY_VERIFY(background() != native.color(QPalette::Base).rgba());
    for (int cycle = 0; cycle < 2; ++cycle) {
        appearance->actions().at(0)->trigger();
        QTRY_COMPARE(background(), native.color(QPalette::Base).rgba());
        native.setColor(QPalette::Base, QColor(cycle ? "#303030" : "#f8f8f8"));
        QApplication::setPalette(native);
        QTRY_COMPARE(background(), native.color(QPalette::Base).rgba());
        appearance->actions().at(1)->trigger();
        QTRY_VERIFY(background() != native.color(QPalette::Base).rgba());
    }
}

void TestBitfieldUi::system_bitfield_background_is_visible_in_window_data()
{
    system_bitfield_paints_background_data();
}

void TestBitfieldUi::system_bitfield_background_is_visible_in_window()
{
    QFETCH(bool, dark);
    QFETCH(bool, floating);
    QFETCH(bool, switchFromTheme);
    MainWindowStateGuard guard;
    const QPalette original = QApplication::palette();
    const auto restorePalette = qScopeGuard([original]() { QApplication::setPalette(original); });
    QPalette native = original;
    native.setColor(QPalette::Window, QColor(dark ? "#202020" : "#eeeeee"));
    native.setColor(QPalette::WindowText, QColor(dark ? "#ffffff" : "#000000"));
    native.setColor(QPalette::Base, QColor(dark ? "#2b2b2b" : "#ffffff"));
    QApplication::setPalette(native);
    guard.settings->dockAppearance = switchFromTheme ? Settings::DockAppearanceSpeedCrunch : Settings::DockAppearanceSystem;
    guard.settings->colorScheme = QStringLiteral("Custom");
    guard.settings->customColorSchemeJson = themeJsonString(
        QJsonObject{{QStringLiteral("background"), QStringLiteral("#062852")}});
    guard.settings->bitfieldVisible = true;
    guard.settings->constantsDockVisible = true;
    guard.settings->windowState.clear();
    guard.settings->sessionLayoutJson.clear();
    MainWindow window(false);
    window.resize(1000, 700);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QDockWidget* dock = window.findChild<QDockWidget*>(QStringLiteral("BitfieldDock"));
    BitFieldWidget* field = window.findChild<BitFieldWidget*>();
    QActionGroup* appearance = window.findChild<QActionGroup*>(QStringLiteral("DockAppearanceActions"));
    QVERIFY(dock);
    QVERIFY(field);
    QVERIFY(appearance);
    window.addDockWidget(Qt::RightDockWidgetArea, dock);
    dock->setFloating(floating);
    dock->show();
    dock->raise();
    const auto background = [field]() {
        // Capture the parent so QWidget::grab cannot force a hidden background fill.
        QWidget* root = field->window();
        const QImage image = root->grab().toImage();
        const QPoint point = field->mapTo(root, QPoint(2, 2));
        return image.pixelColor(qRound(point.x() * root->devicePixelRatioF()),
                                qRound(point.y() * root->devicePixelRatioF())).rgba();
    };
    if (switchFromTheme)
        appearance->actions().at(0)->trigger();
    QTRY_COMPARE(background(), native.color(QPalette::Base).rgba());
    for (int cycle = 0; cycle < 2; ++cycle) {
        appearance->actions().at(1)->trigger();
        QTRY_VERIFY(background() != native.color(QPalette::Base).rgba());
        appearance->actions().at(0)->trigger();
        QTRY_COMPARE(background(), native.color(QPalette::Base).rgba());
        native.setColor(QPalette::Base, QColor(cycle ? "#303030" : "#f8f8f8"));
        QApplication::setPalette(native);
        QTRY_COMPARE(background(), native.color(QPalette::Base).rgba());
    }
}

void TestBitfieldUi::system_bitfield_hover_shows_when_button_matches_base()
{
    const QPalette original = QApplication::palette();
    const auto restorePalette = qScopeGuard([original]() { QApplication::setPalette(original); });
    QPalette palette = original;
    const QColor base("#ffffff");
    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::Text, Qt::black);
    // Windows 11 light mode uses translucent white for buttons.
    palette.setColor(QPalette::Button, QColor(0xff, 0xff, 0xff, 0xb3));
    QApplication::setPalette(palette);
    BitFieldWidget field;
    field.setThemeColors(QColor(), QColor());
    field.show();
    QVERIFY(QTest::qWaitForWindowExposed(&field));
    BitWidget* bit = field.findChild<BitWidget*>();
    QVERIFY(bit);
    const auto fill = [bit]() {
        const QImage image = bit->grab().toImage();
        const int inset = qRound(2 * bit->devicePixelRatioF());
        return image.pixelColor(inset, inset).rgba();
    };
    QTRY_COMPARE(fill(), base.rgba());
    const QPoint center = bit->rect().center();
    QEnterEvent enter(center, center, bit->mapToGlobal(center));
    QApplication::sendEvent(bit, &enter);
    QVERIFY(bit->underMouse());
    QTRY_COMPARE(fill(), base.darker(108).rgba());
}

void TestBitfieldUi::bitfield_buttons_use_configured_generated_shades()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    settings->colorScheme = QStringLiteral("Custom");
    settings->customColorSchemeJson = themeJsonString(QJsonObject{{QStringLiteral("background"), QStringLiteral("#e5eee8")}});
    settings->bitfieldVisible = true;
    settings->keypadVisible = false;

    const QVector<QColor> shades =
        generateOklchShades(QColor(QStringLiteral("#e5eee8")), 6, ThemePolarity::Light);
    const QVector<QColor> foregrounds = aaForegroundsForBackgrounds(shades);
    const QColor buttonFill = shades.at(UiConfig::BitfieldButtonFillShade);
    const QColor buttonForeground = foregrounds.at(UiConfig::BitfieldButtonFillShade);
    const QColor buttonHoverFill = shades.at(UiConfig::BitfieldButtonHoverFillShade);
    const QColor buttonHoverForeground =
        foregrounds.at(UiConfig::BitfieldButtonHoverFillShade);
    const QColor buttonPressedFill = shades.at(UiConfig::BitfieldButtonPressedFillShade);
    const QColor buttonPressedForeground =
        foregrounds.at(UiConfig::BitfieldButtonPressedFillShade);
    const QColor popupBackground = shades.at(UiConfig::CompletionPopupBackgroundShade);
    const QColor popupForeground = foregrounds.at(UiConfig::CompletionPopupBackgroundShade);
    const QColor popupOutline = shades.at(UiConfig::CompletionPopupOutlineShade);

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    BitFieldWidget* bitfield = window.findChild<BitFieldWidget*>();
    QVERIFY(bitfield != nullptr);
    const QList<QPushButton*> buttons = bitfield->findChildren<QPushButton*>();
    QCOMPARE(buttons.size(), 4);
    QPushButton* shiftLeftButton = nullptr;

    for (QPushButton* button : buttons) {
        if (button->text() == QLatin1String("<<"))
            shiftLeftButton = button;

        const QString style = button->styleSheet();
        QCOMPARE(button->toolTip(), QString());
        QCOMPARE(button->palette().color(QPalette::Button).name(), buttonFill.name());
        QCOMPARE(button->palette().color(QPalette::ButtonText).name(),
                 buttonForeground.name());
        QVERIFY(style.contains(QStringLiteral("background-color: %1")
                                   .arg(buttonFill.name())));
        QVERIFY(style.contains(QStringLiteral("color: %1").arg(buttonForeground.name())));
        QVERIFY(style.contains(QStringLiteral("background-color: %1")
                                   .arg(buttonHoverFill.name())));
        QVERIFY(style.contains(QStringLiteral("color: %1").arg(buttonHoverForeground.name())));
        QVERIFY(style.contains(QStringLiteral("background-color: %1")
                                   .arg(buttonPressedFill.name())));
        QVERIFY(style.contains(QStringLiteral("color: %1")
                                   .arg(buttonPressedForeground.name())));
    }

    QVERIFY(shiftLeftButton != nullptr);
    const QPoint buttonCenter = shiftLeftButton->rect().center();
    QMouseEvent moveEvent(QEvent::MouseMove,
                          QPointF(buttonCenter),
                          QPointF(shiftLeftButton->mapToGlobal(buttonCenter)),
                          Qt::NoButton,
                          Qt::NoButton,
                          Qt::NoModifier);
    QCoreApplication::sendEvent(shiftLeftButton, &moveEvent);
    QFrame* summaryPopup =
        bitfield->findChild<QFrame*>(QStringLiteral("bitfieldButtonSummaryPopup"));
    QTRY_VERIFY(summaryPopup != nullptr && summaryPopup->isVisible());
    QLabel* summaryPopupLabel =
        summaryPopup->findChild<QLabel*>(QStringLiteral("bitfieldButtonSummaryPopupLabel"));
    QVERIFY(summaryPopupLabel != nullptr);
    QCOMPARE(summaryPopupLabel->text(), QStringLiteral("Shift bits left"));
    QVERIFY(summaryPopup->styleSheet().contains(popupBackground.name()));
    QVERIFY(summaryPopup->styleSheet().contains(popupForeground.name()));
    QVERIFY(summaryPopup->styleSheet().contains(QStringLiteral("border: %1px solid %2")
                                                    .arg(UiConfig::PopupOutlineStrokeWidth)
                                                    .arg(popupOutline.name())));
    QVERIFY(!summaryPopup->mask().isEmpty());
}

void TestBitfieldUi::repeated_bit_theme_keeps_state_repainting()
{
    class StyleCounter : public QObject {
    public:
        int changes = 0;
        bool eventFilter(QObject*, QEvent* event) override
        {
            if (event->type() == QEvent::StyleChange)
                ++changes;
            return false;
        }
    } counter;
    const QColor background("#202124");
    const QColor selected("#2f80ed");
    BitWidget bit(3);
    const auto applyColors = [&]() {
        bit.setThemeColors(background, QColor("#d6d8dc"), background,
                           QColor("#ffffff"), selected, QColor("#ffffff"));
    };
    applyColors();
    bit.resize(48, 48);
    bit.show();
    QVERIFY(QTest::qWaitForWindowExposed(&bit));
    QCoreApplication::processEvents();
    bit.installEventFilter(&counter);
    for (int i = 0; i < 5; ++i)
        applyColors();
    QCOMPARE(counter.changes, 0);

    bit.setState(true);
    QCOMPARE(bit.grab().toImage().pixelColor(4, 4).name(), selected.name());
    applyColors();
    QCOMPARE(bit.grab().toImage().pixelColor(4, 4).name(), selected.name());
    bit.setState(false);
    QCOMPARE(bit.grab().toImage().pixelColor(4, 4).name(), background.name());
}

void TestBitfieldUi::system_bitfield_repeated_theme_refresh_keeps_current_bit_colors_data()
{
    QTest::addColumn<bool>("floating");
    QTest::newRow("attached") << false;
    QTest::newRow("floating") << true;
}

void TestBitfieldUi::system_bitfield_repeated_theme_refresh_keeps_current_bit_colors()
{
    QFETCH(bool, floating);
    MainWindowStateGuard guard;
    const QPalette original = QApplication::palette();
    const auto restorePalette = qScopeGuard([original]() { QApplication::setPalette(original); });
    guard.settings->dockAppearance = Settings::DockAppearanceSystem;
    guard.settings->bitfieldVisible = true;
    guard.settings->sessionLayoutJson.clear();
    guard.settings->windowState.clear();
    MainWindow window(false);
    window.resize(1000, 700);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* field = window.findChild<BitFieldWidget*>();
    auto* dock = window.findChild<QDockWidget*>(QStringLiteral("BitfieldDock"));
    QVERIFY(field);
    QVERIFY(dock);
    dock->setFloating(floating);
    dock->show();
    QVERIFY(QTest::qWaitForWindowExposed(dock->window()));
    BitWidget* onBit = nullptr;
    BitWidget* offBit = nullptr;
    for (BitWidget* bit : field->findChildren<BitWidget*>()) {
        if (bit->text() == QLatin1String("0"))
            onBit = bit;
        if (bit->text() == QLatin1String("1"))
            offBit = bit;
    }
    QVERIFY(onBit);
    QVERIFY(offBit);
    onBit->setState(true);
    offBit->setState(false);
    QWidget* root = field->window();
    QTest::mouseMove(root->windowHandle(), QPoint(1, 1));
    QCoreApplication::processEvents();
    for (bool dark : {true, false, true}) {
        QPalette current = original;
        current.setColor(QPalette::Window, QColor(dark ? "#202020" : "#eeeeee"));
        current.setColor(QPalette::WindowText, dark ? Qt::white : Qt::black);
        current.setColor(QPalette::Base, QColor(dark ? "#2b2b2b" : "#ffffff"));
        current.setColor(QPalette::Text, dark ? Qt::white : Qt::black);
        current.setColor(QPalette::Highlight, QColor(dark ? "#246fc0" : "#185ca8"));
        current.setColor(QPalette::HighlightedText, Qt::white);
        QApplication::setPalette(current);
        QCoreApplication::processEvents();
        for (int pass = 0; pass < 3; ++pass) {
            // Reproduce the native dock restoration that follows a mode change.
            window.colorSchemeChanged();
            QCoreApplication::processEvents();
            const QImage image = root->grab().toImage();
            const auto fill = [&](BitWidget* bit) {
                const QPoint point = bit->mapTo(root, QPoint(3, 3));
                return image.pixelColor(qRound(point.x() * root->devicePixelRatioF()),
                                        qRound(point.y() * root->devicePixelRatioF()));
            };
            QCOMPARE(fill(onBit), current.color(QPalette::Highlight));
            QCOMPARE(fill(offBit), current.color(QPalette::Base));
            QCOMPARE(onBit->palette().color(QPalette::WindowText), current.color(QPalette::HighlightedText));
            QCOMPARE(offBit->palette().color(QPalette::WindowText), current.color(QPalette::Text));
            QVERIFY(onBit->state());
            QVERIFY(!offBit->state());
        }
    }
}

void TestBitfieldUi::bitfield_rows_never_overlap_data()
{
    QTest::addColumn<int>("windowWidth");
    // Narrower windows put the bits in more rows.
    for (const int width : {500, 700, 1000, 1600})
        QTest::addRow("%d px", width) << width;
}

void TestBitfieldUi::bitfield_rows_never_overlap()
{
    QFETCH(int, windowWidth);
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    settings->windowState.clear();
    settings->sessionLayoutJson.clear();
    settings->bitfieldVisible = true;
    settings->constantsDockVisible = false;
    settings->functionsDockVisible = false;
    settings->historyDockVisible = false;
    settings->formulaBookDockVisible = false;
    settings->variablesDockVisible = false;
    settings->userFunctionsDockVisible = false;
    settings->userUnitsDockVisible = false;
    settings->keypadVisible = false;
    MainWindow window(false);
    window.resize(windowWidth, 700);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QDockWidget* dock = window.findChild<QDockWidget*>(QStringLiteral("BitfieldDock"));
    BitFieldWidget* field = window.findChild<BitFieldWidget*>();
    QVERIFY(dock);
    QVERIFY(field);

    // Ask for a dock shorter than any layout of the bits.
    window.resizeDocks({dock}, {1}, Qt::Vertical);
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();

    const QList<BitWidget*> bits = field->findChildren<BitWidget*>();
    QCOMPARE(bits.size(), 64);
    QList<QRect> rects;
    for (const BitWidget* bit : bits)
        rects.append(QRect(bit->mapTo(field, QPoint()), bit->size()));
    for (int i = 0; i < rects.size(); ++i) {
        QVERIFY2(field->rect().contains(rects.at(i)),
                 qPrintable(QStringLiteral("Bit outside the field at %1 px").arg(field->height())));
        for (int j = i + 1; j < rects.size(); ++j)
            QVERIFY2(!rects.at(i).intersects(rects.at(j)), "Bits overlap");
    }
}

void TestBitfieldUi::bitfield_buttons_follow_dock_shape_data()
{
    // A width of 0 keeps the Bitfield docked at the bottom.
    QTest::addColumn<int>("dockWidth");
    QTest::addColumn<bool>("stacked");
    QTest::newRow("wide") << 0 << false;
    QTest::newRow("tall and narrow") << 316 << true;
    QTest::newRow("tall") << 420 << true;
}

void TestBitfieldUi::bitfield_buttons_follow_dock_shape()
{
    QFETCH(int, dockWidth);
    QFETCH(bool, stacked);
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    settings->windowState.clear();
    settings->sessionLayoutJson.clear();
    settings->bitfieldVisible = true;
    settings->constantsDockVisible = false;
    settings->functionsDockVisible = false;
    settings->historyDockVisible = false;
    settings->formulaBookDockVisible = false;
    settings->variablesDockVisible = false;
    settings->userFunctionsDockVisible = false;
    settings->userUnitsDockVisible = false;
    settings->keypadVisible = false;
    MainWindow window(false);
    window.resize(1200, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QDockWidget* dock = window.findChild<QDockWidget*>(QStringLiteral("BitfieldDock"));
    BitFieldWidget* field = window.findChild<BitFieldWidget*>();
    QVERIFY(dock);
    QVERIFY(field);
    if (dockWidth > 0) {
        window.addDockWidget(Qt::RightDockWidgetArea, dock);
        dock->show();
        window.resizeDocks({dock}, {dockWidth}, Qt::Horizontal);
        QTRY_VERIFY(field->height() > field->width());
    } else {
        window.resizeDocks({dock}, {1}, Qt::Vertical);
        QTRY_COMPARE(field->height(), field->minimumSizeHint().height());
    }
    QCoreApplication::processEvents();

    const QList<BitWidget*> bits = field->findChildren<BitWidget*>();
    QRect bitsRect;
    QList<int> rowTops;
    for (const BitWidget* bit : bits) {
        const QRect rect(bit->mapTo(field, QPoint()), bit->size());
        bitsRect |= rect;
        if (!rowTops.contains(rect.top()))
            rowTops.append(rect.top());
    }
    QVERIFY(field->rect().contains(bitsRect));
    // Rows stay close together instead of spreading over the free height.
    std::sort(rowTops.begin(), rowTops.end());
    for (int i = 1; i < rowTops.size(); ++i) {
        const int gap = rowTops.at(i) - rowTops.at(i - 1) - bits.first()->height();
        QVERIFY(gap >= 0);
        QVERIFY(gap < bits.first()->height() / 2);
    }

    const QList<QPushButton*> buttons = field->findChildren<QPushButton*>();
    QCOMPARE(buttons.size(), 4);
    QRect contentRect = bitsRect;
    for (const QPushButton* button : buttons) {
        const QRect rect(button->mapTo(field, QPoint()), button->size());
        QVERIFY(field->rect().contains(rect));
        if (stacked)
            QVERIFY2(rect.top() > bitsRect.bottom(), "Button is not below the bits");
        else
            QVERIFY2(rect.left() > bitsRect.right(), "Button is not right of the bits");
        contentRect |= rect;
    }
    // The free space goes around the bits and buttons, not between them.
    QVERIFY(qAbs(contentRect.center().x() - field->rect().center().x()) <= 2);
    QVERIFY(qAbs(contentRect.center().y() - field->rect().center().y()) <= 2);
}

void TestBitfieldUi::opened_bitfield_uses_minimum_height_data()
{
    QTest::addColumn<bool>("relaunch");
    QTest::newRow("first launch") << false;
    // The saved layout remembers a taller Bitfield from the last session.
    QTest::newRow("after a taller Bitfield") << true;
}

void TestBitfieldUi::opened_bitfield_uses_minimum_height()
{
    QFETCH(bool, relaunch);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    Settings* settings = guard.settings;
    {
        // Start like a first launch, with the Classic style preset.
        QSettings persisted(Settings::getConfigPath() + QStringLiteral("/SpeedCrunch.ini"),
                            QSettings::IniFormat);
        persisted.clear();
        persisted.setValue(QStringLiteral("ConfigVersion"), 1200);
        persisted.sync();
        QCOMPARE(persisted.status(), QSettings::NoError);
    }
    settings->load();

    const auto bitfieldAction = [](MainWindow& window) -> QAction* {
        QMenu* viewMenu = menuWithTitle(window.menuBar(), QStringLiteral("&View"));
        if (viewMenu == nullptr)
            return nullptr;
        for (QAction* candidate : viewMenu->actions()) {
            if (candidate->text() == QStringLiteral("Bitfield"))
                return candidate;
        }
        return nullptr;
    };

    if (relaunch) {
        MainWindow window(false);
        window.resize(1060, 1000);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QAction* action = bitfieldAction(window);
        QVERIFY(action != nullptr);
        action->trigger();
        QDockWidget* dock = window.findChild<QDockWidget*>(QStringLiteral("BitfieldDock"));
        QVERIFY(dock);
        QTest::qWait(50);
        window.resizeDocks({dock}, {400}, Qt::Vertical);
        QTRY_VERIFY(dock->height() > 300);
        action->trigger();
        QTRY_VERIFY(dock->isHidden());
        window.close();
        settings->load();
    }

    MainWindow window(relaunch);
    window.resize(1060, 1000);
    window.showWhenReady();
    QTRY_VERIFY(window.isVisible());
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    // Let startup finish restoring the saved layout, as it does before a person
    // can use the menu.
    QTest::qWait(100);
    QAction* action = bitfieldAction(window);
    QVERIFY(action != nullptr);
    action->trigger();
    QDockWidget* dock = window.findChild<QDockWidget*>(QStringLiteral("BitfieldDock"));
    BitFieldWidget* field = window.findChild<BitFieldWidget*>();
    QVERIFY(dock);
    QVERIFY(field);
    QCOMPARE(window.dockWidgetArea(dock), Qt::BottomDockWidgetArea);
    QTRY_COMPARE(field->height(), field->minimumSizeHint().height());
}

void TestBitfieldUi::side_bitfield_narrows_to_one_byte()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    settings->windowState.clear();
    settings->sessionLayoutJson.clear();
    settings->bitfieldVisible = true;
    settings->constantsDockVisible = false;
    settings->functionsDockVisible = false;
    settings->historyDockVisible = false;
    settings->formulaBookDockVisible = false;
    settings->variablesDockVisible = false;
    settings->userFunctionsDockVisible = false;
    settings->userUnitsDockVisible = false;
    settings->keypadVisible = false;
    MainWindow window(false);
    window.resize(1200, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QDockWidget* dock = window.findChild<QDockWidget*>(QStringLiteral("BitfieldDock"));
    BitFieldWidget* field = window.findChild<BitFieldWidget*>();
    QVERIFY(dock);
    QVERIFY(field);
    window.addDockWidget(Qt::RightDockWidgetArea, dock);
    dock->show();
    // At the bottom the buttons sat beside the bits, which needed more width.
    QTRY_VERIFY(field->height() > field->width());

    // Ask for a dock narrower than any layout of the bits.
    window.resizeDocks({dock}, {1}, Qt::Horizontal);
    QTest::qWait(50);

    QRect contentRect;
    for (const QWidget* widget : field->findChildren<QWidget*>()) {
        if (qobject_cast<const BitWidget*>(widget) || qobject_cast<const QPushButton*>(widget))
            contentRect |= QRect(widget->mapTo(field, QPoint()), widget->size());
    }
    QVERIFY(field->rect().contains(contentRect));
    // Only a small margin is left beside the widest part, one byte of bits.
    QVERIFY2(field->width() - contentRect.width() <= 30,
             qPrintable(QStringLiteral("Field %1 px wide for %2 px of content")
                            .arg(field->width()).arg(contentRect.width())));
}

void TestBitfieldUi::bottom_bitfield_moves_buttons_below_for_fewer_rows()
{
    BitFieldWidget widget;
    BitFieldWidget* field = &widget;
    const QList<BitWidget*> bits = field->findChildren<BitWidget*>();
    QCOMPARE(bits.size(), 64);

    // At this aspect ratio the bits can grow larger with the buttons below.
    const QSize fieldSize(480, 210);
    field->resize(fieldSize);
    field->show();
    QVERIFY(QTest::qWaitForWindowExposed(field));
    QTRY_COMPARE(field->size(), fieldSize);
    QCoreApplication::processEvents();

    QRect bitsRect;
    QList<int> rowTops;
    for (const BitWidget* bit : bits) {
        const QRect rect(bit->mapTo(field, QPoint()), bit->size());
        bitsRect |= rect;
        if (!rowTops.contains(rect.top()))
            rowTops.append(rect.top());
    }
    QCOMPARE(rowTops.size(), 4);
    QVERIFY(field->rect().contains(bitsRect));

    // The buttons go below the bits, all in one row.
    const QList<QPushButton*> buttons = field->findChildren<QPushButton*>();
    QCOMPARE(buttons.size(), 4);
    const int buttonsTop = buttons.first()->mapTo(field, QPoint()).y();
    for (const QPushButton* button : buttons) {
        const QRect rect(button->mapTo(field, QPoint()), button->size());
        QVERIFY(field->rect().contains(rect));
        QVERIFY2(rect.top() > bitsRect.bottom(), "Button is not below the bits");
        QCOMPARE(rect.top(), buttonsTop);
    }
}

namespace {

// A window with the bitfield open and an empty editor.
struct BitfieldWindow {
    MainWindow window{false};
    BitFieldWidget* field = nullptr;
    Editor* editor = nullptr;

    explicit BitfieldWindow(Settings* settings, bool leaveLastExpression = false,
                            const QSize& size = QSize())
    {
        settings->autoCalc = true;
        settings->leaveLastExpression = leaveLastExpression;
        // On Wayland, the compositor can send the first size again later, which
        // undoes a resize of the shown window.
        if (size.isValid())
            window.resize(size);
        window.show();
        if (!QTest::qWaitForWindowExposed(&window))
            return;
        QDockWidget* dock = window.findChild<QDockWidget*>(QStringLiteral("BitfieldDock"));
        field = window.findChild<BitFieldWidget*>();
        editor = window.findChild<Editor*>();
        if (dock)
            dock->show();
    }

    bool isReady() const { return field && editor; }

    void click(const QString& text)
    {
        for (QPushButton* button : field->findChildren<QPushButton*>()) {
            if (button->text() == text)
                button->click();
        }
    }

    quint64 bits() const
    {
        quint64 value = 0;
        for (const BitWidget* bit : field->findChildren<BitWidget*>()) {
            if (bit->isVisibleTo(field))
                value |= quint64(bit->state()) << bit->text().toInt();
        }
        return value;
    }
};

void prepareBitfieldSettings(Settings* settings)
{
    settings->bitfieldVisible = true;
    settings->windowState.clear();
    settings->sessionLayoutJson.clear();
}

bool chooseBitfieldMenuOption(QWidget* target, const QString& submenu, const QString& choice)
{
    bool chosen = false;
    QTimer::singleShot(0, target, [&]() {
        auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        if (!menu)
            return;
        const auto close = qScopeGuard([menu]() { menu->close(); });
        QAction* group = directMenuActionWithText(menu, submenu);
        if (group && group->menu()) {
            if (QAction* action = directMenuActionWithText(group->menu(), choice)) {
                action->trigger();
                chosen = true;
            }
        }
    });
    const QPoint pos = target->rect().center();
    QContextMenuEvent event(QContextMenuEvent::Mouse, pos, target->mapToGlobal(pos));
    QApplication::sendEvent(target, &event);
    return chosen;
}

} // namespace

void TestBitfieldUi::bits_follow_result_after_evaluation_data()
{
    QTest::addColumn<bool>("leaveLastExpression");
    QTest::newRow("clear-expression") << false;
    QTest::newRow("leave-expression") << true;
}

void TestBitfieldUi::bits_follow_result_after_evaluation()
{
    QFETCH(bool, leaveLastExpression);
    MainWindowStateGuard guard;
    prepareBitfieldSettings(guard.settings);
    BitfieldWindow w(guard.settings, leaveLastExpression);
    QVERIFY(w.isReady());

    w.editor->setText(QStringLiteral("0xcafedeca"));
    QTest::keyClick(w.editor, Qt::Key_Return);
    QCOMPARE(w.editor->text().isEmpty(), !leaveLastExpression);
    QTRY_COMPARE(w.bits(), Q_UINT64_C(0xcafedeca));

    w.click(QStringLiteral(">>"));
    QCOMPARE(w.editor->text(), QStringLiteral("0x657F6F65"));
    w.click(QStringLiteral(">>"));
    QCOMPARE(w.editor->text(), QStringLiteral("0x32BFB7B2"));
    QTRY_COMPARE(w.bits(), Q_UINT64_C(0x32bfb7b2));

    // Emptying the editor by hand still resets the bits.
    w.editor->clear();
    QTRY_COMPARE(w.bits(), Q_UINT64_C(0));

    // A result that is not an integer has no bits.
    w.editor->setText(QStringLiteral("1/3"));
    QTest::keyClick(w.editor, Qt::Key_Return);
    QCOMPARE(w.bits(), Q_UINT64_C(0));
}

void TestBitfieldUi::bit_changes_replace_expression_or_selection()
{
    MainWindowStateGuard guard;
    prepareBitfieldSettings(guard.settings);
    BitfieldWindow w(guard.settings);
    QVERIFY(w.isReady());

    // Without a selection, the whole expression is replaced.
    w.editor->setText(QStringLiteral("8+4"));
    QTRY_COMPARE(w.bits(), Q_UINT64_C(12));
    w.click(QStringLiteral("<<"));
    QCOMPARE(w.editor->text(), QStringLiteral("0x18"));
    QCOMPARE(w.editor->textCursor().selectedText(), QStringLiteral("0x18"));
    w.editor->undo();
    QCOMPARE(w.editor->text(), QStringLiteral("8+4"));

    // A selection is the only part that changes.
    QTextCursor cursor = w.editor->textCursor();
    cursor.setPosition(2);
    cursor.setPosition(3, QTextCursor::KeepAnchor);
    w.editor->setTextCursor(cursor);
    QTRY_COMPARE(w.bits(), Q_UINT64_C(4));
    w.click(QStringLiteral("<<"));
    QCOMPARE(w.editor->text(), QStringLiteral("8+0x8"));
    QCOMPARE(w.editor->textCursor().selectedText(), QStringLiteral("0x8"));
}

void TestBitfieldUi::shifting_zero_keeps_editor()
{
    MainWindowStateGuard guard;
    prepareBitfieldSettings(guard.settings);
    BitfieldWindow w(guard.settings);
    QVERIFY(w.isReady());

    w.click(QStringLiteral("<<"));
    w.click(QStringLiteral(">>"));
    QCOMPARE(w.editor->text(), QString());

    w.editor->setText(QStringLiteral("1.5"));
    QTRY_COMPARE(w.bits(), Q_UINT64_C(0));
    w.click(QStringLiteral("<<"));
    QCOMPARE(w.editor->text(), QStringLiteral("1.5"));
}

void TestBitfieldUi::bitfield_scales_with_dock_size_data()
{
    QTest::addColumn<bool>("sideDock");
    QTest::newRow("bottom dock height") << false;
    QTest::newRow("side dock width") << true;
}

void TestBitfieldUi::bitfield_scales_with_dock_size()
{
    QFETCH(bool, sideDock);
    MainWindowStateGuard guard;
    prepareBitfieldSettings(guard.settings);
    // The keypad can be too wide to leave a side dock room to grow.
    guard.settings->keypadMode = Settings::KeypadModeDisabled;
    BitfieldWindow w(guard.settings, false, QSize(900, 700));
    QVERIFY(w.isReady());
    auto* dock = w.window.findChild<QDockWidget*>(QStringLiteral("BitfieldDock"));
    auto* bit = w.field->findChild<BitWidget*>();
    auto* button = w.field->findChild<QPushButton*>();
    QVERIFY(dock);
    QVERIFY(bit);
    QVERIFY(button);
    if (sideDock)
        w.window.addDockWidget(Qt::RightDockWidgetArea, dock);

    const Qt::Orientation orientation = sideDock ? Qt::Horizontal : Qt::Vertical;
    w.window.resizeDocks({dock}, {1}, orientation);
    QTRY_COMPARE(sideDock ? w.field->width() : w.field->height(),
                 sideDock ? w.field->minimumSizeHint().width() : w.field->minimumSizeHint().height());

    w.editor->setText(QStringLiteral("5"));
    QTRY_COMPARE(w.bits(), quint64(5));
    const QSize fieldSize = w.field->size();
    const QSize bitSize = bit->size();
    const QSize buttonSize = button->size();
    const int bitTextHeight = bit->fontMetrics().height();
    const int buttonTextHeight = button->fontMetrics().height();
    const QSize minimum = dock->minimumSizeHint();

    w.window.resizeDocks({dock}, {sideDock ? 380 : 230}, orientation);
    QTRY_VERIFY(bit->width() > bitSize.width());
    QVERIFY(button->height() > buttonSize.height());
    QVERIFY(bit->fontMetrics().height() > bitTextHeight);
    QVERIFY(button->fontMetrics().height() > buttonTextHeight);
    QCOMPARE(dock->minimumSizeHint(), minimum);
    for (const QWidget* widget : w.field->findChildren<QWidget*>()) {
        if (qobject_cast<const BitWidget*>(widget) || qobject_cast<const QPushButton*>(widget))
            QVERIFY(w.field->rect().contains(QRect(widget->mapTo(w.field, QPoint()), widget->size())));
    }
    QCOMPARE(w.bits(), quint64(5));
    QCOMPARE(w.editor->text(), QStringLiteral("5"));
    QTest::mouseClick(bit, Qt::LeftButton);
    QCOMPARE(w.bits(), quint64(5) ^ (quint64(1) << bit->text().toInt()));

    w.window.resizeDocks({dock}, {1}, orientation);
    QTRY_COMPARE(w.field->size(), fieldSize);
    QCOMPARE(bit->size(), bitSize);
    QCOMPARE(button->size(), buttonSize);
    QCOMPARE(bit->fontMetrics().height(), bitTextHeight);
    QCOMPARE(button->fontMetrics().height(), buttonTextHeight);
}

void TestBitfieldUi::bitfield_wheel_shifts_without_scaling()
{
    MainWindowStateGuard guard;
    prepareBitfieldSettings(guard.settings);
    BitfieldWindow w(guard.settings);
    QVERIFY(w.isReady());
    w.editor->setText(QStringLiteral("5"));
    QTRY_COMPARE(w.bits(), quint64(5));

    auto* bit = w.field->findChild<BitWidget*>();
    QVERIFY(bit);
    const QSize bitSize = bit->size();
    const auto wheel = [bit](const QPoint& delta, Qt::KeyboardModifiers modifiers) {
        QWidget* window = bit->window();
        const QPoint pos = bit->mapTo(window, bit->rect().center());
        QWheelEvent event(pos, window->mapToGlobal(pos), {}, delta, Qt::NoButton, modifiers,
                          Qt::NoScrollPhase, false);
        // Qt only routes spontaneous wheel events from a child to its parent.
        QSpontaneKeyEvent::setSpontaneous(&event);
        qApp->notify(window->windowHandle(), &event);
    };

    wheel({0, 120}, Qt::ControlModifier);
    QCOMPARE(w.bits(), quint64(5));
    wheel({120, 0}, Qt::NoModifier);
    QCOMPARE(w.bits(), quint64(5));
    wheel({0, 120}, Qt::NoModifier);
    QCOMPARE(w.bits(), quint64(10));
    QCOMPARE(bit->size(), bitSize);
}

void TestBitfieldUi::bitfield_width_change_fits_buttons_beside_bits()
{
    MainWindowStateGuard guard;
    prepareBitfieldSettings(guard.settings);
    guard.settings->bitfieldWidth = 64;
    // Keep the window narrower than the CI screens, or Wayland can shrink it.
    BitfieldWindow w(guard.settings, false, QSize(1200, 700));
    QVERIFY(w.isReady());

    auto* dock = w.window.findChild<QDockWidget*>(QStringLiteral("BitfieldDock"));
    QVERIFY(dock);
    w.window.resizeDocks({dock}, {1}, Qt::Vertical);
    QTRY_COMPARE(w.field->height(), w.field->minimumSizeHint().height());
    const QSize fieldSize = w.field->size();

    QVERIFY(chooseBitfieldMenuOption(w.field, QStringLiteral("Bit Width"), QStringLiteral("32-bit")));
    QCOMPARE(w.field->size(), fieldSize);

    QRect bitsRect;
    int visibleBits = 0;
    for (const BitWidget* bit : w.field->findChildren<BitWidget*>()) {
        if (bit->isVisible()) {
            bitsRect |= QRect(bit->mapTo(w.field, QPoint()), bit->size());
            ++visibleBits;
        }
    }
    QCOMPARE(visibleBits, 32);
    QVERIFY(w.field->rect().contains(bitsRect));
    const auto buttons = w.field->findChildren<QPushButton*>();
    QCOMPARE(buttons.size(), 4);
    for (const QPushButton* button : buttons) {
        const QRect rect(button->mapTo(w.field, QPoint()), button->size());
        QVERIFY2(rect.left() > bitsRect.right(), "Button is not right of the bits");
        QVERIFY(w.field->rect().contains(rect));
    }
}

void TestBitfieldUi::bitfield_width_choice_survives_relaunch()
{
    MainWindowStateGuard guard;
    prepareBitfieldSettings(guard.settings);
    {
        BitfieldWindow w(guard.settings);
        QVERIFY(w.isReady());
        w.editor->setText(QStringLiteral("5"));
        QTRY_COMPARE(w.bits(), quint64(5));
        auto* bit = w.field->findChild<BitWidget*>();
        QVERIFY(bit);

        BitfieldWindow other(guard.settings);
        QVERIFY(other.isReady());

        const QPoint pos = bit->rect().center();
        QTest::mouseClick(bit, Qt::RightButton, Qt::NoModifier, pos);
        QVERIFY(chooseBitfieldMenuOption(bit, QStringLiteral("Bit Width"), QStringLiteral("16-bit")));
        QCOMPARE(guard.settings->bitfieldWidth, 16);
        QCOMPARE(w.bits(), quint64(5));
        QCOMPARE(w.editor->text(), QStringLiteral("5"));
        other.editor->setText(QStringLiteral("65537"));
        QTRY_COMPARE(other.bits(), quint64(1));
        QVERIFY(other.window.close());
        QVERIFY(w.window.close());
    }

    guard.settings->bitfieldWidth = 64;
    guard.settings->load();
    QCOMPARE(guard.settings->bitfieldWidth, 16);
    BitfieldWindow reopened(guard.settings);
    QVERIFY(reopened.isReady());
    reopened.editor->setText(QStringLiteral("65537"));
    QTRY_COMPARE(reopened.bits(), quint64(1));
}

void TestBitfieldUi::bitfield_width_settings_follow_menu_and_apply_to_all_windows()
{
    PrivateSessionStorage storage;
    Settings* settings = Settings::instance();
    prepareBitfieldSettings(settings);
    BitfieldWindow first(settings);
    QVERIFY(first.isReady());
    BitfieldWindow other(settings);
    QVERIFY(other.isReady());
    first.editor->setText(QStringLiteral("65793"));
    other.editor->setText(QStringLiteral("65793"));
    QTRY_COMPARE(first.bits(), quint64(65793));
    QTRY_COMPARE(other.bits(), quint64(65793));

    auto* settingsAction = first.window.findChild<QAction*>(QStringLiteral("SettingsDialogAction"));
    QVERIFY(settingsAction);
    settingsAction->trigger();
    QPointer<SettingsDialog> dialog;
    for (QWidget* widget : QApplication::topLevelWidgets()) {
        if (auto* candidate = qobject_cast<SettingsDialog*>(widget); candidate && candidate->isVisible()) {
            dialog = candidate;
            break;
        }
    }
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { if (dialog) dialog->reject(); });
    dialog->showOption(QStringLiteral("bitfieldWidth"));
    QComboBox* width = nullptr;
    for (QLabel* label : dialog->findChildren<QLabel*>()) {
        if (label->text() == QStringLiteral("Bit width:")) {
            width = qobject_cast<QComboBox*>(label->buddy());
            break;
        }
    }
    QVERIFY(width && width->isVisible());
    QCOMPARE(width->currentText(), QStringLiteral("64-bit"));

    QVERIFY(chooseBitfieldMenuOption(other.field, QStringLiteral("Bit Width"), QStringLiteral("16-bit")));
    QTRY_COMPARE(width->currentText(), QStringLiteral("16-bit"));
    QCOMPARE(first.bits(), quint64(257));
    QCOMPARE(other.bits(), quint64(257));

    const int narrow = width->findText(QStringLiteral("8-bit"));
    QVERIFY(narrow >= 0);
    width->setCurrentIndex(narrow);
    QCOMPARE(first.bits(), quint64(257));
    auto* buttons = dialog->findChild<QDialogButtonBox*>(QStringLiteral("SettingsButtons"));
    QVERIFY(buttons);
    QVERIFY(buttons->button(QDialogButtonBox::Apply)->isEnabled());
    buttons->button(QDialogButtonBox::Apply)->click();
    QCOMPARE(settings->bitfieldWidth, 8);
    QCOMPARE(first.bits(), quint64(1));
    QCOMPARE(other.bits(), quint64(1));

    width->setCurrentIndex(width->findText(QStringLiteral("32-bit")));
    QVERIFY(buttons->button(QDialogButtonBox::Apply)->isEnabled());
    buttons->button(QDialogButtonBox::Cancel)->click();
    QCOMPARE(settings->bitfieldWidth, 8);
    QVERIFY(other.window.close());
    QVERIFY(first.window.close());
    settings->bitfieldWidth = 64;
    settings->load();
    QCOMPARE(settings->bitfieldWidth, 8);
}

void TestBitfieldUi::bitfield_operations_use_selected_width_data()
{
    QTest::addColumn<int>("bitWidth");
    for (int bitWidth : {64, 32, 16, 8})
        QTest::addRow("%d-bit", bitWidth) << bitWidth;
}

void TestBitfieldUi::bitfield_operations_use_selected_width()
{
    QFETCH(int, bitWidth);
    MainWindowStateGuard guard;
    prepareBitfieldSettings(guard.settings);
    BitfieldWindow w(guard.settings);
    QVERIFY(w.isReady());
    w.field->setBitWidth(bitWidth);

    QList<int> displayedBits;
    BitWidget* highestBit = nullptr;
    for (BitWidget* bit : w.field->findChildren<BitWidget*>()) {
        if (!bit->isVisibleTo(w.field))
            continue;
        const int position = bit->text().toInt();
        displayedBits.append(position);
        if (position == bitWidth - 1)
            highestBit = bit;
    }
    std::sort(displayedBits.begin(), displayedBits.end());
    QCOMPARE(displayedBits.size(), bitWidth);
    for (int i = 0; i < bitWidth; ++i)
        QCOMPARE(displayedBits.at(i), i);
    QVERIFY(highestBit);

    const quint64 mask = ~quint64(0) >> (64 - bitWidth);
    w.click(QStringLiteral("~"));
    QCOMPARE(w.bits(), mask);
    QCOMPARE(w.editor->text(), QStringLiteral("0x") + QString::number(mask, 16).toUpper());
    w.click(QStringLiteral(">>"));
    QCOMPARE(w.bits(), mask >> 1);

    w.click(QStringLiteral("0"));
    QCOMPARE(w.bits(), quint64(0));
    QTest::mouseClick(highestBit, Qt::LeftButton);
    QCOMPARE(w.bits(), quint64(1) << (bitWidth - 1));
    w.click(QStringLiteral("<<"));
    QCOMPARE(w.bits(), quint64(0));
    QCOMPARE(w.editor->text(), QStringLiteral("0"));
}

void TestBitfieldUi::bitfield_width_switch_preserves_wider_value()
{
    MainWindowStateGuard guard;
    prepareBitfieldSettings(guard.settings);
    BitfieldWindow w(guard.settings);
    QVERIFY(w.isReady());
    auto* message = w.field->findChild<QLabel*>(QStringLiteral("BitfieldWidthMessage"));
    QVERIFY(message);

    const QString expression = QStringLiteral("2^63+5");
    w.editor->setText(expression);
    QTRY_COMPARE(w.bits(), (quint64(1) << 63) + 5);
    QVERIFY(message->isHidden());

    w.field->setBitWidth(8);
    QCOMPARE(w.bits(), quint64(5));
    QCOMPARE(w.editor->text(), expression);
    QVERIFY(message->isVisible());

    w.field->setBitWidth(64);
    QCOMPARE(w.bits(), (quint64(1) << 63) + 5);
    QCOMPARE(w.editor->text(), expression);
    QVERIFY(message->isHidden());

    // The highest 64-bit position may be clear even when the value is wider.
    const QString widerExpression = QStringLiteral("2^64+5");
    w.editor->setText(widerExpression);
    QTRY_VERIFY(message->isVisible());
    w.field->setBitWidth(8);
    QCOMPARE(w.bits(), quint64(5));
    QCOMPARE(w.editor->text(), widerExpression);
    w.click(QStringLiteral("~"));
    QCOMPARE(w.editor->text(), QStringLiteral("0xFA"));
    QVERIFY(message->isHidden());
    w.field->setBitWidth(64);
    QCOMPARE(w.bits(), quint64(250));

    w.field->setBitWidth(8);
    w.editor->setText(QStringLiteral("-257"));
    QTRY_COMPARE(w.bits(), quint64(1));
    QVERIFY(message->isVisible());
}

void TestBitfieldUi::bitfield_follows_active_pane_data()
{
    QTest::addColumn<QString>("firstText");
    QTest::addColumn<QString>("secondText");
    QTest::addColumn<quint64>("firstBits");
    QTest::addColumn<quint64>("secondBits");
    QTest::newRow("two values") << "255" << "6*7" << quint64(255) << quint64(42);
    QTest::newRow("highest bits") << "2^64-1" << "2^63"
                                  << ~quint64(0) << (quint64(1) << 63);
    QTest::newRow("empty pane") << "255" << "" << quint64(255) << quint64(0);
    QTest::newRow("fraction") << "255" << "0.5" << quint64(255) << quint64(0);
    QTest::newRow("error") << "255" << "unknown" << quint64(255) << quint64(0);
}

void TestBitfieldUi::bitfield_follows_active_pane()
{
    QFETCH(QString, firstText);
    QFETCH(QString, secondText);
    QFETCH(quint64, firstBits);
    QFETCH(quint64, secondBits);
    MainWindowStateGuard guard;
    guard.settings->windowState.clear();
    guard.settings->sessionLayoutJson.clear();
    guard.settings->bitfieldVisible = true;
    MainWindow window(false);
    window.resize(1000, 700);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    BitFieldWidget* field = window.findChild<BitFieldWidget*>();
    QVERIFY(field);
    const auto shownBits = [field]() {
        quint64 value = 0;
        const QList<BitWidget*> bits = field->findChildren<BitWidget*>();
        for (const BitWidget* bit : bits) {
            if (bit->state())
                value |= quint64(1) << bit->text().toInt();
        }
        return value;
    };

    Editor* first = window.findChild<Editor*>();
    QVERIFY(first);
    QTest::mouseClick(first->viewport(), Qt::LeftButton);
    first->insertPlainText(firstText);
    QCOMPARE(shownBits(), firstBits);

    QVERIFY(QMetaObject::invokeMethod(&window, "splitActivePaneRight", Qt::DirectConnection));
    const QList<Editor*> editors = window.findChildren<Editor*>();
    QCOMPARE(editors.size(), 2);
    Editor* second = editors.at(0) == first ? editors.at(1) : editors.at(0);
    QCOMPARE(shownBits(), quint64(0));
    second->insertPlainText(secondText);
    QCOMPARE(shownBits(), secondBits);

    // Clicking a pane shows its value without editing the text.
    for (int i = 0; i < 2; ++i) {
        QTest::mouseClick(first->viewport(), Qt::LeftButton);
        QCOMPARE(shownBits(), firstBits);
        QTest::mouseClick(second->viewport(), Qt::LeftButton);
        QCOMPARE(shownBits(), secondBits);
    }

    // The keyboard commands follow the same rule.
    QVERIFY(QMetaObject::invokeMethod(&window, "activatePreviousChild", Qt::DirectConnection));
    QCOMPARE(shownBits(), firstBits);
    QVERIFY(QMetaObject::invokeMethod(&window, "activateNextChild", Qt::DirectConnection));
    QCOMPARE(shownBits(), secondBits);

    // A result stays with its pane after the evaluation.
    QTest::mouseClick(first->viewport(), Qt::LeftButton);
    first->setText(QStringLiteral("5+6"));
    QTest::keyClick(first, Qt::Key_Return);
    QTRY_COMPARE(shownBits(), quint64(11));
    QTest::mouseClick(second->viewport(), Qt::LeftButton);
    QCOMPARE(shownBits(), secondBits);
    QTest::mouseClick(first->viewport(), Qt::LeftButton);
    QCOMPARE(shownBits(), quint64(11));
    QTest::mouseClick(second->viewport(), Qt::LeftButton);

    // Closing a pane makes the other one active.
    QVERIFY(QMetaObject::invokeMethod(&window, "closeCurrentPane", Qt::DirectConnection));
    QCOMPARE(shownBits(), quint64(11));
}

int main(int argc, char** argv)
{
    return UiTestFixture::run<TestBitfieldUi>(argc, argv);
}

#include "testbitfieldui.moc"
