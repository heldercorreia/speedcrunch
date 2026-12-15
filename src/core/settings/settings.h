// SPDX-FileCopyrightText: 2007-2016, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef CORE_SETTINGS_H
#define CORE_SETTINGS_H

#include <QtCore/QPoint>
#include <QtCore/QSize>
#include <QtCore/QStringList>
#include <QtCore/QList>
#include <QtCore/QMap>

#include <array>

#include "base/complexform.h"
#include "math/floatnum/floatconvert.h"
#include "math/units/unitdisplayoptions.h"

class Settings {
public:
    enum SubsequentLaunchAction {
        ActivateExistingWindow = 0,
        OpenNewWindow = 1,
        OpenNewTab = 2
    };

    enum UpDownArrowBehavior {
        UpDownArrowBehaviorNever = 0,
        UpDownArrowBehaviorAlways = 1,
        UpDownArrowBehaviorSingleLineOnly = 2
    };

    enum KeypadMode {
        KeypadModeDisabled = 0,
        KeypadModeBasicWide = 1,
        KeypadModeBasicNarrow = 2,
        KeypadModeScientificWide = 3,
        KeypadModeScientificNarrow = 4,
        KeypadModeCustom = 5
    };

    static constexpr int DefaultBitfieldZoomPercent = 100;
    static constexpr int MinimumBitfieldZoomPercent = 75;
    static constexpr int MaximumBitfieldZoomPercent = 200;
    static constexpr int BitfieldZoomStepPercent = 25;
    static constexpr std::array<int, 4> BitfieldWidths = {64, 32, 16, 8};

    enum CustomKeypadButtonAction {
        CustomKeypadActionInsertText = 0,
        CustomKeypadActionBackspace = 1,
        CustomKeypadActionClearExpression = 2,
        CustomKeypadActionEvaluateExpression = 3
    };

    enum SystemColorMode {
        SystemColorModeFollowSystem = 0,
        SystemColorModeLight = 1,
        SystemColorModeDark = 2
    };

    enum MenuAppearance {
        MenuAppearanceSystem = 0,
        MenuAppearanceSpeedCrunch = 1
    };

    enum DockAppearance {
        DockAppearanceSystem = 0,
        DockAppearanceSpeedCrunch = 1
    };

    enum PlotsGrid {
        PlotsGridNone = 0,
        PlotsGridCartesian = 1,
        PlotsGridPolar = 2
    };

    enum StatusBarAppearance {
        StatusBarAppearanceSystem = 0,
        StatusBarAppearanceSpeedCrunch = 1
    };

    enum ToolTipAppearance {
        ToolTipAppearanceSystem = 0,
        ToolTipAppearanceSpeedCrunch = 1
    };

    enum ManualAppearance {
        ManualAppearanceSystem = 0,
        ManualAppearanceSpeedCrunch = 1
    };

    enum EditorDisplayStyle {
        EditorDisplayModern = 0,
        EditorDisplayClassic = 1
    };

    enum KeypadAppearance {
        KeypadAppearanceModern = 0,
        KeypadAppearanceClassic = 1
    };

    enum class ExportComments { Hidden = 1, Above = 2, Below = 3 };
    enum class ExportSeparator { On = 1, Off = 2 };

    enum NumberFormatStyle {
        NumberFormatSystem = 0, // Legacy value kept for migration compatibility.
        NumberFormatNoGroupingDot = 1,
        NumberFormatNoGroupingComma = 2,
        NumberFormatSIDot = 3,
        NumberFormatSIComma = 4,
        NumberFormatThreeDigitCommaDot = 5,
        NumberFormatThreeDigitCommaDotFraction = 6,
        NumberFormatThreeDigitDotComma = 7,
        NumberFormatThreeDigitDotCommaFraction = 8,
        NumberFormatThreeDigitSpaceDot = 9,
        NumberFormatThreeDigitSpaceComma = 10,
        NumberFormatThreeDigitUnderscoreDot = 11,
        NumberFormatThreeDigitUnderscoreDotFraction = 12,
        NumberFormatThreeDigitUnderscoreComma = 13,
        NumberFormatThreeDigitUnderscoreCommaFraction = 14,
        NumberFormatIndianCommaDot = 15
    };

    // The width of the spaces that some number formats put between digit groups.
    enum DigitGroupSpacing {
        DigitGroupSpacingSmall = 1,
        DigitGroupSpacingMedium = 2, // A normal space.
        DigitGroupSpacingLarge = 3
    };

    // The values come from math/units/unitdisplayoptions.h, which the unit
    // formatting code reads.
    enum UnitNegativeExponentStyle : char {
        UnitNegativeExponentSuperscript = UnitDisplay::NegativeExponentSuperscript,
        UnitNegativeExponentFraction = UnitDisplay::NegativeExponentFraction
    };

