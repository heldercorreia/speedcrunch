// SPDX-FileCopyrightText: 2014-2016, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef BITFIELDWIDGET_H
#define BITFIELDWIDGET_H

#include <QColor>
#include <QLabel>
#include <QWidget>

Q_MOC_INCLUDE("math/quantity.h")

class Quantity;
class QEnterEvent;
class QFrame;
class QPushButton;
class QGridLayout;
class QBoxLayout;

class BitWidget : public QLabel {
    Q_OBJECT

public:
    explicit BitWidget(int apos, QWidget* parent = 0);

    bool state() const { return m_state; }
    void setState(bool state);
    void setThemeColors(const QColor& background,
                        const QColor& foreground,
                        const QColor& hoverBackground,
                        const QColor& hoverForeground,
                        const QColor& selectedBackground,
                        const QColor& selectedForeground);
    void setToolTipThemeColors(const QColor& background,
                               const QColor& foreground,
                               const QColor& outline,
                               int cornerRadius);

signals:
    void stateChanged(bool);

protected:
    void enterEvent(QEnterEvent*) override;
    void leaveEvent(QEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;

private:
    enum class StyleUpdateReason {
        Theme,
        Interaction
    };

    void applySummaryPopupTheme();
    void ensureSummaryPopup();
    void hideSummaryPopup();
    void showSummaryPopup(const QPoint& globalPos);
    void updateSummaryPopupMask();
    void updateStyle(StyleUpdateReason reason);

    enum {
        // TODO: have this scale with screen DPI
        SizePixels = 20,
    };

    Q_DISABLE_COPY(BitWidget)

    bool m_state;
    bool m_pressed = false;
    QString m_toolTipText;
    QFrame* m_summaryPopup = nullptr;
    QLabel* m_summaryPopupLabel = nullptr;
    QColor m_summaryPopupBackgroundColor;
    QColor m_summaryPopupForegroundColor;
    QColor m_summaryPopupOutlineColor;
    int m_summaryPopupCornerRadius = 0;
    QColor m_themeBackground;
    QColor m_themeForeground;
    QColor m_themeHoverBackground;
    QColor m_themeHoverForeground;
    QColor m_themeSelectedBackground;
    QColor m_themeSelectedForeground;
};

class BitFieldWidget : public QWidget {
    Q_OBJECT

public:
    explicit BitFieldWidget(QWidget* parent = 0);
    void setZoomPercent(int percent);
    void setBitWidth(int bitWidth);

signals:
    void bitsChanged(const QString&);
    void zoomChanged(int percent);
    void bitWidthChanged(int bitWidth);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void changeEvent(QEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void wheelEvent(QWheelEvent*) override;
    void resizeEvent(QResizeEvent*) override;

public slots:
    void clear();
    void updateBits(const Quantity&);
    void setThemeColors(const QColor& background,
                        const QColor& foreground,
                        const QColor& hoverBackground = QColor(),
                        const QColor& hoverForeground = QColor(),
                        const QColor& pressedBackground = QColor(),
                        const QColor& pressedForeground = QColor(),
                        const QColor& selectedBackground = QColor(),
                        const QColor& selectedForeground = QColor(),
                        const QColor& buttonBackground = QColor(),
                        const QColor& buttonForeground = QColor(),
                        const QColor& buttonHoverBackground = QColor(),
                        const QColor& buttonHoverForeground = QColor(),
                        const QColor& buttonPressedBackground = QColor(),
                        const QColor& buttonPressedForeground = QColor());
    void setToolTipThemeColors(const QColor& background,
                               const QColor& foreground,
                               const QColor& outline,
                               int cornerRadius);
    void refreshTheme();

private slots:
    void onBitChanged();
    void invertBits();
    void shiftBitsLeft();
    void shiftBitsRight();
    void resetBits();
    void handleDockVisibilityChanged(bool visible);

private:
    bool hasSetBits() const;
    bool isBehindDockTab() const;
    void applyButtonSummaryPopupTheme();
    QString buttonSummaryText(const QObject* watched) const;
    void ensureButtonSummaryPopup();
    void hideButtonSummaryPopup();
    void setupButton(QPushButton* button);
    void showButtonSummaryPopup(const QString& text,
                                QWidget* anchor,
                                const QPoint& globalPos);
    void updateButtonSummaryPopupMask();
    void updateFieldLayout(bool initializing);
    void updateSize();
    void updateWidthMessage();
    void updateVisibleBytes();

    enum {
        // Gap between groups of four bits, both across and down.
        GroupSpacing = 5,
        // Wider gap between bytes in the same row.
        ByteSpacing = 3 * GroupSpacing,
        // Gap between the buttons, and between the bits and the buttons.
        ButtonSpacing = ByteSpacing,
        ButtonCount = 4
    };

    Q_DISABLE_COPY(BitFieldWidget)

    QList<BitWidget*> m_bitWidgets;
    QList<QWidget*> m_bytes;

    int m_bytesPerRow = 0;
    int m_buttonColumns = 0;
    int m_zoomPercent;
    int m_bitWidth;
    bool m_hasMoreThanMaxBits = false;
    QGridLayout* m_fieldLayout = nullptr;
    QGridLayout* m_buttonsLayout;
    QBoxLayout* m_mainLayout = nullptr;

    QPushButton* m_resetButton = nullptr;
    QPushButton* m_invertButton = nullptr;
    QPushButton* m_shiftLeftButton = nullptr;
    QPushButton* m_shiftRightButton = nullptr;
    QLabel* m_widthMessage = nullptr;
    QFrame* m_buttonSummaryPopup = nullptr;
    QLabel* m_buttonSummaryPopupLabel = nullptr;
    QColor m_themeBackground;
    QColor m_themeForeground;
    QColor m_themeHoverBackground;
    QColor m_themeHoverForeground;
    QColor m_themePressedBackground;
    QColor m_themePressedForeground;
    QColor m_themeSelectedBackground;
    QColor m_themeSelectedForeground;
    QColor m_themeButtonBackground;
    QColor m_themeButtonForeground;
    QColor m_themeButtonHoverBackground;
    QColor m_themeButtonHoverForeground;
    QColor m_themeButtonPressedBackground;
    QColor m_themeButtonPressedForeground;
    QColor m_summaryPopupBackgroundColor;
    QColor m_summaryPopupForegroundColor;
    QColor m_summaryPopupOutlineColor;
    int m_summaryPopupCornerRadius = 0;
};

#endif // BITFIELDWIDGET_H
