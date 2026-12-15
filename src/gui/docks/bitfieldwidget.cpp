// SPDX-FileCopyrightText: 2014-2017, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/docks/bitfieldwidget.h"

#include "base/mathdsl.h"
#include "core/settings/settings.h"
#include "gui/theme/menustyleutils.h"
#include "gui/theme/startupappearance.h"
#include "gui/theme/tooltipstyleutils.h"
#include "gui/theme/uiconfig.h"
#include "math/quantity.h"

#include <algorithm>
#include <cmath>

#include <QActionGroup>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDockWidget>
#include <QEnterEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHoverEvent>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace {

QString bitFieldButtonStyleSheet(const QColor& background,
                                 const QColor& foreground,
                                 const QColor& hoverBackground,
                                 const QColor& hoverForeground,
                                 const QColor& pressedBackground,
                                 const QColor& pressedForeground,
                                 int padding)
{
    return QStringLiteral(
        "QPushButton {"
        " border: none;"
        " border-radius: 5px;"
        " padding: %7px;"
        " background-color: %1;"
        " color: %2;"
        "}"
        "QPushButton:hover {"
        " border: none;"
        " background-color: %3;"
        " color: %4;"
        "}"
        "QPushButton:pressed {"
        " border: none;"
        " background-color: %5;"
        " color: %6;"
        "}")
        .arg(background.name(),
             foreground.name(),
             hoverBackground.name(),
             hoverForeground.name(),
             pressedBackground.name(),
             pressedForeground.name())
        .arg(padding);
}

void setZoomedFont(QWidget* widget, qreal scale)
{
    if (scale == 1.0) {
        widget->setFont(QFont());
        return;
    }

    QFont font = QApplication::font(widget);
    if (font.pointSizeF() > 0)
        font.setPointSizeF(font.pointSizeF() * scale);
    else if (font.pixelSize() > 0)
        font.setPixelSize(qMax(1, qRound(font.pixelSize() * scale)));
    widget->setFont(font);
}

// Windows 11 light mode uses white for both roles, which would hide the hover.
QColor systemBitHoverBackground(const QPalette& palette)
{
    const QColor base = palette.color(QPalette::Base);
    const QColor button = palette.color(QPalette::Button);
    if (button.rgb() != base.rgb())
        return button;
    return base.lightness() < 128 ? base.lighter(135) : base.darker(108);
}

} // namespace

BitWidget::BitWidget(int bitPosition, QWidget* parent)
    : QLabel(parent),
    m_state(false)
{
    HNumber number(HMath::raise(HNumber(2), bitPosition));
    m_toolTipText = QString("2<sup>%1</sup> = %2")
        .arg(bitPosition)
        .arg(HMath::format(number, Quantity::Format::Decimal()));

    setText(QString("%1").arg(bitPosition));
    setObjectName("BitWidget");
    setCursor(Qt::PointingHandCursor);
    setMouseTracking(true);
    setAttribute(Qt::WA_Hover, true);
    updateStyle(StyleUpdateReason::Theme);
}

void BitWidget::setState(bool state)
{
    if (state != m_state) {
        m_state = state;
        setProperty("bitState", m_state);
        updateStyle(StyleUpdateReason::Interaction);
        update();
    }
}

void BitWidget::updateStyle(StyleUpdateReason reason)
{
    const QPalette palette = m_themeBackground.isValid() ? this->palette() : MenuStyle::systemPalette(this);
    const QColor background = m_themeBackground.isValid()
        ? m_themeBackground
        : palette.color(QPalette::Base);
    const QColor foreground = m_themeForeground.isValid()
        ? m_themeForeground
        : palette.color(QPalette::Text);
    const QColor hoverBackground = m_themeHoverBackground.isValid()
        ? m_themeHoverBackground
        : systemBitHoverBackground(palette);
    const QColor hoverForeground = m_themeHoverForeground.isValid()
        ? m_themeHoverForeground
        : palette.color(QPalette::ButtonText);
    const QColor selectedBackground = m_themeSelectedBackground.isValid()
        ? m_themeSelectedBackground
        : palette.color(QPalette::Highlight);
    const QColor selectedForeground = m_themeSelectedForeground.isValid()
        ? m_themeSelectedForeground
        : palette.color(QPalette::HighlightedText);
    setProperty("bitState", m_state);
    setProperty("bitPressed", m_pressed);
    // Select BitWidget rather than QLabel: the summary popup's label is a child
    // and would otherwise inherit these colors instead of the tooltip style.
    const QString style =
        QString("BitWidget { background-color: %1; color: %2; }"
                "BitWidget[bitState=\"true\"], BitWidget[bitPressed=\"true\"] {"
                " background-color: %5; color: %6;"
                "}"
                "BitWidget:hover { background-color: %3; color: %4; }"
                // Keep selected/pressed bits visually selected when they also match :hover.
                "BitWidget[bitState=\"true\"]:hover, BitWidget[bitPressed=\"true\"]:hover {"
                " background-color: %5; color: %6;"
                "}")
            .arg(background.name(),
                 foreground.name(),
                 hoverBackground.name(),
                 hoverForeground.name(),
                 selectedBackground.name(),
                 selectedForeground.name());
    if (styleSheet() != style) {
        StartupDiagnostics::setAppearanceStyleSheet(this, style);
    } else {
        StartupDiagnostics::appearanceAssignment(this, false, false, true);
        if (reason == StyleUpdateReason::Interaction) {
            // Property selectors must still update when a bit is selected or pressed.
            this->style()->unpolish(this);
            this->style()->polish(this);
            update();
        }
    }
}

