// SPDX-FileCopyrightText: 2014-2017, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/docks/bitfieldwidget.h"

#include "base/mathdsl.h"
#include "core/settings/settings.h"
#include "gui/theme/menustyleutils.h"
#include "gui/theme/startupappearance.h"
#include "gui/theme/tooltipstyleutils.h"
#include "math/quantity.h"

#include <algorithm>

#include <QActionGroup>
#include <QContextMenuEvent>
#include <QEnterEvent>
#include <QFontMetricsF>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHoverEvent>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtMath>

namespace {

QString bitFieldButtonStyleSheet(const QColor& background,
                                 const QColor& foreground,
                                 const QColor& hoverBackground,
                                 const QColor& hoverForeground,
                                 const QColor& pressedBackground,
                                 const QColor& pressedForeground)
{
    return QStringLiteral(
        "QPushButton {"
        " border: none;"
        " border-radius: 5px;"
        " padding: 0;"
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
             pressedForeground.name());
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
        connect(bitWidget, &BitWidget::stateChanged, this, &BitFieldWidget::onBitChanged);
        m_bitWidgets.append(bitWidget);
    }

    m_bytes.reserve(maximumWidth / 8);
    for (int i = 0; i < maximumWidth; i += 8) {
        auto* byte = new QWidget(this);
        auto* byteLayout = new QHBoxLayout(byte);
        byteLayout->setContentsMargins(0, 0, 0, 0);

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

    m_resetButton = new QPushButton("0", this);
    setupButton(m_resetButton);
    connect(m_resetButton, &QPushButton::clicked, this, &BitFieldWidget::resetBits);

    m_invertButton = new QPushButton("~", this);
    setupButton(m_invertButton);
    connect(m_invertButton, &QPushButton::clicked, this, &BitFieldWidget::invertBits);

    m_shiftLeftButton = new QPushButton("<<", this);
    setupButton(m_shiftLeftButton);
    connect(m_shiftLeftButton, &QPushButton::clicked, this, &BitFieldWidget::shiftBitsLeft);

    m_shiftRightButton = new QPushButton(">>", this);
    setupButton(m_shiftRightButton);
    connect(m_shiftRightButton, &QPushButton::clicked, this, &BitFieldWidget::shiftBitsRight);

    // updateFieldLayout() places the buttons in this grid.
    m_buttonsLayout = new QGridLayout;
    m_fieldLayout = new QGridLayout;

    m_mainLayout = new QBoxLayout(QBoxLayout::LeftToRight);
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
    m_widthMessage->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_widthMessage->hide();

    auto* layout = new QVBoxLayout(this);
    // Let the dock drive the size of the controls without letting their
    // current sizes set a new minimum for the dock.
    layout->setSizeConstraint(QLayout::SetNoConstraint);
    layout->addStretch();
    layout->addLayout(m_mainLayout);
    layout->addWidget(m_widthMessage);
    layout->addStretch();

    updateVisibleBytes();
    updateFieldLayout();
}

QSize BitFieldWidget::sizeHint() const { return {640, 110}; }
QSize BitFieldWidget::minimumSizeHint() const { return {180, 90}; }

void BitFieldWidget::refreshTheme()
{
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
                           cssBorderColor);
    if (styleSheet() != style)
        setStyleSheet(style);
    // Paint the container too, otherwise the parent window shows through.
    setAttribute(Qt::WA_StyledBackground, true);
    const QString buttonStyle = bitFieldButtonStyleSheet(buttonBackground,
                                                        buttonForeground,
                                                        buttonHoverBackground,
                                                        buttonHoverForeground,
                                                        buttonPressedBackground,
                                                        buttonPressedForeground);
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

void BitFieldWidget::updateFieldLayout()
{
    const QSize available =
        rect().marginsRemoved(contentsMargins() + layout()->contentsMargins()).size();
    if (available.isEmpty())
        return;

    QFont contentFont = font();
    contentFont.setPixelSize(TextSize);
    QSize messageSize(0, 0);
    if (!m_widthMessage->isHidden()) {
        const QFontMetricsF metrics(contentFont, this);
        messageSize = QSize(qCeil(metrics.horizontalAdvance(m_widthMessage->text())) + 2,
                            qCeil(metrics.height()) + 2);
    }
    const int messageHeight = messageSize.isEmpty() ? 0 : GroupSpacing + messageSize.height();

    const int byteCount = m_bitWidth / 8;
    qreal scale = 0;
    int bytesPerRow = 0;
    int buttonColumns = 0;
    bool stacked = false;
    const auto considerLayout = [&](int columns, int buttonCols, bool buttonsBelow) {
        const int rows = byteCount / columns;
        const QSize fieldSize(columns * (8 * BitSize + GroupSpacing) + (columns - 1) * ByteSpacing,
                              rows * BitSize + (rows - 1) * GroupSpacing);
        const int buttonRows = ButtonCount / buttonCols;
        const QSize buttonsSize(buttonCols * ButtonWidth + (buttonCols - 1) * ButtonSpacing,
                                buttonRows * ButtonHeight + (buttonRows - 1) * ButtonSpacing);
        const int width = buttonsBelow ? qMax(fieldSize.width(), buttonsSize.width())
                                      : fieldSize.width() + ButtonSpacing + buttonsSize.width();
        const int height = buttonsBelow ? fieldSize.height() + ButtonSpacing + buttonsSize.height()
                                       : qMax(fieldSize.height(), buttonsSize.height());
        const qreal contentWidth = qMax(width, messageSize.width());
        const qreal contentHeight = height + messageHeight;
        const qreal fit = qMin(available.width() / contentWidth, available.height() / contentHeight);
        if (fit > scale) {
            scale = fit;
            bytesPerRow = columns;
            buttonColumns = buttonCols;
            stacked = buttonsBelow;
        }
    };

    // Keep bytes together and choose the arrangement that gives them the most room.
    for (int columns = byteCount; columns >= 1; columns /= 2) {
        considerLayout(columns, 2, false);
        // A single row of buttons can fit beside the bits in a shallow dock.
        considerLayout(columns, ButtonCount, false);
        considerLayout(columns, ButtonCount, true);
        considerLayout(columns, 2, true);
    }

    m_mainLayout->setDirection(stacked ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    if (bytesPerRow != m_bytesPerRow) {
        m_bytesPerRow = bytesPerRow;
        while (QLayoutItem* item = m_fieldLayout->takeAt(0))
            delete item;

        const int rows = byteCount / bytesPerRow;
        for (int row = 0; row < rows; ++row) {
            for (int col = 0; col < bytesPerRow; ++col) {
                const int byteIndex = byteCount - 1 - row * bytesPerRow - col;
                m_fieldLayout->addWidget(m_bytes.at(byteIndex), row, col, Qt::AlignCenter);
            }
        }
    }

    QPushButton* const buttons[] = {m_resetButton, m_invertButton, m_shiftLeftButton, m_shiftRightButton};
    if (buttonColumns != m_buttonColumns) {
        m_buttonColumns = buttonColumns;
        for (QPushButton* button : buttons)
            m_buttonsLayout->removeWidget(button);
        for (int i = 0; i < ButtonCount; ++i)
            m_buttonsLayout->addWidget(buttons[i], i / buttonColumns, i % buttonColumns);
    }

    // Round down each dimension so that rounding cannot push the controls outside the dock.
    const int groupSpacing = qFloor(GroupSpacing * scale);
    const int buttonSpacing = qFloor(ButtonSpacing * scale);
    layout()->setSpacing(groupSpacing);
    m_mainLayout->setSpacing(buttonSpacing);
    m_fieldLayout->setHorizontalSpacing(qFloor(ByteSpacing * scale));
    m_fieldLayout->setVerticalSpacing(groupSpacing);
    m_buttonsLayout->setSpacing(buttonSpacing);
    contentFont.setPixelSize(qMax(1, qFloor(TextSize * scale)));
    QFont bitFont = contentFont;
    bitFont.setPixelSize(qMax(1, qFloor(BitTextSize * scale)));
    const int bitSize = qFloor(BitSize * scale);
    for (BitWidget* bit : m_bitWidgets) {
        bit->setFont(bitFont);
        bit->setFixedSize(bitSize, bitSize);
    }
    // The grid needs the new byte sizes before the nested layouts update their hints.
    for (QWidget* byte : m_bytes) {
        byte->layout()->setSpacing(groupSpacing);
        byte->setFixedSize(8 * bitSize + groupSpacing, bitSize);
    }
    const QSize buttonSize(qFloor(ButtonWidth * scale), qFloor(ButtonHeight * scale));
    for (QPushButton* button : buttons) {
        button->setFont(contentFont);
        button->setFixedSize(buttonSize);
    }
    if (!messageSize.isEmpty()) {
        m_widthMessage->setFont(contentFont);
        m_widthMessage->setFixedHeight(qFloor(messageSize.height() * scale));
    }
    layout()->activate();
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
    updateFieldLayout();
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
    const QString message = tooWide ? tr("Showing the lowest %1 bits").arg(m_bitWidth) : QString();
    if (message == m_widthMessage->text())
        return;

    m_widthMessage->setText(message);
    m_widthMessage->setVisible(tooWide);
    updateFieldLayout();
}

void BitFieldWidget::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (!m_widthMessage)
        return;

    if (event->type() == QEvent::FontChange)
        updateFieldLayout();
    else if (event->type() == QEvent::LanguageChange)
        updateWidthMessage();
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

    MenuStyle::apply(&menu);
    menu.exec(event->globalPos());
}

void BitFieldWidget::wheelEvent(QWheelEvent* event)
{
    const int delta = event->angleDelta().y();
    if (delta == 0 || event->modifiers().testFlag(Qt::ControlModifier)) {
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
    updateFieldLayout();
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