    // Which unit results show: the SI form, the unit as typed, or the unit
    // as typed with the SI form on another line.
    enum ResultUnits : char {
        ResultUnitsSi = UnitDisplay::ResultUnitsSi,
        ResultUnitsTyped = UnitDisplay::ResultUnitsTyped,
        ResultUnitsBoth = UnitDisplay::ResultUnitsBoth
    };

    enum ResultRoundingMode : char {
        ResultRoundingHalfAwayFromZero = 'a',
        ResultRoundingHalfEven = 'e',
        ResultRoundingTowardZero = 'z',
        ResultRoundingTowardPositiveInfinity = 'p',
        ResultRoundingTowardNegativeInfinity = 'm'
    };

    struct CustomKeypadButton {
        int row;
        int column;
        QString label;
        QString text;
        CustomKeypadButtonAction action;
    };

    struct CustomKeypad {
        int rows;
        int columns;
        QList<CustomKeypadButton> buttons;
    };

    static Settings* instance();
    static QString getConfigPath();
    static QString getDataPath();
    static QString getCachePath();
    static bool preparePortableStorage(QString* errorMessage);
    static CustomKeypad defaultCustomKeypad();

    void load();
    void save();
    bool resetToDefaults();
    void saveSessionLayoutJson();

    // Missing actions use their defaults. An empty list disables a shortcut.
    QMap<QString, QStringList> keyBindings;

    char radixCharacter() const; // 0 or '*': Automatic.
    void setRadixCharacter(char c = 0);
    bool isRadixCharacterAuto() const;
    bool isRadixCharacterBoth() const;
    bool isDigitGroupingEnabled() const;
    bool isIndianDigitGrouping() const;
    QString digitGroupingSeparator() const;
    static QString digitGroupingSeparator(NumberFormatStyle style);
    static bool isSpaceDigitGrouping(NumberFormatStyle style);
    // The width of a space between digit groups, relative to a normal space.
    // Always 100 when the number format does not group digits with spaces.
    int digitGroupSpacingPercent() const;
    char decimalSeparator() const;
    void applyNumberFormatStyle();

    bool complexNumbers;
    char imaginaryUnit; // 'i' or 'j'.

    char angleUnit; // 'r': radian; 'd': degree; 'g': gradian; 't': turn; 'v': revolution.

    // 'g': general; 'f': fixed; 'n': engineering; 'e': scientific; 'r': rational;
    // 'b': binary; 'o': octal; 'h': hexadecimal; 's': sexagesimal.
    char resultFormat; // Main notation.
    char alternativeResultFormat; // Secondary notation; '\0': disabled.
    char tertiaryResultFormat; // Tertiary notation; '\0': disabled.
    char quaternaryResultFormat; // Extra line #3 notation; '\0': disabled.
    char quinaryResultFormat; // Extra line #4 notation; '\0': disabled.
    bool secondaryResultEnabled;
    bool tertiaryResultEnabled;
    bool quaternaryResultEnabled;
    bool quinaryResultEnabled;
    bool multipleResultLinesEnabled; // UI toggle: show/use extra result lines.
    int resultPrecision; // Main precision. See HMath documentation.
    bool removeTrailingZeroes;
    char resultRoundingMode;
    char unitNegativeExponentStyle;
    bool autoScaleUnitPrefixes; // Pick readable SI prefixes for display only.
    char resultUnits; // ResultUnits; display only.
    int secondaryResultPrecision; // Secondary precision.
    int tertiaryResultPrecision; // Tertiary precision.
    int quaternaryResultPrecision; // Extra line #3 precision.
    int quinaryResultPrecision; // Extra line #4 precision.
    char resultComplexForm; // Global complex form: 'r' rectangular; 'e' exponential; 't' trigonometric; 'c' cis; 'p' phasor.
    bool secondaryComplexNumbers;
    char secondaryResultComplexForm; // Secondary complex form.
    bool tertiaryComplexNumbers;
    char tertiaryResultComplexForm; // Tertiary complex form.
    bool quaternaryComplexNumbers;
    char quaternaryResultComplexForm; // Extra line #3 complex form.
    bool quinaryComplexNumbers;
    char quinaryResultComplexForm; // Extra line #4 complex form.