void BitWidget::setThemeColors(const QColor& background,
                               const QColor& foreground,
                               const QColor& hoverBackground,
                               const QColor& hoverForeground,
                               const QColor& selectedBackground,
                               const QColor& selectedForeground)
{
    m_themeBackground = background;
    m_themeForeground = foreground;
    m_themeHoverBackground = hoverBackground;
    m_themeHoverForeground = hoverForeground;
    m_themeSelectedBackground = selectedBackground;
    m_themeSelectedForeground = selectedForeground;
    // Native dock restoration can replace the stylesheet without changing these colors.
    updateStyle(StyleUpdateReason::Theme);
}

void BitWidget::setToolTipThemeColors(const QColor& background,
                                      const QColor& foreground,
                                      const QColor& outline,
                                      int cornerRadius)
{
    m_summaryPopupBackgroundColor = background;
    m_summaryPopupForegroundColor = foreground;
    m_summaryPopupOutlineColor = outline;
    m_summaryPopupCornerRadius = qMax(0, cornerRadius);
    applySummaryPopupTheme();
}

void BitWidget::enterEvent(QEnterEvent* event)
{
    QLabel::enterEvent(event);
    showSummaryPopup(event->globalPosition().toPoint());
}

void BitWidget::leaveEvent(QEvent* event)
{
    QLabel::leaveEvent(event);
    hideSummaryPopup();
}

void BitWidget::mouseMoveEvent(QMouseEvent* event)
{
    QLabel::mouseMoveEvent(event);
    showSummaryPopup(event->globalPosition().toPoint());
}

void BitWidget::mousePressEvent(QMouseEvent* event)
{
    hideSummaryPopup();
    if (event->button() != Qt::LeftButton) {
        QLabel::mousePressEvent(event);
        return;
    }
    m_pressed = true;
    updateStyle(StyleUpdateReason::Interaction);
}

void BitWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) {
        QLabel::mouseReleaseEvent(event);
        return;
    }
    m_pressed = false;
    setState(!m_state);
    emit stateChanged(m_state);
}

void BitWidget::applySummaryPopupTheme()
{
    ToolTipStyleUtils::applyPopupTheme(
        m_summaryPopup,
        m_summaryPopupLabel,
        this,
        {m_summaryPopupBackgroundColor,
         m_summaryPopupForegroundColor,
         m_summaryPopupOutlineColor,
         m_summaryPopupCornerRadius});
}

void BitWidget::ensureSummaryPopup()
{
    if (m_summaryPopup != nullptr)
        return;

    m_summaryPopup = ToolTipStyleUtils::createPopup(this,
                                                    QStringLiteral("bitSummaryPopup"),
                                                    QStringLiteral("bitSummaryPopupLabel"),
                                                    Qt::RichText,
                                                    &m_summaryPopupLabel);
    applySummaryPopupTheme();
}

void BitWidget::hideSummaryPopup()
{
    if (m_summaryPopup != nullptr)
        m_summaryPopup->hide();
}

void BitWidget::showSummaryPopup(const QPoint& globalPos)
{
    if (m_toolTipText.isEmpty())
        return;

    ensureSummaryPopup();
    ToolTipStyleUtils::showPopup(m_summaryPopup,
                                 m_summaryPopupLabel,
                                 m_toolTipText,
                                 this,
                                 globalPos,
                                 m_summaryPopupCornerRadius);
}

void BitWidget::updateSummaryPopupMask()
{
    if (m_summaryPopup == nullptr)
        return;

    ToolTipStyleUtils::applyRoundedPopupMask(m_summaryPopup,
                                             qMax(0, m_summaryPopupCornerRadius));
}

