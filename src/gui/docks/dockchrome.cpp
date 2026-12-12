// SPDX-FileCopyrightText: 2007-2020, 2022, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/docks/dockchrome.h"

#include "core/settings/settings.h"
#include "gui/theme/maclineeditstyle.h"
#include "gui/theme/menustyleutils.h"
#include "gui/theme/startupappearance.h"
#include "gui/theme/uiconfig.h"
#include "gui/text/uilanguagefont.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QDockWidget>
#include <QFocusFrame>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QProxyStyle>
#include <QRadioButton>
#include <QStatusBar>
#include <QStyleFactory>
#include <QStyleHints>
#include <QStyleOption>

#include <algorithm>

namespace DockChrome {
namespace {

constexpr auto DockSeparatorNormalColorProperty = "speedcrunchDockSeparatorNormalColor";
constexpr auto DockSeparatorActiveColorProperty = "speedcrunchDockSeparatorActiveColor";
constexpr auto DockSeparatorBackgroundColorProperty = "speedcrunchDockSeparatorBackgroundColor";
constexpr auto DockSeparatorStrokeWidthProperty = "speedcrunchDockSeparatorStrokeWidth";
constexpr auto DockChromeStyleInstalledProperty = "speedcrunchDockChromeStyleInstalled";

QVariant dockSeparatorPropertyForWidget(const QWidget* widget, const char* propertyName)
{
    for (const QWidget* current = widget; current != nullptr; current = current->parentWidget()) {
        const QVariant value = current->property(propertyName);
        if (value.isValid())
            return value;
    }
    return QVariant();
}

QRect dockSeparatorStrokeRect(const QRect& separatorRect, int strokeWidth)
{
    QRect strokeRect = separatorRect;
    if (strokeRect.width() > strokeRect.height()) {
        const int height = qMax(1, strokeWidth);
        strokeRect.setTop(strokeRect.center().y() - (height - 1) / 2);
        strokeRect.setHeight(height);
    } else {
        const int width = qMax(1, strokeWidth);
        strokeRect.setLeft(strokeRect.center().x() - (width - 1) / 2);
        strokeRect.setWidth(width);
    }
    return strokeRect;
}

class DockChromeStyle : public QProxyStyle {
public:
    using QProxyStyle::QProxyStyle;

    QIcon standardIcon(StandardPixmap iconType, const QStyleOption* option = nullptr,
                       const QWidget* widget = nullptr) const override
    {
        const auto* dock = qobject_cast<const QDockWidget*>(widget);
        if (dock != nullptr
            && (iconType == SP_TitleBarCloseButton || iconType == SP_TitleBarNormalButton)) {
            const auto* button = dock->findChild<QAbstractButton*>(
                iconType == SP_TitleBarCloseButton ? QStringLiteral("qt_dockwidget_closebutton")
                                                  : QStringLiteral("qt_dockwidget_floatbutton"),
                Qt::FindDirectChildrenOnly);
            // Qt refreshes these icons after style and layout changes too.
            // Keep the themed icon instead of waiting for hover to restore it.
            if (button != nullptr && button->property("speedcrunchDockHeaderButton").toBool())
                return button->icon();
        }
        return QProxyStyle::standardIcon(iconType, option, widget);
    }

    QRect subElementRect(SubElement element, const QStyleOption* option,
                         const QWidget* widget = nullptr) const override
    {
        QRect rect = QProxyStyle::subElementRect(element, option, widget);
        if (element != SE_DockWidgetCloseButton && element != SE_DockWidgetFloatButton)
            return rect;

        const auto* dock = qobject_cast<const QDockWidget*>(widget);
        const auto* dockOption = qstyleoption_cast<const QStyleOptionDockWidget*>(option);
        if (dock == nullptr || dockOption == nullptr || rect.isEmpty())
            return rect;
        const auto* button = dock->findChild<QAbstractButton*>(
            element == SE_DockWidgetCloseButton ? QStringLiteral("qt_dockwidget_closebutton")
                                               : QStringLiteral("qt_dockwidget_floatbutton"),
            Qt::FindDirectChildrenOnly);
        if (button == nullptr || !button->property("speedcrunchDockHeaderButton").toBool())
            return rect;

        // Native styles center their own button extent. QWidget's fixed size
        // can then change that extent without adjusting the origin. Center the
        // actual themed button in the title area before Qt applies its geometry.
        const QRect titleRect = dockOption->rect;
        if (dockOption->verticalTitleBar) {
            rect.setLeft(titleRect.left() + (titleRect.width() - button->width()) / 2);
            rect.setWidth(button->width());
        } else {
            rect.setTop(titleRect.top() + (titleRect.height() - button->height()) / 2);
            rect.setHeight(button->height());
        }
        return rect;
    }