    bool autoAns;
    bool autoCalc;
    bool autoCompletion;
    bool autoCompletionAcceptWithEnter;
    bool autoCompletionBuiltInFunctions;
    bool autoCompletionBuiltInVariables;
    bool autoCompletionLongFormUnits;
    bool autoCompletionUserFunctions;
    bool autoCompletionUserVariables;
    UpDownArrowBehavior upDownArrowBehavior;
    DigitGroupSpacing digitGroupSpacing;
    char multiplicationSign; // MultiplicationSign::Style; display only.
    bool digitGroupingIntegerPartOnly;
    NumberFormatStyle numberFormatStyle;
    bool useSelectedDecimalSeparatorOnly;
    bool leaveLastExpression;
    bool syntaxHighlighting;
    bool automaticInputAdjustments;
    bool inputDigitGrouping;
    bool cursorBlinking;
    bool escapeClearsEditor;
    bool hoverHighlightResults;
    bool windowAlwaysOnTop;
    bool autoResultToClipboard;
    bool skipClearSessionConfirmation;
    bool simplifyResultExpressions;
    bool windowPositionSave;
    bool openPrivateTabOnStartup;
    SubsequentLaunchAction subsequentLaunchAction;
    QString startupUserDefinitions;

    bool constantsDockVisible;
    bool functionsDockVisible;
    bool unitsDockVisible;
    bool historyDockVisible;
    bool keypadVisible;
    KeypadMode keypadMode;
    int keypadZoomPercent;
    CustomKeypad customKeypad;
    bool formulaBookDockVisible;
    bool expressionPreviewDockVisible;
    bool statusBarVisible;
    bool menuBarVisible;
    bool variablesDockVisible;
    bool userFunctionsDockVisible;
    bool userUnitsDockVisible;
    bool windowOnfullScreen;
    bool bitfieldVisible;
    int bitfieldZoomPercent = DefaultBitfieldZoomPercent;
    int bitfieldWidth = BitfieldWidths.front();
    QString constantsDockDomain;
    QString constantsDockSubdomain;
    QString constantsDockSearchText;
    QString functionsDockDomain;
    QString functionsDockSearchText;
    QString unitsDockQuantity;
    QString unitsDockSearchText;
    bool unitsDockShowsPrefixedUnits;
    QString userFunctionsDockSearchText;
    QString userUnitsDockSearchText;
    QString variablesDockSearchText;
    QString formulaBookActivePage;
    QString dockColumnOrdersJson;

    QString colorScheme;
    SystemColorMode systemColorMode;
    MenuAppearance menuAppearance;
    DockAppearance dockAppearance;
    StatusBarAppearance statusBarAppearance;
    ToolTipAppearance toolTipAppearance;
    ManualAppearance manualAppearance;
    EditorDisplayStyle editorDisplayStyle;
    bool alignResultsToBottom; // Keep short history just above the editor.
    bool inlineResults; // Show each calculation on one row.
    bool commentsAbove; // Show expression comments above their calculation.
    KeypadAppearance keypadAppearance;
    QString customColorSchemeJson;
    QString displayFont;
    QString sessionLayoutJson;
    int openSessionFilter = 0;

    bool exportTitle;
    ExportComments exportComments;
    ExportSeparator exportSeparator;
    bool exportSingleLine;
    bool exportPageNumbers;

    // The paper size of PDF exports, as a QPageSize key such as "A4". Empty
    // for the usual paper size of the system locale.
    QString pdfPageSize;
    bool pdfLandscape; // Lay out PDF pages wider than they are tall.
    int pdfResolution; // Dots per inch of PDF exports.

    QString language;

    QByteArray windowState;
    QByteArray windowGeometry;
    QByteArray manualWindowGeometry;

private:
    Settings();
    Q_DISABLE_COPY(Settings)
};

inline char g_runtimeResultRoundingMode =
    Settings::ResultRoundingHalfAwayFromZero;

inline bool isValidResultRoundingMode(char mode)
{
    if (mode != Settings::ResultRoundingHalfAwayFromZero
        && mode != Settings::ResultRoundingHalfEven
        && mode != Settings::ResultRoundingTowardZero
        && mode != Settings::ResultRoundingTowardPositiveInfinity
        && mode != Settings::ResultRoundingTowardNegativeInfinity) {
        return false;
    }
    return true;
}

inline void setRuntimeResultRoundingMode(char mode)
{
    if (!isValidResultRoundingMode(mode))
        return;
    g_runtimeResultRoundingMode = mode;

    io_rounding_mode ioMode = IO_ROUND_HALF_AWAY_FROM_ZERO;
    if (mode == Settings::ResultRoundingHalfEven)
        ioMode = IO_ROUND_HALF_EVEN;
    else if (mode == Settings::ResultRoundingTowardZero)
        ioMode = IO_ROUND_TOWARD_ZERO;
    else if (mode == Settings::ResultRoundingTowardPositiveInfinity)
        ioMode = IO_ROUND_TOWARD_PLUS_INFINITY;
    else if (mode == Settings::ResultRoundingTowardNegativeInfinity)
        ioMode = IO_ROUND_TOWARD_MINUS_INFINITY;
    float_set_output_rounding_mode(ioMode);
}

inline char runtimeResultRoundingMode()
{
    return g_runtimeResultRoundingMode;
}

#endif