BitFieldWidget::BitFieldWidget(QWidget* parent) :
    QWidget(parent),
    m_zoomPercent(Settings::instance()->bitfieldZoomPercent),
    m_bitWidth(Settings::instance()->bitfieldWidth)
{
    setObjectName(QStringLiteral("BitFieldWidget"));
    setAutoFillBackground(true);
    setLayoutDirection(Qt::LeftToRight);

    refreshTheme();

    const int maximumWidth = Settings::BitfieldWidths.front();
    m_bitWidgets.reserve(maximumWidth);
    for (int i = 0; i < maximumWidth; ++i) {
        BitWidget* bitWidget = new BitWidget(i, this);
        connect(bitWidget, SIGNAL(stateChanged(bool)), this, SLOT(onBitChanged()));
        m_bitWidgets.append(bitWidget);
    }

    m_bytes.reserve(maximumWidth / 8);
    for (int i = 0; i < maximumWidth; i += 8) {
        auto* byte = new QWidget(this);
        auto* byteLayout = new QHBoxLayout(byte);
        byteLayout->setContentsMargins(0, 0, 0, 0);
        byteLayout->setSpacing(GroupSpacing);

        // Draw each group of four bits with shared borders.
        for (int nibble = 1; nibble >= 0; --nibble) {
            auto* nibbleLayout = new QHBoxLayout;
            nibbleLayout->setSpacing(0);
            for (int j = 3; j >= 0; --j)
                nibbleLayout->addWidget(m_bitWidgets.at(i + nibble * 4 + j));

            nibbleLayout->itemAt(0)->widget()->setObjectName("FirstBitWidget");
            byteLayout->addLayout(nibbleLayout, Qt::AlignCenter);
        }

        m_bytes.append(byte);
    }

    m_resetButton = new QPushButton("0");
    setupButton(m_resetButton);
    connect(m_resetButton, SIGNAL(clicked()), this, SLOT(resetBits()));

    m_invertButton = new QPushButton("~");
    setupButton(m_invertButton);
    connect(m_invertButton, SIGNAL(clicked()), this, SLOT(invertBits()));

    m_shiftLeftButton = new QPushButton("<<");
    setupButton(m_shiftLeftButton);
    connect(m_shiftLeftButton, SIGNAL(clicked()), this, SLOT(shiftBitsLeft()));

    m_shiftRightButton = new QPushButton(">>");
    setupButton(m_shiftRightButton);
    connect(m_shiftRightButton, SIGNAL(clicked()), this, SLOT(shiftBitsRight()));

    // updateFieldLayout() places the buttons in this grid.
    m_buttonsLayout = new QGridLayout;
    m_buttonsLayout->setSpacing(ButtonSpacing);

    m_fieldLayout = new QGridLayout;
    m_fieldLayout->setHorizontalSpacing(ByteSpacing);
    m_fieldLayout->setVerticalSpacing(GroupSpacing);

    m_mainLayout = new QBoxLayout(QBoxLayout::LeftToRight);
    m_mainLayout->setSpacing(ButtonSpacing);
    m_mainLayout->addStretch();
    m_mainLayout->addLayout(m_fieldLayout);
    m_mainLayout->addLayout(m_buttonsLayout);
    m_mainLayout->addStretch();
    // Keep the bits and the buttons together in the middle.
    m_mainLayout->setAlignment(m_fieldLayout, Qt::AlignCenter);
    m_mainLayout->setAlignment(m_buttonsLayout, Qt::AlignCenter);

    m_widthMessage = new QLabel(this);
    m_widthMessage->setObjectName(QStringLiteral("BitfieldWidthMessage"));
    m_widthMessage->setAlignment(Qt::AlignCenter);
    m_widthMessage->setWordWrap(true);
    m_widthMessage->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_widthMessage->hide();

    auto* layout = new QVBoxLayout(this);
    layout->setSpacing(GroupSpacing);
    layout->addStretch();
    layout->addLayout(m_mainLayout);
    layout->addWidget(m_widthMessage);
    layout->addStretch();

    updateVisibleBytes();
    updateFieldLayout(true);

    // The following needs to be done AFTER the widgets have been added to BitFieldWidget
    // as the style sheet will not be applied otherwise
    updateSize();
}