    // Use the native style for the layout of menus, docks, headers and lists,
    // and for when shortcuts are underlined, while the base style draws. Dark
    // mode on Windows 10 draws with Fusion, but should not move anything.
    // Takes ownership.
    void setLayoutStyle(QStyle* style)
    {
        m_layoutStyle = style;
        if (style == nullptr)
            return;
        style->setParent(this);
        // The Windows styles show shortcut underlines after Alt is pressed.
        // They follow Alt with an application event filter.
        qApp->installEventFilter(style);
    }

    int pixelMetric(PixelMetric metric, const QStyleOption* option = nullptr,
                    const QWidget* widget = nullptr) const override
    {
        if (m_layoutStyle && usesLayoutStyle(metric))
            return m_layoutStyle->pixelMetric(metric, option, widget);
        return QProxyStyle::pixelMetric(metric, option, widget);
    }

    int styleHint(StyleHint hint, const QStyleOption* option = nullptr, const QWidget* widget = nullptr,
                  QStyleHintReturn* returnData = nullptr) const override
    {
        if (m_layoutStyle && usesLayoutStyle(hint))
            return m_layoutStyle->styleHint(hint, option, widget, returnData);
        return QProxyStyle::styleHint(hint, option, widget, returnData);
    }

    QSize sizeFromContents(ContentsType type, const QStyleOption* option, const QSize& size,
                           const QWidget* widget = nullptr) const override
    {
        const bool layout = m_layoutStyle
            && (type == CT_MenuBar || type == CT_MenuBarItem || type == CT_MenuItem
                || type == CT_HeaderSection || type == CT_ItemViewItem);
        const QSize result = layout ? m_layoutStyle->sizeFromContents(type, option, size, widget)
                                    : QProxyStyle::sizeFromContents(type, option, size, widget);
        // This application-wide proxy also sizes themed menu items.
        return type == CT_MenuItem ? MenuStyle::themedItemSize(option, size, result, widget) : result;
    }

    void drawControl(ControlElement element, const QStyleOption* option, QPainter* painter,
                     const QWidget* widget = nullptr) const override
    {
#ifdef Q_OS_MACOS
        if (element == CE_FocusFrame && MacLineEditStyle::drawFocusFrame(option, painter, widget))
            return;
        if (element == CE_FocusFrame && drawMirroredMacFocusRing(option, painter, widget))
            return;
#endif
        if (element == CE_CheckBox && widget && widget->property(ThemedDockCheckBoxProperty).toBool()) {
            if (const auto* button = qstyleoption_cast<const QStyleOptionButton*>(option)) {
                drawDockCheckBox(button, painter, widget);
                return;
            }
        }
        QProxyStyle::drawControl(element, option, painter, widget);
    }