void BitFieldWidget::refreshTheme()
{
    const qreal scale = m_zoomPercent / 100.0;
    // Build the CSS border color using 50% opacity (same result as previous method with painting).
    const QPalette palette = m_themeBackground.isValid() ? this->palette() : MenuStyle::systemPalette(this);
    const QColor background = m_themeBackground.isValid()
        ? m_themeBackground
        : palette.color(QPalette::Base);
    const QColor foreground = m_themeForeground.isValid()
        ? m_themeForeground
        : palette.color(QPalette::Text);
    const QColor hoverBackground = m_themeHoverBackground.isValid()
        ? m_themeHoverBackground
        : systemBitHoverBackground(palette);
    const QColor hoverForeground = m_themeHoverForeground.isValid()
        ? m_themeHoverForeground
        : palette.color(QPalette::ButtonText);
    const QColor pressedBackground = m_themePressedBackground.isValid()
        ? m_themePressedBackground
        : palette.color(QPalette::Highlight);
    const QColor pressedForeground = m_themePressedForeground.isValid()
        ? m_themePressedForeground
        : palette.color(QPalette::HighlightedText);
    const QColor buttonBackground = m_themeButtonBackground.isValid()
        ? m_themeButtonBackground
        : background;
    const QColor buttonForeground = m_themeButtonForeground.isValid()
        ? m_themeButtonForeground
        : foreground;
    const QColor buttonHoverBackground = m_themeButtonHoverBackground.isValid()
        ? m_themeButtonHoverBackground
        : hoverBackground;
    const QColor buttonHoverForeground = m_themeButtonHoverForeground.isValid()
        ? m_themeButtonHoverForeground
        : hoverForeground;
    const QColor buttonPressedBackground = m_themeButtonPressedBackground.isValid()
        ? m_themeButtonPressedBackground
        : pressedBackground;
    const QColor buttonPressedForeground = m_themeButtonPressedForeground.isValid()
        ? m_themeButtonPressedForeground
        : pressedForeground;
    const QColor borderColor = foreground;
    const QString cssBorderColor = QString("rgba(%1, %2, %3, %4)")
        .arg(borderColor.red())
        .arg(borderColor.green())
        .arg(borderColor.blue())
        .arg(0.5);

    const QString style = QString("QWidget#BitFieldWidget {"
                          " background-color: %1; color: %2;"
                          "}"
                          "QLabel#BitWidget, QLabel#FirstBitWidget {"
                          " qproperty-alignment: 'AlignHCenter | AlignVCenter';"
                          " border-top: 1px solid %3;"
                          " border-bottom: 1px solid %3;"
                          " border-right: 1px solid %3;"
                          " padding: %4px;"
                          " background-color : %1; color : %2;"
                          "}"
                          "QLabel#FirstBitWidget {"
                          " border-left: 1px solid %3;"
                          "}"
                          "QLabel#BitfieldWidthMessage {"
                          " color: %2;"
                          "}")
                      .arg(background.name(),
                           foreground.name(),
                           cssBorderColor)
                      .arg(qRound(3 * scale));
    if (styleSheet() != style)
        setStyleSheet(style);
    // Paint the container too, otherwise the parent window shows through.
    setAttribute(Qt::WA_StyledBackground, true);
    const QString buttonStyle = bitFieldButtonStyleSheet(buttonBackground,
                                                        buttonForeground,
                                                        buttonHoverBackground,
                                                        buttonHoverForeground,
                                                        buttonPressedBackground,
                                                        buttonPressedForeground,
                                                        qRound(2 * scale));
    for (QPushButton* button : {m_resetButton,
                                m_invertButton,
                                m_shiftLeftButton,
                                m_shiftRightButton}) {
        if (button == nullptr)
            continue;
        if (Settings::instance()->dockAppearance == Settings::DockAppearanceSystem) {
            if (!button->styleSheet().isEmpty())
                button->setStyleSheet(QString());
            button->setPalette(MenuStyle::systemPalette(button));
            continue;
        }
        QPalette buttonPalette = button->palette();
        buttonPalette.setColor(QPalette::Button, buttonBackground);
        buttonPalette.setColor(QPalette::ButtonText, buttonForeground);
        buttonPalette.setColor(QPalette::Highlight, buttonHoverBackground);
        buttonPalette.setColor(QPalette::HighlightedText, buttonHoverForeground);
        button->setPalette(buttonPalette);
        if (button->styleSheet() != buttonStyle)
            button->setStyleSheet(buttonStyle);
    }
    const QColor selectedBackground = m_themeSelectedBackground.isValid()
        ? m_themeSelectedBackground
        : pressedBackground;
    const QColor selectedForeground = m_themeSelectedForeground.isValid()
        ? m_themeSelectedForeground
        : pressedForeground;
    for (BitWidget* bitWidget : m_bitWidgets)
        bitWidget->setThemeColors(background,
                                  foreground,
                                  hoverBackground,
                                  hoverForeground,
                                  selectedBackground,
                                  selectedForeground);
    for (BitWidget* bitWidget : m_bitWidgets)
        bitWidget->setToolTipThemeColors(m_summaryPopupBackgroundColor,
                                         m_summaryPopupForegroundColor,
                                         m_summaryPopupOutlineColor,
                                         m_summaryPopupCornerRadius);
    applyButtonSummaryPopupTheme();
}

void BitFieldWidget::setThemeColors(const QColor& background,
                                    const QColor& foreground,
                                    const QColor& hoverBackground,
                                    const QColor& hoverForeground,
                                    const QColor& pressedBackground,
                                    const QColor& pressedForeground,
                                    const QColor& selectedBackground,
                                    const QColor& selectedForeground,
                                    const QColor& buttonBackground,
                                    const QColor& buttonForeground,
                                    const QColor& buttonHoverBackground,
                                    const QColor& buttonHoverForeground,
                                    const QColor& buttonPressedBackground,
                                    const QColor& buttonPressedForeground)
{
    m_themeBackground = background;
    m_themeForeground = foreground;
    m_themeHoverBackground = hoverBackground;
    m_themeHoverForeground = hoverForeground;
    m_themePressedBackground = pressedBackground;
    m_themePressedForeground = pressedForeground;
    m_themeSelectedBackground = selectedBackground;
    m_themeSelectedForeground = selectedForeground;
    m_themeButtonBackground = buttonBackground;
    m_themeButtonForeground = buttonForeground;
    m_themeButtonHoverBackground = buttonHoverBackground;
    m_themeButtonHoverForeground = buttonHoverForeground;
    m_themeButtonPressedBackground = buttonPressedBackground;
    m_themeButtonPressedForeground = buttonPressedForeground;
    refreshTheme();
}

void BitFieldWidget::setToolTipThemeColors(const QColor& background,
                                           const QColor& foreground,
                                           const QColor& outline,
                                           int cornerRadius)
{
    m_summaryPopupBackgroundColor = background;
    m_summaryPopupForegroundColor = foreground;
    m_summaryPopupOutlineColor = outline;
    m_summaryPopupCornerRadius = qMax(0, cornerRadius);
    for (BitWidget* bitWidget : m_bitWidgets)
        bitWidget->setToolTipThemeColors(m_summaryPopupBackgroundColor,
                                         m_summaryPopupForegroundColor,
                                         m_summaryPopupOutlineColor,
                                         m_summaryPopupCornerRadius);
    applyButtonSummaryPopupTheme();
}

/** Update the bitfield layout based on the size of BitFieldWidget and its children.
 * This method should be called during initialization (but only after all the BitFieldWidget
 * members have been set) and every time the size of BitFieldWidget is changed.
 */
void BitFieldWidget::updateFieldLayout(bool initializing)
{
    // The byte container's size hint can still reflect the previous cell size
    // until Qt activates its layout. Each of its eight cells has a fixed size.
    const BitWidget* bit = m_bitWidgets.first();
    const QSize byteSize(8 * bit->minimumWidth() + GroupSpacing, bit->minimumHeight());
    const QSize buttonSize = QWidgetItem(m_resetButton).sizeHint();
    const QMargins contentMargins = contentsMargins() + layout()->contentsMargins();

    const auto buttonsSize = [buttonSize](int columns) {
        const int rows = ButtonCount / columns;
        return QSize(columns * buttonSize.width() + (columns - 1) * ButtonSpacing,
                     rows * buttonSize.height() + (rows - 1) * ButtonSpacing);
    };
    const QSize buttonsGridSize = buttonsSize(2);
    const QSize buttonsRowSize = buttonsSize(ButtonCount);

    // Until the dock sets the real width, lay out the bits in one row. The
    // widget's default width would wrap the bits into eight rows and make Qt
    // enlarge the saved dock height before the window is shown.
    const int byteCount = m_bitWidth / 8;
    const int fullRowWidth = byteCount * byteSize.width() + (byteCount - 1) * ByteSpacing;
    const int availableWidth = initializing
        ? fullRowWidth + ButtonSpacing + qMax(buttonsGridSize.width(), buttonsRowSize.width())
        : width() - contentMargins.left() - contentMargins.right();

    // Find out how many bytes per row fit, with a gap between them. Use a power
    // of 2, so that only 8/16/32/64 bits per row are possible.
    const auto bytesPerRowFor = [byteSize, byteCount](int width) {
        if (byteSize.width() <= 0 || byteSize.width() > width)
            return 1;
        const int fitting = qMin(byteCount,
                                 (width + ByteSpacing) / (byteSize.width() + ByteSpacing));
        return int(pow(2, floor(log2(fitting))));
    };
    const auto fieldHeight = [byteSize, byteCount](int bytesPerRow) {
        const int rows = byteCount / bytesPerRow;
        return rows * byteSize.height() + (rows - 1) * GroupSpacing;
    };

    // Beside the bits, the buttons sit in two rows of two.
    const int sideBySideWidth = availableWidth - buttonsGridSize.width() - ButtonSpacing;
    const bool sideBySideFits = byteSize.width() <= sideBySideWidth;
    const int sideBySideBytesPerRow = bytesPerRowFor(sideBySideWidth);
    const int sideBySideHeight =
        qMax(fieldHeight(sideBySideBytesPerRow), buttonsGridSize.height());

    // Below the bits, the buttons sit in a single row when it fits.
    const int stackedBytesPerRow = bytesPerRowFor(availableWidth);
    const bool buttonsInRow = buttonsRowSize.width() <= availableWidth;
    const int stackedHeight = fieldHeight(stackedBytesPerRow) + ButtonSpacing
        + (buttonsInRow ? buttonsRowSize : buttonsGridSize).height();

    // A tall bitfield puts the buttons below the bits. Otherwise the shorter
    // layout wins, since moving the buttons below often leaves room for twice
    // as many bits per row.
    const bool stacked =
        (!initializing && height() > width()) || !sideBySideFits || stackedHeight < sideBySideHeight;
    const QBoxLayout::Direction direction =
        stacked ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
    const int bytesPerRow = stacked ? stackedBytesPerRow : sideBySideBytesPerRow;
    const int buttonColumns = stacked && buttonsInRow ? int(ButtonCount) : 2;

    // The narrowest layout has one byte per row, with the buttons below.
    setMinimumWidth(qMax(byteSize.width(), buttonsGridSize.width())
                    + contentMargins.left() + contentMargins.right());

    if (direction == m_mainLayout->direction() && bytesPerRow == m_bytesPerRow
        && buttonColumns == m_buttonColumns)
        return;

    m_mainLayout->setDirection(direction);

    if (bytesPerRow != m_bytesPerRow) {
        m_bytesPerRow = bytesPerRow;
        while (QLayoutItem* item = m_fieldLayout->takeAt(0))
            delete item;

        const int rows = byteCount / bytesPerRow;
        for (int col = 0; col < bytesPerRow; ++col) {
            const int colOffset = bytesPerRow - col - 1;
            for (int row = 0; row < rows; ++row) {
                const int byteIndex = (rows - row - 1) * bytesPerRow + colOffset;
                m_fieldLayout->addWidget(m_bytes.at(byteIndex), row, col, Qt::AlignCenter);
            }
        }
    }

    if (buttonColumns != m_buttonColumns) {
        m_buttonColumns = buttonColumns;
        QPushButton* const buttons[ButtonCount] = {
            m_resetButton, m_invertButton, m_shiftLeftButton, m_shiftRightButton};
        for (QPushButton* button : buttons)
            m_buttonsLayout->removeWidget(button);
        for (int i = 0; i < ButtonCount; ++i)
            m_buttonsLayout->addWidget(buttons[i], i / buttonColumns, i % buttonColumns);
    }

    // A new layout changes the minimum height.
    updateGeometry();
}