    void drawPrimitive(PrimitiveElement element,
                       const QStyleOption* option,
                       QPainter* painter,
                       const QWidget* widget = nullptr) const override
    {
#if defined(Q_OS_WIN) && QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        // The Windows 11 style draws bright frames around our own separators.
        if (element == PE_FrameStatusBarItem && widget != nullptr
            && qobject_cast<const QStatusBar*>(widget->parentWidget())
            && Settings::instance()->statusBarAppearance == Settings::StatusBarAppearanceSystem
            && baseStyle()->objectName().compare(QLatin1String("windows11"), Qt::CaseInsensitive) == 0
            && QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark) {
            return;
        }
#endif
#ifdef Q_OS_MACOS
        if (MacLineEditStyle::drawPrimitive(baseStyle(), element, option, painter, widget))
            return;
        if (drawMacIndicator(element, option, painter, widget))
            return;
#endif
        if (element != PE_IndicatorDockWidgetResizeHandle || option == nullptr || widget == nullptr) {
            QProxyStyle::drawPrimitive(element, option, painter, widget);
            return;
        }

        const QColor normalColor = dockSeparatorPropertyForWidget(widget, DockSeparatorNormalColorProperty).value<QColor>();
        const QColor activeColor = dockSeparatorPropertyForWidget(widget, DockSeparatorActiveColorProperty).value<QColor>();
        if (!normalColor.isValid() || !activeColor.isValid()) {
            QProxyStyle::drawPrimitive(element, option, painter, widget);
            return;
        }

        const QColor backgroundColor = dockSeparatorPropertyForWidget(widget, DockSeparatorBackgroundColorProperty).value<QColor>();
        if (backgroundColor.isValid())
            painter->fillRect(option->rect, backgroundColor);

        const QVariant strokeWidth = dockSeparatorPropertyForWidget(widget, DockSeparatorStrokeWidthProperty);
        const QRect strokeRect = dockSeparatorStrokeRect(option->rect,
            strokeWidth.isValid() ? strokeWidth.toInt() : UiConfig::DockSplitterStrokeWidth);
        const QPoint cursorPosition = widget->mapFromGlobal(QCursor::pos());
        const bool cursorOverStroke = strokeRect.contains(cursorPosition);
        const bool active = option->state.testFlag(State_MouseOver)
            || option->state.testFlag(State_Sunken)
            || cursorOverStroke;
        painter->fillRect(strokeRect, active ? activeColor : normalColor);
    }

private:
#ifdef Q_OS_MACOS
    bool usesMacStyle() const
    {
        return baseStyle()->name().compare(QLatin1String("macos"), Qt::CaseInsensitive) == 0;
    }

    // The macOS style draws a native check box or radio button at the origin
    // of the widget and ignores where the indicator should be. Left-to-right
    // check boxes have their indicator there anyway. Right-to-left check boxes
    // have it on the right, and item views have one in each row, so their
    // indicators would cover other things. Draw the indicator at the origin of
    // a pixmap, and put the pixmap where the indicator belongs.
    bool drawMacIndicator(PrimitiveElement element, const QStyleOption* option, QPainter* painter,
                          const QWidget* widget) const
    {
        if ((element != PE_IndicatorCheckBox && element != PE_IndicatorRadioButton
             && element != PE_IndicatorItemViewItemCheck)
            || option == nullptr || option->rect.isEmpty() || !usesMacStyle()) {
            return false;
        }
        const bool mirrored = element != PE_IndicatorItemViewItemCheck
            && option->direction == Qt::RightToLeft;
        if (option->rect.topLeft().isNull() && !mirrored)
            return false;

        const qreal ratio = painter->device() != nullptr ? painter->device()->devicePixelRatio()
                                                         : qApp->devicePixelRatio();
        QPixmap pixmap(option->rect.size() * ratio);
        pixmap.setDevicePixelRatio(ratio);
        pixmap.fill(Qt::transparent);
        {
            QPainter pixmapPainter(&pixmap);
            const auto drawAtOrigin = [&](auto copy) {
                copy.rect.moveTopLeft(QPoint());
                baseStyle()->drawPrimitive(element, &copy, &pixmapPainter, widget);
            };
            if (const auto* button = qstyleoption_cast<const QStyleOptionButton*>(option))
                drawAtOrigin(*button);
            else if (const auto* item = qstyleoption_cast<const QStyleOptionViewItem*>(option))
                drawAtOrigin(*item);
            else
                drawAtOrigin(*option);
        }

        QPointF position = option->rect.topLeft();
        if (mirrored) {
            // The style draws the box at the leading edge of the indicator,
            // with a margin to the left. Mirror that margin too, so the box
            // sits where the mirrored focus ring expects it.
            const QImage image = pixmap.toImage();
            int first = image.width();
            int last = -1;
            for (int x = 0; x < image.width(); ++x) {
                for (int y = 0; y < image.height(); ++y) {
                    if (qAlpha(image.pixel(x, y)) != 0) {
                        first = qMin(first, x);
                        last = x;
                        break;
                    }
                }
            }
            if (last >= first)
                position.rx() += ((image.width() - 1 - last) - first) / ratio;
        }
        painter->drawPixmap(position, pixmap);
        return true;
    }