/** Update the size of each BitWidget so that it is the same, as well as the size of the buttons.
 * This method should be called during initialization, and every time the UI font is changed.
 */
void BitFieldWidget::updateSize()
{
    const qreal scale = m_zoomPercent / 100.0;
    // Compute bit widgets max size and apply it to all bit widgets
    QSize maxSize(0, 0);

    for (auto& bitWidget : m_bitWidgets) {
        // QLabel includes its minimum size in its size hint. Clear the old
        // minimum so zooming out can shrink the boxes.
        bitWidget->setMinimumSize(0, 0);
        setZoomedFont(bitWidget, scale);
        auto widgetSize = bitWidget->sizeHint();
        if (maxSize.width() < widgetSize.width())
            maxSize.setWidth(widgetSize.width());
        if (maxSize.height() < widgetSize.height())
            maxSize.setHeight(widgetSize.height());
    }

    // Make the box be a square
    if (maxSize.width() < maxSize.height())
        maxSize.setWidth(maxSize.height());
    else
        maxSize.setHeight(maxSize.width());

    // Apply maxSize to all bit widgets
    for (auto& widget : m_bitWidgets)
        widget->setFixedSize(maxSize);

    // TODO: find some more justifiable size calculation.
    int buttonHeight = maxSize.height() * 4 / 3;
    int buttonWidth = buttonHeight * 2;

    for (QPushButton* button : {m_resetButton, m_invertButton, m_shiftLeftButton, m_shiftRightButton}) {
        setZoomedFont(button, scale);
        button->setFixedSize(buttonWidth, buttonHeight);
    }
    setZoomedFont(m_widthMessage, scale);

    updateFieldLayout(!isVisible() || isBehindDockTab());
    updateGeometry();
}

void BitFieldWidget::setZoomPercent(int percent)
{
    if (m_zoomPercent == percent)
        return;

    m_zoomPercent = percent;
    refreshTheme();
    updateSize();
    emit zoomChanged(percent);
}

void BitFieldWidget::setBitWidth(int bitWidth)
{
    if (m_bitWidth == bitWidth)
        return;

    m_bitWidth = bitWidth;
    // The total number of rows can change even when the row width stays the same.
    m_bytesPerRow = 0;
    updateVisibleBytes();
    updateWidthMessage();
    updateFieldLayout(!isVisible() || isBehindDockTab());
    emit bitWidthChanged(bitWidth);
}

void BitFieldWidget::updateVisibleBytes()
{
    for (int i = 0; i < m_bytes.size(); ++i)
        m_bytes.at(i)->setVisible(i < m_bitWidth / 8);
}

void BitFieldWidget::updateWidthMessage()
{
    const bool tooWide = m_hasMoreThanMaxBits
        || std::any_of(m_bitWidgets.cbegin() + m_bitWidth, m_bitWidgets.cend(),
                       [](const BitWidget* bit) { return bit->state(); });
    if (tooWide)
        m_widthMessage->setText(tr("Showing the lowest %1 bits").arg(m_bitWidth));
    m_widthMessage->setVisible(tooWide);
}

void BitFieldWidget::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::ApplicationFontChange && m_widthMessage)
        updateSize();
}

void BitFieldWidget::contextMenuEvent(QContextMenuEvent* event)
{
    event->accept();
    QMenu menu(this);
    QMenu* widthMenu = menu.addMenu(tr("Bit Width"));
    QActionGroup widths(widthMenu);
    for (int bitWidth : Settings::BitfieldWidths) {
        QAction* action = widthMenu->addAction(tr("%1-bit").arg(bitWidth));
        widths.addAction(action);
        action->setCheckable(true);
        action->setChecked(bitWidth == m_bitWidth);
        action->setData(bitWidth);
    }
    connect(&widths, &QActionGroup::triggered, this, [this](QAction* action) {
        setBitWidth(action->data().toInt());
    });

    QMenu* zoom = menu.addMenu(tr("Zoom"));
    QActionGroup levels(zoom);
    for (int percent = Settings::MinimumBitfieldZoomPercent;
         percent <= Settings::MaximumBitfieldZoomPercent;
         percent += Settings::BitfieldZoomStepPercent) {
        QAction* action = zoom->addAction(QStringLiteral("%1%").arg(percent));
        levels.addAction(action);
        action->setCheckable(true);
        action->setChecked(percent == m_zoomPercent);
        action->setData(percent);
    }
    connect(&levels, &QActionGroup::triggered, this, [this](QAction* action) {
        setZoomPercent(action->data().toInt());
    });
    MenuStyle::apply(&menu);
    menu.exec(event->globalPos());
}

void BitFieldWidget::wheelEvent(QWheelEvent* event)
{
    const int delta = event->angleDelta().y();
    if (event->modifiers().testFlag(Qt::ControlModifier)) {
        event->accept();
        const int movement = delta != 0 ? delta : event->pixelDelta().y();
        if (movement == 0)
            return;

        constexpr int anglePerNotch = 120;
        const int steps = qMax(1, qAbs(delta / anglePerNotch));
        const int direction = movement > 0 ? 1 : -1;
        const int change = direction * steps * Settings::BitfieldZoomStepPercent;
        setZoomPercent(qBound(Settings::MinimumBitfieldZoomPercent, m_zoomPercent + change,
                             Settings::MaximumBitfieldZoomPercent));
        return;
    }

    if (delta == 0) {
        event->ignore();
        return;
    }

    event->accept();
    if (delta > 0)
        shiftBitsLeft();
    else
        shiftBitsRight();
}

void BitFieldWidget::resizeEvent(QResizeEvent*)
{
    // Behind another tab, the dock does not have the size of its tab group.
    // A layout for that size can need a larger minimum height, and Qt would
    // then make the whole group taller, as when it restores a saved layout.
    // So lay out the bits once the dock is shown.
    if (isBehindDockTab()) {
        connect(qobject_cast<QDockWidget*>(parentWidget()), &QDockWidget::visibilityChanged,
                this, &BitFieldWidget::handleDockVisibilityChanged, Qt::UniqueConnection);
        return;
    }
    updateFieldLayout(false);
}

void BitFieldWidget::handleDockVisibilityChanged(bool visible)
{
    // Showing a tab can move the dock without resizing it.
    if (visible && !isBehindDockTab())
        updateFieldLayout(false);
}

bool BitFieldWidget::isBehindDockTab() const
{
    // Qt moves the docks behind the shown tab above and left of the window.
    const auto* dock = qobject_cast<const QDockWidget*>(parentWidget());
    if (dock == nullptr || dock->isFloating())
        return false;
    const QRect geometry = dock->geometry();
    return geometry.right() < 0 || geometry.bottom() < 0;
}

bool BitFieldWidget::eventFilter(QObject* watched, QEvent* event)
{
    const QString summaryText = buttonSummaryText(watched);
    if (!summaryText.isEmpty()) {
        QWidget* button = qobject_cast<QWidget*>(watched);
        switch (event->type()) {
        case QEvent::Enter:
            if (button != nullptr)
                showButtonSummaryPopup(summaryText,
                                       button,
                                       button->mapToGlobal(button->rect().center()));
            break;
        case QEvent::MouseMove: {
            QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);
            showButtonSummaryPopup(summaryText, button, mouseEvent->globalPosition().toPoint());
            break;
        }
        case QEvent::HoverMove: {
            QHoverEvent* hoverEvent = static_cast<QHoverEvent*>(event);
            if (button != nullptr)
                showButtonSummaryPopup(summaryText,
                                       button,
                                       button->mapToGlobal(hoverEvent->position().toPoint()));
            break;
        }
        case QEvent::Hide:
        case QEvent::KeyPress:
        case QEvent::Leave:
        case QEvent::MouseButtonPress:
        case QEvent::ContextMenu:
        case QEvent::Wheel:
            hideButtonSummaryPopup();
            break;
        default:
            break;
        }
    }

    return QWidget::eventFilter(watched, event);
}

void BitFieldWidget::setupButton(QPushButton* button)
{
    button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    button->setCursor(Qt::PointingHandCursor);
    button->setMouseTracking(true);
    button->setAttribute(Qt::WA_Hover, true);
    button->setToolTip(QString());
    button->installEventFilter(this);
}

QString BitFieldWidget::buttonSummaryText(const QObject* watched) const
{
    if (watched == m_resetButton)
        return tr("Reset bits to zero");
    if (watched == m_invertButton)
        return tr("Invert bits");
    if (watched == m_shiftLeftButton)
        return tr("Shift bits left");
    if (watched == m_shiftRightButton)
        return tr("Shift bits right");
    return QString();
}