    // The macOS style draws the focus ring of a check box or radio button at
    // the left, where its indicator is from left to right. Mirror it for a
    // right-to-left button, whose indicator is on the right.
    bool drawMirroredMacFocusRing(const QStyleOption* option, QPainter* painter, const QWidget* widget) const
    {
        const auto* focusFrame = qobject_cast<const QFocusFrame*>(widget);
        const QWidget* button = focusFrame != nullptr ? focusFrame->widget() : nullptr;
        if (option == nullptr || button == nullptr || button->layoutDirection() != Qt::RightToLeft
            || (qobject_cast<const QCheckBox*>(button) == nullptr
                && qobject_cast<const QRadioButton*>(button) == nullptr)
            || !usesMacStyle()) {
            return false;
        }
        painter->save();
        painter->translate(option->rect.left() + option->rect.right() + 1, 0);
        painter->scale(-1, 1);
        QProxyStyle::drawControl(CE_FocusFrame, option, painter, widget);
        painter->restore();
        return true;
    }
#endif

    void drawDockCheckBox(const QStyleOptionButton* option, QPainter* painter, const QWidget* widget) const
    {
        const QColor foreground = option->palette.color(QPalette::WindowText);
        const QColor background = option->palette.color(QPalette::Window);
        const bool checked = option->state.testFlag(State_On);
        const QRect indicator = subElementRect(SE_CheckBoxIndicator, option, widget);
        const int size = std::min({indicator.width(), indicator.height(), UiConfig::DockCheckBoxSize});
        const QRectF box = QRectF(alignedRect(option->direction, Qt::AlignLeading | Qt::AlignVCenter,
                                            QSize(size, size), indicator))
                               .adjusted(0.75, 0.75, -0.75, -0.75);

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(QPen(foreground, 1.5));
        painter->setBrush(checked ? foreground : background);
        painter->drawRoundedRect(box, 3, 3);
        if (checked) {
            QPainterPath checkMark;
            checkMark.moveTo(box.left() + box.width() * 0.24, box.top() + box.height() * 0.51);
            checkMark.lineTo(box.left() + box.width() * 0.43, box.top() + box.height() * 0.70);
            checkMark.lineTo(box.left() + box.width() * 0.77, box.top() + box.height() * 0.32);
            painter->setPen(QPen(background, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter->strokePath(checkMark, painter->pen());
        }
        painter->restore();

        int flags = visualAlignment(option->direction, Qt::AlignLeading | Qt::AlignVCenter)
            | Qt::TextShowMnemonic;
        if (!styleHint(SH_UnderlineShortcut, option, widget))
            flags |= Qt::TextHideMnemonic;
        drawItemText(painter, subElementRect(SE_CheckBoxContents, option, widget), flags,
                     option->palette, option->state.testFlag(State_Enabled),
                     option->text, QPalette::WindowText);

        if (option->state.testFlag(State_HasFocus)) {
            QStyleOptionFocusRect focus;
            focus.initFrom(widget);
            focus.rect = subElementRect(SE_CheckBoxFocusRect, option, widget);
            focus.backgroundColor = background;
            drawPrimitive(PE_FrameFocusRect, &focus, painter, widget);
        }
    }

    static bool usesLayoutStyle(PixelMetric metric)
    {
        switch (metric) {
        case PM_MenuBarItemSpacing:
        case PM_MenuBarHMargin:
        case PM_MenuBarVMargin:
        case PM_MenuBarPanelWidth:
        case PM_MenuHMargin:
        case PM_MenuVMargin:
        case PM_MenuPanelWidth:
        case PM_SubMenuOverlap:
        case PM_DockWidgetSeparatorExtent:
        case PM_DockWidgetFrameWidth:
        case PM_DockWidgetHandleExtent:
        case PM_DockWidgetTitleMargin:
        case PM_DockWidgetTitleBarButtonMargin:
        case PM_TitleBarHeight:
        case PM_HeaderMargin:
        case PM_ListViewIconSize:
        case PM_ScrollBarExtent:
        case PM_ScrollView_ScrollBarSpacing:
        case PM_SplitterWidth:
            return true;
        default:
            return false;
        }
    }

    static bool usesLayoutStyle(StyleHint hint)
    {
        switch (hint) {
        case SH_UnderlineShortcut:
        case SH_MainWindow_SpaceBelowMenuBar:
        case SH_Menu_AllowActiveAndDisabled:
        case SH_Menu_SupportsSections:
        case SH_Menu_SubMenuPopupDelay:
        case SH_Menu_SubMenuSloppyCloseTimeout:
            return true;
        default:
            return false;
        }
    }

    QPointer<QStyle> m_layoutStyle;
};

QStyle* applicationBaseStyle()
{
    QStyle* style = QApplication::style();
    while (auto* proxy = qobject_cast<QProxyStyle*>(style))
        style = proxy->baseStyle();
    return style;
}

// The style Qt chose for the platform, before any dark mode replacement.
QString& nativeBaseStyleName()
{
    static QString name;
    return name;
}

// Windows 10 uses the Vista style, which draws light native controls. In dark
// mode Qt keeps its palette light, so dialogs keep light contents and title
// bars. Fusion can draw dark controls, so use it while the mode is dark.
QString wantedBaseStyleName()
{
#if defined(Q_OS_WIN) && QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    // A contrast theme reports no color scheme and keeps the native style.
    if (nativeBaseStyleName().compare(QLatin1String("windowsvista"), Qt::CaseInsensitive) == 0
        && QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark) {
        return QStringLiteral("fusion");
    }
#endif
    return nativeBaseStyleName();
}

// The Fusion style that replaced the native style for dark mode, if any.
QPointer<QStyle>& darkModeBaseStyle()
{
    static QPointer<QStyle> style;
    return style;
}

} // namespace

void install()
{
    if (nativeBaseStyleName().isEmpty())
        nativeBaseStyleName() = applicationBaseStyle()->objectName();
    const bool installed = QApplication::style()->property(DockChromeStyleInstalledProperty).toBool();
    // Replace only the native style or our own Fusion, never a chosen style.
    const QStyle* currentBase = applicationBaseStyle();
    const bool replaceable = currentBase == darkModeBaseStyle().data()
        || currentBase->objectName().compare(nativeBaseStyleName(), Qt::CaseInsensitive) == 0;
    const QString wantedBase = replaceable ? wantedBaseStyleName() : currentBase->objectName();
    const bool switchBase = currentBase->objectName().compare(wantedBase, Qt::CaseInsensitive) != 0;
    if (installed && !switchBase)
        return;

    StartupDiagnostics::AppearanceScope timing("Install dock chrome style", qApp);
    timing.observeInputs("installed", []() {
        return StartupDiagnostics::appearanceInputs({
            QApplication::style()->property(DockChromeStyleInstalledProperty).toBool()});
    });

    QStyle* base = QApplication::style();
    if (switchBase) {
        QStyle* created = QStyleFactory::create(wantedBase);
        if (created == nullptr && installed)
            return;
        if (created != nullptr) {
            base = created;
            darkModeBaseStyle() = wantedBase == nativeBaseStyleName() ? nullptr : created;
        }
    }
    auto* style = new DockChromeStyle(base);
    style->setProperty(DockChromeStyleInstalledProperty, true);
    // Fusion replaces the native style only to draw dark mode. Keep the
    // native layout, so changing the mode moves nothing.
    if (base == darkModeBaseStyle().data())
        style->setLayoutStyle(QStyleFactory::create(nativeBaseStyleName()));
    QApplication::setStyle(style);
    UiLanguageFont::reapplyAfterStyleChange();

#if defined(Q_OS_WIN) && QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    // Follow System can turn dark mode on or off while SpeedCrunch runs.
    static bool following = false;
    if (!following) {
        following = true;
        QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, qApp,
                         []() { install(); }, Qt::QueuedConnection);
    }
#endif
}

void setSeparatorColors(QWidget* widget, const QColor& normal, const QColor& active,
                        const QColor& background, int strokeWidth)
{
    widget->setProperty(DockSeparatorNormalColorProperty, normal);
    widget->setProperty(DockSeparatorActiveColorProperty, active);
    widget->setProperty(DockSeparatorBackgroundColorProperty, background);
    widget->setProperty(DockSeparatorStrokeWidthProperty, strokeWidth);
}

} // namespace DockChrome