void BitFieldWidget::applyButtonSummaryPopupTheme()
{
    ToolTipStyleUtils::applyPopupTheme(
        m_buttonSummaryPopup,
        m_buttonSummaryPopupLabel,
        this,
        {m_summaryPopupBackgroundColor,
         m_summaryPopupForegroundColor,
         m_summaryPopupOutlineColor,
         m_summaryPopupCornerRadius});
}

void BitFieldWidget::ensureButtonSummaryPopup()
{
    if (m_buttonSummaryPopup != nullptr)
        return;

    m_buttonSummaryPopup = ToolTipStyleUtils::createPopup(
        this,
        QStringLiteral("bitfieldButtonSummaryPopup"),
        QStringLiteral("bitfieldButtonSummaryPopupLabel"),
        Qt::PlainText,
        &m_buttonSummaryPopupLabel);
    applyButtonSummaryPopupTheme();
}

void BitFieldWidget::hideButtonSummaryPopup()
{
    if (m_buttonSummaryPopup != nullptr)
        m_buttonSummaryPopup->hide();
}

void BitFieldWidget::showButtonSummaryPopup(const QString& text,
                                            QWidget* anchor,
                                            const QPoint& globalPos)
{
    if (text.isEmpty() || anchor == nullptr)
        return;

    ensureButtonSummaryPopup();
    ToolTipStyleUtils::showPopup(m_buttonSummaryPopup,
                                 m_buttonSummaryPopupLabel,
                                 text,
                                 anchor,
                                 globalPos,
                                 m_summaryPopupCornerRadius);
}

void BitFieldWidget::updateButtonSummaryPopupMask()
{
    if (m_buttonSummaryPopup == nullptr)
        return;

    ToolTipStyleUtils::applyRoundedPopupMask(m_buttonSummaryPopup,
                                             qMax(0, m_summaryPopupCornerRadius));
}

void BitFieldWidget::updateBits(const Quantity& number)
{
    // Create a binary copy of number
    // (simply converting it to binary will not work if its base is defined)
    Quantity binNumber(number);
    binNumber.setFormat(Quantity::Format::Fixed() + Quantity::Format::Binary() + Quantity(number).format());
    QString binaryNumberString = DMath::format(binNumber);

    if (number.isZero() || !number.isInteger())
        binaryNumberString.clear();
    else if (number.isNegative())
        binaryNumberString.remove(0, 3); // Remove '-0b'.
    else
        binaryNumberString.remove(0, 2); // Remove '0b'.

    // Keep the high bits so widening the field can show them again.
    m_hasMoreThanMaxBits = binaryNumberString.size() > m_bitWidgets.size();
    for (int bit = 0; bit < m_bitWidgets.size(); ++bit) {
        const auto digit = binaryNumberString.size() - bit - 1;
        m_bitWidgets.at(bit)->setState(digit >= 0 && binaryNumberString.at(digit) == '1');
    }
    updateWidthMessage();
}

void BitFieldWidget::onBitChanged()
{
    // An edit writes a new value using the selected width.
    m_hasMoreThanMaxBits = false;
    for (int bit = m_bitWidth; bit < m_bitWidgets.size(); ++bit)
        m_bitWidgets.at(bit)->setState(false);
    updateWidthMessage();

    int bit = m_bitWidth - 1;
    while (bit > 0 && !m_bitWidgets.at(bit)->state())
        --bit;
    QString expression = MathDsl::BinPrefix;
    for (; bit >= 0; --bit)
        expression += m_bitWidgets.at(bit)->state() ? QLatin1Char('1') : QLatin1Char('0');

    emit bitsChanged(expression);
}

void BitFieldWidget::invertBits()
{
    for (int bit = 0; bit < m_bitWidth; ++bit) {
        BitWidget* widget = m_bitWidgets.at(bit);
        widget->setState(!widget->state());
    }

    onBitChanged();
}

void BitFieldWidget::clear()
{
    for (auto& w : m_bitWidgets)
        w->setState(false);
    m_hasMoreThanMaxBits = false;
    updateWidthMessage();
}

void BitFieldWidget::resetBits()
{
    clear();
    onBitChanged();
}

bool BitFieldWidget::hasSetBits() const
{
    return std::any_of(m_bitWidgets.cbegin(), m_bitWidgets.cbegin() + m_bitWidth,
                       [](const BitWidget* bit) { return bit->state(); });
}

void BitFieldWidget::shiftBitsLeft()
{
    if (!hasSetBits())
        return;

    for (int bit = m_bitWidth - 1; bit > 0; --bit)
        m_bitWidgets.at(bit)->setState(m_bitWidgets.at(bit - 1)->state());
    m_bitWidgets.first()->setState(false);
    onBitChanged();
}

void BitFieldWidget::shiftBitsRight()
{
    if (!hasSetBits())
        return;

    for (int bit = 0; bit < m_bitWidth - 1; ++bit)
        m_bitWidgets.at(bit)->setState(m_bitWidgets.at(bit + 1)->state());
    m_bitWidgets.at(m_bitWidth - 1)->setState(false);
    onBitChanged();
}
