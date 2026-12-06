// SPDX-FileCopyrightText: 2007-2011, 2013-2016, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "core/startupdiagnostics.h"

#include "gui/resultdisplay.h"
#include "gui/startupappearance.h"
#include "gui/menustyleutils.h"

#include "gui/displayformatutils.h"
#include "gui/resultlineformatutils.h"
#include "gui/oklchutils.h"
#include "core/functions.h"
#include "core/mathexport.h"
#include "core/mathpreviewexpression.h"
#include "core/numberformatter.h"
#include "core/regexpatterns.h"
#include "core/settings.h"
#include "core/units.h"
#include "core/unicodechars.h"
#include "core/mathdsl.h"
#include "gui/simplifiedexpressionutils.h"
#include "gui/syntaxhighlighter.h"
#include "gui/tooltipstyleutils.h"
#include "gui/uiconfig.h"
#include "math/cmath.h"
#include "math/floatnum/floatconfig.h"
#include "core/evaluator.h"
#include "core/session.h"
#include "core/sessionhistory.h"

#include <QLatin1String>
#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QFrame>
#include <QHoverEvent>
#include <QIcon>
#include <QKeySequence>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPolygonF>
#include <QLinearGradient>
#include <QScrollBar>
#include <QSet>
#include <QTextDocumentFragment>
#include <QToolButton>
#include <QtMath>

#include <algorithm>
#include <limits>
#include <optional>

namespace {
using ResultLineFormatUtils::HistoryResultMatch;

constexpr int kResultDisplayHorizontalPadding = UiConfig::ModernEditorHorizontalMargin;
constexpr int kResultDisplayFadeHeight = 28;

struct ResultDisplayScrollBarColors
{
    QColor track;
    QColor thumb;
    QColor hoverThumb;
    QColor pressedThumb;
};

struct ScrollToBottomButtonColors
{
    QColor background;
    QColor foreground;
    QColor hoverBackground;
    QColor hoverForeground;
    QColor outline;
};

QPointF badgeCenter(const QRect& rect)
{
    return QPointF(rect.x() + rect.width() * 0.5, rect.y() + rect.height() * 0.5);
}

QColor hoverColorForBackground(const QColor& background)
{
    const bool isLightBackground = background.lightnessF() >= 0.5;
    const QColor target = isLightBackground ? QColor(Qt::black) : QColor(Qt::white);
    const qreal blendFactor = 0.12; // subtle, but always visible even on pure black/white backgrounds

    auto mixChannel = [blendFactor](int from, int to) {
        return qBound(0, static_cast<int>(from + (to - from) * blendFactor), 255);
    };

    return QColor(mixChannel(background.red(), target.red()),
                  mixChannel(background.green(), target.green()),
                  mixChannel(background.blue(), target.blue()));
}

QVector<QColor> resultDisplayShadesFromBackground(const QColor& background)
{
    const QColor base = background.isValid()
        ? background
        : QApplication::palette().color(QPalette::Base);
    return generateOklchShades(base, UiConfig::Shade500 + 1, themePolarityForBackground(base));
}

QColor shadeOrFallback(const QVector<QColor>& shades, int index, const QColor& fallback)
{
    return shades.value(index, fallback);
}

ResultDisplayScrollBarColors scrollBarColorsForResultBackground(const QColor& background)
{
    const QVector<QColor> shades = resultDisplayShadesFromBackground(background);
    // Result-display scrollbar colors are generated from the result background
    // itself: the track stays on the result surface, while the thumb advances
    // through the same OKLCH shade steps used elsewhere for normal, hovered,
    // and pressed scrollbar states. This keeps scrollbars independent from any
    // obsolete color-scheme role while preserving the existing shade semantics.
    const QColor track = shadeOrFallback(shades, UiConfig::ResultDisplayShade, background);
    const QColor thumb = shadeOrFallback(shades, UiConfig::ResultDisplayScrollbarShade, track);
    const QColor hoverThumb = shadeOrFallback(shades, UiConfig::ResultDisplayScrollbarHoverShade, thumb);
    const QColor pressedThumb = shadeOrFallback(shades, UiConfig::ResultDisplayScrollbarPressedShade, hoverThumb);
    return { track, thumb, hoverThumb, pressedThumb };
}

ScrollToBottomButtonColors scrollToBottomButtonColorsForResultBackground(const QColor& background)
{
    const QVector<QColor> shades = resultDisplayShadesFromBackground(background);
    const QColor normalBackground =
        shadeOrFallback(shades, UiConfig::ScrollToBottomButtonBackgroundShade, background);
    const QColor hoverBackground =
        shadeOrFallback(shades, UiConfig::ScrollToBottomButtonHoverBackgroundShade, normalBackground);
    const QColor outline =
        shadeOrFallback(shades, UiConfig::ScrollToBottomButtonOutlineShade, hoverBackground);
    return {
        normalBackground,
        aaForegroundForBackground(normalBackground),
        hoverBackground,
        aaForegroundForBackground(hoverBackground),
        outline
    };
}

QIcon downArrowIcon(const QColor& color)
{
    QPixmap pixmap(16, 16);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawPolygon(QPolygonF{
        QPointF(3.5, 5.5),
        QPointF(12.5, 5.5),
        QPointF(8.0, 11.0)
    });
    return QIcon(pixmap);
}

void applyContextMenuTheme(QMenu* menu,
                           const QColor& background,
                           const QColor& foreground,
                           const QColor& hoverBackground,
                           const QColor& hoverForeground)
{
    const QColor effectiveHoverBackground = hoverBackground.isValid()
        ? hoverBackground
        : background;
    const QColor effectiveHoverForeground = hoverForeground.isValid()
        ? hoverForeground
        : foreground;
    if (background.isValid() && foreground.isValid())
        MenuStyle::setThemeColors(menu, background, foreground,
                                  effectiveHoverBackground, effectiveHoverForeground);
    else
        MenuStyle::apply(menu);
}

int maxRenderedHistoryEntries(const Session* session)
{
    static const int kDefaultMaxRenderedHistoryEntries = 800;
    const int configuredLimit = session != nullptr ? session->historyLimit() : 0;
    if (configuredLimit > 0)
        return qMin(configuredLimit, kDefaultMaxRenderedHistoryEntries);
    return kDefaultMaxRenderedHistoryEntries;
}

int firstDisplayedHistoryIndexForCount(int historyCount, const Session* session)
{
    return qMax(0, historyCount - maxRenderedHistoryEntries(session));
}

void cloneMenuActions(const QMenu* sourceMenu, QMenu* targetMenu)
{
    const QList<QAction*> sourceActions = sourceMenu->actions();
    for (QAction* sourceAction : sourceActions) {
        if (sourceAction->isSeparator()) {
            targetMenu->addSeparator();
            continue;
        }

        QMenu* sourceSubmenu = sourceAction->menu();
        if (sourceSubmenu != 0) {
            QMenu* clonedSubmenu = targetMenu->addMenu(sourceSubmenu->title());
            clonedSubmenu->setEnabled(sourceAction->isEnabled());
            cloneMenuActions(sourceSubmenu, clonedSubmenu);
            continue;
        }

        targetMenu->addAction(sourceAction);
    }
}

QString formatResultForClipboard(const Quantity& value)
{
    QString textToCopy = NumberFormatter::format(value);
    textToCopy.replace(
        RegExpPatterns::missingQuantSpBeforeUnit(),
        QStringLiteral("\\1") + QString(MathDsl::QuantSp) + QString(MathDsl::UnitStart));
    textToCopy.replace(UnicodeChars::MinusSign, MathDsl::SubOpAl1);
    return textToCopy;
}

QStringList formatResultLines(const HistoryEntry& entry, const Evaluator* evaluator,
                              HistoryResultMatch historyMatch = HistoryResultMatch::None)
{
    Settings* settings = Settings::instance();
    const bool oldComplexNumbers = settings->complexNumbers;
    const char oldImaginaryUnit = settings->imaginaryUnit;
    const char oldAngleUnit = settings->angleUnit;
    const char oldResultFormat = settings->resultFormat;
    const int oldResultPrecision = settings->resultPrecision;
    const char oldResultComplexForm = settings->resultComplexForm;
    const bool oldMultiple = settings->multipleResultLinesEnabled;
    const bool oldSecondaryEnabled = settings->secondaryResultEnabled;
    const bool oldTertiaryEnabled = settings->tertiaryResultEnabled;
    const bool oldQuaternaryEnabled = settings->quaternaryResultEnabled;
    const bool oldQuinaryEnabled = settings->quinaryResultEnabled;
    const char oldSecondaryFormat = settings->alternativeResultFormat;
    const char oldTertiaryFormat = settings->tertiaryResultFormat;
    const char oldQuaternaryFormat = settings->quaternaryResultFormat;
    const char oldQuinaryFormat = settings->quinaryResultFormat;
    const int oldSecondaryPrecision = settings->secondaryResultPrecision;
    const int oldTertiaryPrecision = settings->tertiaryResultPrecision;
    const int oldQuaternaryPrecision = settings->quaternaryResultPrecision;
    const int oldQuinaryPrecision = settings->quinaryResultPrecision;
    const char oldSecondaryComplex = settings->secondaryResultComplexForm;
    const char oldTertiaryComplex = settings->tertiaryResultComplexForm;
    const char oldQuaternaryComplex = settings->quaternaryResultComplexForm;
    const char oldQuinaryComplex = settings->quinaryResultComplexForm;

    const EvaluationContext& ctx = entry.contextRef();
    settings->complexNumbers = ctx.complexOn;
    settings->imaginaryUnit = (ctx.unit == 'j') ? 'j' : 'i';
    settings->angleUnit = ctx.angle;
    settings->resultFormat = ctx.main.fmt;
    settings->resultPrecision = ctx.main.prec;
    settings->resultComplexForm = ctx.main.cplx;
    // Rounding, unit notation and trailing zeroes are display settings: the
    // results always follow their current values, not the entry's.

    settings->multipleResultLinesEnabled = !ctx.extras.isEmpty();
    settings->secondaryResultEnabled = false;
    settings->tertiaryResultEnabled = false;
    settings->quaternaryResultEnabled = false;
    settings->quinaryResultEnabled = false;
    if (ctx.extras.size() > 0) {
        settings->secondaryResultEnabled = true;
        settings->alternativeResultFormat = ctx.extras.at(0).fmt;
        settings->secondaryResultPrecision = ctx.extras.at(0).prec;
        settings->secondaryResultComplexForm = ctx.extras.at(0).cplx;
    }
    if (ctx.extras.size() > 1) {
        settings->tertiaryResultEnabled = true;
        settings->tertiaryResultFormat = ctx.extras.at(1).fmt;
        settings->tertiaryResultPrecision = ctx.extras.at(1).prec;
        settings->tertiaryResultComplexForm = ctx.extras.at(1).cplx;
    }
    if (ctx.extras.size() > 2) {
        settings->quaternaryResultEnabled = true;
        settings->quaternaryResultFormat = ctx.extras.at(2).fmt;
        settings->quaternaryResultPrecision = ctx.extras.at(2).prec;
        settings->quaternaryResultComplexForm = ctx.extras.at(2).cplx;
    }
    if (ctx.extras.size() > 3) {
        settings->quinaryResultEnabled = true;
        settings->quinaryResultFormat = ctx.extras.at(3).fmt;
        settings->quinaryResultPrecision = ctx.extras.at(3).prec;
        settings->quinaryResultComplexForm = ctx.extras.at(3).cplx;
    }

    const QStringList lines = ResultLineFormatUtils::formatResultLinesForDisplay(
        entry.expr(),
        entry.interpretedExpr(),
        entry.result(),
        false,
        true,
        evaluator,
        false,
        historyMatch);

    settings->complexNumbers = oldComplexNumbers;
    settings->imaginaryUnit = oldImaginaryUnit;
    settings->angleUnit = oldAngleUnit;
    settings->resultFormat = oldResultFormat;
    settings->resultPrecision = oldResultPrecision;
    settings->resultComplexForm = oldResultComplexForm;
    settings->multipleResultLinesEnabled = oldMultiple;
    settings->secondaryResultEnabled = oldSecondaryEnabled;
    settings->tertiaryResultEnabled = oldTertiaryEnabled;
    settings->quaternaryResultEnabled = oldQuaternaryEnabled;
    settings->quinaryResultEnabled = oldQuinaryEnabled;
    settings->alternativeResultFormat = oldSecondaryFormat;
    settings->tertiaryResultFormat = oldTertiaryFormat;
    settings->quaternaryResultFormat = oldQuaternaryFormat;
    settings->quinaryResultFormat = oldQuinaryFormat;
    settings->secondaryResultPrecision = oldSecondaryPrecision;
    settings->tertiaryResultPrecision = oldTertiaryPrecision;
    settings->quaternaryResultPrecision = oldQuaternaryPrecision;
    settings->quinaryResultPrecision = oldQuinaryPrecision;
    settings->secondaryResultComplexForm = oldSecondaryComplex;
    settings->tertiaryResultComplexForm = oldTertiaryComplex;
    settings->quaternaryResultComplexForm = oldQuaternaryComplex;
    settings->quinaryResultComplexForm = oldQuinaryComplex;
    return lines;
}

QString formattedExpressionForDisplay(const HistoryEntry& entry, const Evaluator* evaluator)
{
    if (Settings::instance()->automaticInputAdjustments && !entry.adjustedExpressionLine().isEmpty())
        return entry.adjustedExpressionLine();

    return ResultLineFormatUtils::formattedExpressionLineForDisplay(
        entry.expr(),
        entry.interpretedExpr(),
        evaluator);
}

QString simplifiedExpressionLineForDisplay(const HistoryEntry& entry, const Evaluator* evaluator,
                                          const QStringList& renderedLines,
                                          bool checkAllResultFormats = false)
{
    // Every successful calculation has a numeric result. A single saved output
    // row therefore cannot be a separate simplified expression.
    if (renderedLines.size() < 3
        || (!checkAllResultFormats && !Settings::instance()->simplifyResultExpressions))
        return QString();

    const QString interpreted = entry.interpretedExpr().section(MathDsl::CommentSep, 0, 0);
    const QString source = entry.expr().section(MathDsl::CommentSep, 0, 0);
    if (SimplifiedExpressionUtils::isPlainNumericArithmeticExpression(interpreted)
        && SimplifiedExpressionUtils::isPlainNumericArithmeticExpression(source))
        return QString();

    const int assignment = interpreted.indexOf(MathDsl::Equals);
    const int sourceAssignment = source.indexOf(MathDsl::Equals);
    if (assignment > 0 && sourceAssignment > 0
        && source.left(sourceAssignment).trimmed() == interpreted.left(assignment).trimmed()) {
        const Evaluator* scanner = evaluator ? evaluator : Evaluator::instance();
        const Tokens left = scanner->scan(interpreted.left(assignment));
        if (left.valid() && left.size() == 1 && left.first().isIdentifier()) {
            // A simplified variable assignment keeps its '='. If the recorded
            // result rows contain none, there is no symbolic row to highlight.
            bool hasAssignmentRow = false;
            for (int i = 1; i < renderedLines.size(); ++i) {
                if (renderedLines.at(i).startsWith(QLatin1String("= "))
                    && renderedLines.at(i).indexOf(MathDsl::Equals, 2) >= 0) {
                    hasAssignmentRow = true;
                    break;
                }
            }
            if (!hasAssignmentRow)
                return QString();
        }
    }

    // The formatter puts the optional simplified expression before all result
    // formats. Compare that saved row with results formatted from the saved
    // value and context, without simplifying the original expression again.
    const QString& candidate = renderedLines.at(1);
    if (!candidate.startsWith(QLatin1String("= ")))
        return QString();
    if (SimplifiedExpressionUtils::isStandaloneSexagesimalTimeLiteral(candidate.mid(2)))
        return QString();
    StartupDiagnostics::Scope timing("Infer simplified history line from saved results");
    if (candidate.indexOf(MathDsl::Equals, 2) >= 0)
        return candidate;
    // An exact alternative can move ahead of a rounded primary result.
    const bool matchAllResults = checkAllResultFormats
        || std::any_of(renderedLines.cbegin() + 2, renderedLines.cend(),
            [](const QString& line) { return line.startsWith(MathDsl::Approximate); });
    const Quantity value = entry.result();
    if (!matchAllResults && !value.isCollection() && value.isDimensionless()
        && value.unitName().isEmpty() && value.numericValue().imag.isZero()) {
        static const QSet<QString> resultIdentifiers {
            QStringLiteral("i"), QStringLiteral("j"), QStringLiteral("e"),
            QStringLiteral("pi"), QString(UnicodeChars::Pi),
            QStringLiteral("nan"), QStringLiteral("inf"), QStringLiteral("infinity"),
            QStringLiteral("sqrt"), QStringLiteral("cbrt"), QStringLiteral("exp"), QStringLiteral("cis"),
            QStringLiteral("√"), QStringLiteral("∛"),
            QStringLiteral("rad"), QStringLiteral("deg"), QStringLiteral("gon"),
            QStringLiteral("turn"), QStringLiteral("rev")
        };
        const Evaluator* scanner = evaluator ? evaluator : Evaluator::instance();
        for (const Token& token : scanner->scan(candidate.mid(2))) {
            if (token.isIdentifier() && !resultIdentifiers.contains(token.text().toLower()))
                return candidate;
        }
    }
    const QStringList results = formatResultLines(entry, evaluator,
        matchAllResults ? HistoryResultMatch::All : HistoryResultMatch::Primary);
    if (results.contains(candidate))
        return QString();
    // Digit grouping and decimal separators are application preferences, not
    // part of a saved calculation's format context. Ignore their presentation
    // differences when matching a saved result to its numerical counterpart.
    const auto comparisonText = [](QString text) {
        if (text.startsWith(MathDsl::Equals) || text.startsWith(MathDsl::Approximate))
            text.remove(0, 1);
        text = Evaluator::expandSuperscriptPowers(text);
        text = ResultLineFormatUtils::normalizeResultLineForComparison(text);
        text.remove(QRegularExpression(QStringLiteral("[\\s\\p{Zs}.,]+")));
        return text;
    };
    const QString normalized = comparisonText(candidate);
    for (const QString& result : results) {
        if (comparisonText(result) == normalized)
            return QString();
    }
    return candidate;
}

bool isSimplifiedExpressionRenderLine(const QStringList& renderedLines, int lineIndex, const QString& simplifiedLine)
{
    if (lineIndex <= 0 || lineIndex >= renderedLines.size())
        return false;

    const QString line = renderedLines.at(lineIndex);
    if (!line.startsWith(QLatin1String("= ")))
        return false;

    return !simplifiedLine.isEmpty() && line == simplifiedLine;
}

// The stored lines of an entry show the display settings of their time:
// rounding mode, unit notation, trailing zeroes, simplified expressions,
// automatic SI prefixes and result units. When those differ from now, or are unknown (entries from
// older versions), the result lines are rendered again from the stored
// quantity under the entry's own evaluation context with the current display
// settings. Nothing is evaluated again and the stored entry does not change;
// the new lines are cached until the settings change.
QStringList storedOrCurrentHistoryLines(const HistoryEntry& entry, const Evaluator* evaluator)
{
    const QStringList stored = entry.renderedLines();
    const Quantity result = entry.result();
    // Without a saved context, the lines cannot be rendered again reliably.
    if (!entry.hasContext() || result.isNan() || result.isSymbolic())
        return stored;

    Settings* settings = Settings::instance();
    const char round = runtimeResultRoundingMode();
    const char unitExp = runtimeUnitNegativeExponentStyle();
    const bool removeTrailingZeroes = settings->removeTrailingZeroes;
    const bool simplifyExpressions = settings->simplifyResultExpressions;
    const char prefixScaling = runtimeAutoScaleUnitPrefixes() ? 'y' : 'n';
    const char resultUnits = runtimeResultUnits();
    const EvaluationContext& ctx = entry.contextRef();
    bool differs = ctx.round != round || ctx.removeTrailingZeroes != removeTrailingZeroes
        || ctx.simplifyExpressions != simplifyExpressions;
    // The unit settings only change results with units.
    if (result.hasUnit() || !result.isDimensionless()) {
        differs = differs || ctx.unitExp != unitExp || ctx.prefixScaling != prefixScaling
            || ctx.resultUnits != resultUnits;
    }
    if (!differs)
        return stored;

    // Every setting is a 7-bit character or a flag, so the key is unique.
    const int key = (int(round) << 16) | (int(unitExp) << 8) | int(resultUnits)
        | (prefixScaling == 'y' ? 1 << 24 : 0) | (removeTrailingZeroes ? 1 << 25 : 0)
        | (simplifyExpressions ? 1 << 26 : 0);
    QStringList lines;
    if (entry.cachedDisplayLines(key, &lines))
        return lines;
    {
        ScopedEvaluationContext context(*settings);
        context.apply(ctx);
        settings->resultRoundingMode = round;
        settings->unitNegativeExponentStyle = unitExp;
        setRuntimeResultRoundingMode(round);
        setRuntimeUnitNegativeExponentStyle(unitExp);
        lines.append(stored.value(0));
        lines.append(ResultLineFormatUtils::formatResultLinesForDisplay(
            entry.expr(), entry.interpretedExpr(), result, false, true, evaluator));
    }
    entry.setCachedDisplayLines(key, lines);
    return lines;
}

QStringList renderedHistoryLinesForDisplay(const HistoryEntry& entry, const Evaluator* evaluator)
{
    if (entry.hasRenderedLines()) {
        QStringList lines = storedOrCurrentHistoryLines(entry, evaluator);
        if (Settings::instance()->automaticInputAdjustments && !entry.adjustedExpressionLine().isEmpty())
            lines.first() = entry.adjustedExpressionLine();
        if (lines.size() > 2) {
            ResultLineFormatUtils::putExactResultLinesFirst(lines, 1);
            const QString interpreted = entry.interpretedExpr();
            const QString expression = interpreted.isEmpty() ? entry.expr() : interpreted;
            // A user function's definition may have changed since this calculation.
            if (expression.contains(QLatin1String("rand"), Qt::CaseInsensitive)
                && Evaluator::expressionUsesRandomFunction(expression)
                && !simplifiedExpressionLineForDisplay(entry, evaluator, lines, true).isEmpty()) {
                lines.removeAt(1);
            }
        }
        return lines;
    }

    QStringList lines;
    lines.append(formattedExpressionForDisplay(entry, evaluator));
    if (!entry.result().isNan())
        lines.append(formatResultLines(entry, evaluator));
    return lines;
}

QString formattedExpressionForDisplay(const QString& expression,
                                     const QString& interpretedExpression,
                                     const Evaluator* evaluator)
{
    return ResultLineFormatUtils::formattedExpressionLineForDisplay(
        expression,
        interpretedExpression,
        evaluator);
}

const Session* displaySession(const ResultDisplay* display)
{
    return display != nullptr ? display->session() : nullptr;
}

using RowSegment = SyntaxHighlightBlockData::Segment;

// Puts the lines of a calculation on one row: the expression, its results,
// then the expression's comment, so the comment does not split the math.
QString inlineHistoryRow(const QStringList& lines, const QString& simplifiedLine = QString(),
                         QVector<RowSegment>* segments = nullptr)
{
    QString row;
    const auto appendPart = [&row, segments](const QString& part, RowSegment::Kind kind) {
        if (part.isEmpty())
            return;
        if (!row.isEmpty())
            row += UnicodeChars::Space;
        if (segments != nullptr)
            segments->append({int(row.size()), int(part.size()), kind});
        row += part;
    };

    const QString expressionLine = lines.value(0);
    appendPart(MathPreview::withoutComment(expressionLine), RowSegment::Expression);
    for (int i = 1; i < lines.size(); ++i) {
        appendPart(lines.at(i), isSimplifiedExpressionRenderLine(lines, i, simplifiedLine)
            ? RowSegment::SimplifiedResult : RowSegment::Result);
    }
    appendPart(MathPreview::commentText(expressionLine), RowSegment::Comment);
    return row;
}

// One display line of a calculation. Lines with parts are highlighted part by
// part; a simplified result line is highlighted as an expression.
struct HistoryDisplayLine {
    QString text;
    QVector<RowSegment> segments;
    bool simplified = false;
};

// Lays out the lines of a calculation for the display. With comments above,
// the expression's comment gets its own line before the calculation. With
// inline results, the expression and its results share one row.
QVector<HistoryDisplayLine> historyDisplayLines(const QStringList& lines, const QString& simplifiedLine,
                                                bool inlineResults, bool commentsAbove)
{
    QVector<HistoryDisplayLine> displayLines;
    QStringList calculationLines = lines;
    bool movedComment = false;
    if (commentsAbove && !calculationLines.isEmpty()) {
        const QString comment = MathPreview::commentText(calculationLines.constFirst());
        const QString expression = MathPreview::withoutComment(calculationLines.constFirst());
        // A calculation that is only a comment stays as it is.
        if (!comment.isEmpty() && !expression.isEmpty()) {
            displayLines.append({comment, {{0, int(comment.size()), RowSegment::Comment}}});
            calculationLines.first() = expression;
            movedComment = true;
        }
    }

    if (inlineResults) {
        HistoryDisplayLine row;
        row.text = inlineHistoryRow(calculationLines, simplifiedLine, &row.segments);
        displayLines.append(row);
        return displayLines;
    }

    for (int i = 0; i < calculationLines.size(); ++i) {
        HistoryDisplayLine line{calculationLines.at(i)};
        // Mark the expression line too, so a double-click on it still reuses
        // the whole expression when its comment is on the line above.
        if (i == 0 && movedComment)
            line.segments.append({0, int(line.text.size()), RowSegment::Expression});
        line.simplified = isSimplifiedExpressionRenderLine(calculationLines, i, simplifiedLine);
        displayLines.append(line);
    }
    return displayLines;
}

QStringList historyDisplayTexts(const QVector<HistoryDisplayLine>& displayLines)
{
    QStringList texts;
    texts.reserve(displayLines.size());
    for (const HistoryDisplayLine& line : displayLines)
        texts.append(line.text);
    return texts;
}

// Stores how a display line is highlighted. Without a highlighter, the
// caller highlights the line later.
void setHistoryLineData(QTextBlock block, const HistoryDisplayLine& line, SyntaxHighlighter* highlighter)
{
    const auto* data = dynamic_cast<const SyntaxHighlightBlockData*>(block.userData());
    const bool plainLine = line.segments.isEmpty() && !line.simplified;
    const bool unchanged = data == nullptr
        ? plainLine
        : data->segments == line.segments && data->highlightResultExpressionSyntax == line.simplified;
    if (unchanged)
        return;

    // A line that is one whole expression or comment part has the colors
    // it already got without parts. Its part only serves double-clicks, so
    // it needs no second highlight. Highlighting thousands of comment lines
    // one by one would slow down loading a long history.
    const bool wholeLinePart = !line.simplified && line.segments.size() == 1
        && line.segments.constFirst().start == 0 && line.segments.constFirst().length == line.text.size()
        && line.segments.constFirst().kind != RowSegment::Result
        && line.segments.constFirst().kind != RowSegment::SimplifiedResult;
    const bool highlightedWithoutParts = data == nullptr;
    if (plainLine) {
        block.setUserData(nullptr);
    } else {
        auto* lineData = new SyntaxHighlightBlockData;
        lineData->segments = line.segments;
        lineData->highlightResultExpressionSyntax = line.simplified;
        block.setUserData(lineData);
    }
    if (highlighter != nullptr && !(wholeLinePart && highlightedWithoutParts))
        highlighter->rehighlightBlock(block);
}

// The part of an inline row at a cursor position. A position on the space
// between two parts belongs to the part on its side.
std::optional<RowSegment> inlineRowSegmentAt(const QTextBlock& block, int positionInBlock)
{
    const auto* data = dynamic_cast<const SyntaxHighlightBlockData*>(block.userData());
    if (data == nullptr)
        return std::nullopt;
    for (const RowSegment& segment : data->segments) {
        if (positionInBlock >= segment.start && positionInBlock <= segment.start + segment.length)
            return segment;
    }
    return std::nullopt;
}

}

ResultDisplay::ResultDisplay(QWidget* parent)
    : QPlainTextEdit(parent)
    , m_highlighter(new SyntaxHighlighter(this))
    , m_scrolledLines(0)
    , m_scrollDirection(0)
    , m_isScrollingPageOnly(false)
    , m_hoverHighlightEnabled(true)
    , m_scrollBarHovered(false)
    , m_historyBlockIndexCacheDirty(true)
    , m_hoveredHistoryIndex(-1)
    , m_editingHistoryIndex(-1)
    , m_count(0)
    , m_firstDisplayedHistoryIndex(0)
    , m_loadedSessionCount(1)
    , m_closeSessionEnabled(false)
    , m_bottomAligned(Settings::instance()->alignResultsToBottom)
    , m_inlineResults(Settings::instance()->inlineResults)
    , m_commentsAbove(Settings::instance()->commentsAbove)
    , m_session(nullptr)
    , m_themeSurfaceColor()
    , m_toolTipBackgroundColor()
    , m_toolTipForegroundColor()
    , m_toolTipOutlineColor()
    , m_hoverActionPopup(nullptr)
    , m_hoverActionPopupLabel(nullptr)
    , m_hoverHighlightColor()
    , m_primaryColor()
    , m_contextMenuBackgroundColor()
    , m_contextMenuForegroundColor()
    , m_contextMenuHoverBackgroundColor()
    , m_contextMenuHoverForegroundColor()
    , m_hoveredActionBadge(NoActionBadge)
    , m_scrollToBottomButtonHovered(false)
    , m_scrollToBottomButton(new QToolButton(this))
{
    StartupDiagnostics::Scope timing("Initialize result display controls");
    applyEditorDisplayStyle();
    MenuStyle::install();
    setBackgroundRole(QPalette::Base);
    setLayoutDirection(Qt::LeftToRight);
    setMinimumWidth(150);
    setReadOnly(true);
    setFocusPolicy(Qt::NoFocus);
    setWordWrapMode(QTextOption::WrapAnywhere);
    setMouseTracking(true);

    QScrollBar* bar = verticalScrollBar();
    bar->setAttribute(Qt::WA_Hover, true);
    bar->setMouseTracking(true);
    bar->installEventFilter(this);
    horizontalScrollBar()->installEventFilter(this);
    connect(bar, &QScrollBar::valueChanged, this, [this]() {
        updateScrollToBottomButtonVisibility();
        viewport()->update();
    });
    connect(bar, &QScrollBar::rangeChanged, this, [this]() {
        repositionScrollToBottomButton();
        updateScrollToBottomButtonVisibility();
        viewport()->update();
    });

    m_scrollToBottomButton->setFocusPolicy(Qt::NoFocus);
    m_scrollToBottomButton->setObjectName(QStringLiteral("ScrollToBottomButton"));
    m_scrollToBottomButton->setCursor(Qt::PointingHandCursor);
    m_scrollToBottomButton->setToolTip(QString());
    m_scrollToBottomButton->setIconSize(QSize(16, 16));
    m_scrollToBottomButton->setFixedSize(30, 30);
    m_scrollToBottomButton->setAttribute(Qt::WA_Hover, true);
    m_scrollToBottomButton->setMouseTracking(true);
    m_scrollToBottomButton->installEventFilter(this);
    updateScrollToBottomButtonStyle();
    connect(m_scrollToBottomButton, &QToolButton::clicked, this, &ResultDisplay::scrollToBottom);
    m_scrollToBottomButton->hide();
    repositionScrollToBottomButton();

    // Appending text blocks the layout's size signal, so also watch edits.
    connect(document(), &QTextDocument::contentsChanged,
            this, &ResultDisplay::updateBottomAlignment);
    connect(document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged,
            this, &ResultDisplay::updateBottomAlignment);
}

bool ResultDisplay::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == verticalScrollBar() || watched == horizontalScrollBar()) {
        if (event->type() == QEvent::Show || event->type() == QEvent::Hide
            || event->type() == QEvent::Move || event->type() == QEvent::Resize)
            repositionScrollToBottomButton();
    }

    if (watched == verticalScrollBar()) {
        if (event->type() == QEvent::Enter || event->type() == QEvent::HoverEnter) {
            if (!m_scrollBarHovered) {
                m_scrollBarHovered = true;
                updateScrollBarStyleSheet();
            }
        } else if (event->type() == QEvent::Leave || event->type() == QEvent::HoverLeave) {
            if (m_scrollBarHovered) {
                m_scrollBarHovered = false;
                updateScrollBarStyleSheet();
            }
        }
    } else if (watched == m_scrollToBottomButton) {
        if (event->type() == QEvent::Enter || event->type() == QEvent::HoverEnter) {
            if (!m_scrollToBottomButtonHovered) {
                m_scrollToBottomButtonHovered = true;
                updateScrollToBottomButtonStyle();
            }
            showHoverActionPopup(tr("Scroll to bottom"),
                                 m_scrollToBottomButton,
                                 m_scrollToBottomButton->mapToGlobal(
                                     m_scrollToBottomButton->rect().center()));
        } else if (event->type() == QEvent::MouseMove) {
            QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);
            showHoverActionPopup(tr("Scroll to bottom"),
                                 m_scrollToBottomButton,
                                 mouseEvent->globalPosition().toPoint());
        } else if (event->type() == QEvent::HoverMove) {
            showHoverActionPopup(tr("Scroll to bottom"),
                                 m_scrollToBottomButton,
                                 m_scrollToBottomButton->mapToGlobal(
                                     static_cast<QHoverEvent*>(event)->position().toPoint()));
        } else if (event->type() == QEvent::Leave || event->type() == QEvent::HoverLeave) {
            if (m_scrollToBottomButtonHovered) {
                m_scrollToBottomButtonHovered = false;
                updateScrollToBottomButtonStyle();
            }
            hideHoverActionPopup();
        } else if (event->type() == QEvent::Hide
                   || event->type() == QEvent::MouseButtonPress
                   || event->type() == QEvent::Wheel) {
            hideHoverActionPopup();
        }
    }

    return QPlainTextEdit::eventFilter(watched, event);
}

void ResultDisplay::setHoverHighlightEnabled(bool enabled)
{
    if (m_hoverHighlightEnabled == enabled)
        return;

    m_hoverHighlightEnabled = enabled;
    if (!m_hoverHighlightEnabled)
        m_hoveredHistoryIndex = -1;
    updateHoverHighlightSelection();
}

void ResultDisplay::setBottomAligned(bool enabled)
{
    if (m_bottomAligned == enabled)
        return;

    m_bottomAligned = enabled;
    updateViewportMargins();
}

void ResultDisplay::setInlineResults(bool enabled)
{
    if (m_inlineResults == enabled)
        return;

    m_inlineResults = enabled;
    rebuildHistoryKeepingView();
}

void ResultDisplay::setCommentsAbove(bool enabled)
{
    if (m_commentsAbove == enabled)
        return;

    m_commentsAbove = enabled;
    rebuildHistoryKeepingView();
}

void ResultDisplay::rerenderHistory()
{
    // A text selection stays on the same calculations: each end is kept as a
    // history index and an offset into that calculation's text.
    struct SelectionEnd {
        int historyIndex = -1;
        int offset = 0;
    };
    const auto endAt = [this](int position) {
        SelectionEnd end;
        ensureHistoryBlockIndexCache();
        const int block = document()->findBlock(position).blockNumber();
        if (block < 0 || block >= m_blockToHistoryIndex.size())
            return end;
        int startBlock = -1;
        int endBlock = -1;
        const int historyIndex = m_blockToHistoryIndex.at(block);
        if (historyIndex < 0 || !blockRangeForHistoryIndex(historyIndex, startBlock, endBlock))
            return end;
        end.historyIndex = historyIndex;
        end.offset = position - document()->findBlockByNumber(startBlock).position();
        return end;
    };
    const auto positionOf = [this](const SelectionEnd& end) {
        int startBlock = -1;
        int endBlock = -1;
        if (end.historyIndex < 0 || !blockRangeForHistoryIndex(end.historyIndex, startBlock, endBlock))
            return -1;
        const int start = document()->findBlockByNumber(startBlock).position();
        const QTextBlock last = document()->findBlockByNumber(endBlock);
        return qMin(start + end.offset, last.position() + last.length() - 1);
    };

    const QTextCursor cursor = textCursor();
    const bool hadSelection = cursor.hasSelection();
    const SelectionEnd anchor = hadSelection ? endAt(cursor.anchor()) : SelectionEnd();
    const SelectionEnd focus = hadSelection ? endAt(cursor.position()) : SelectionEnd();

    rebuildHistoryKeepingView();

    if (!hadSelection)
        return;
    ensureHistoryBlockIndexCache();
    const int anchorPosition = positionOf(anchor);
    const int focusPosition = positionOf(focus);
    if (anchorPosition < 0 || focusPosition < 0)
        return;
    QTextCursor restored(document());
    restored.setPosition(anchorPosition);
    restored.setPosition(focusPosition, QTextCursor::KeepAnchor);
    // Restoring the selection must not move the view the rebuild kept.
    const int scrollValue = verticalScrollBar()->value();
    setTextCursor(restored);
    verticalScrollBar()->setValue(scrollValue);
}

void ResultDisplay::rebuildHistoryKeepingView()
{
    if (displaySession(this) == nullptr)
        return;

    // Keep the calculation at the top of the view, or the latest one when the
    // view shows the end of the history.
    QScrollBar* bar = verticalScrollBar();
    const bool showsEnd = bar->value() >= bar->maximum();
    ensureHistoryBlockIndexCache();
    const int topBlock = firstVisibleBlock().blockNumber();
    const int topHistoryIndex = topBlock >= 0 && topBlock < m_blockToHistoryIndex.size()
        ? m_blockToHistoryIndex.at(topBlock) : -1;

    clear();
    refresh();

    int startBlock = -1;
    int endBlock = -1;
    if (showsEnd)
        bar->setValue(bar->maximum());
    else if (blockRangeForHistoryIndex(topHistoryIndex, startBlock, endBlock))
        bar->setValue(document()->findBlockByNumber(startBlock).firstLineNumber());
    updateScrollToBottomButtonVisibility();
}

QString ResultDisplay::selectedTextByLine() const
{
    const QTextCursor cursor = textCursor();
    QString text = cursor.selectedText();
    if (!m_inlineResults || text.isEmpty())
        return text;

    const int start = cursor.selectionStart();
    const int end = cursor.selectionEnd();
    for (QTextBlock block = document()->findBlock(start); block.isValid() && block.position() < end;
         block = block.next()) {
        const auto* data = dynamic_cast<const SyntaxHighlightBlockData*>(block.userData());
        if (data == nullptr)
            continue;
        // Each part after the first follows one space.
        for (int i = 1; i < data->segments.size(); ++i) {
            const int separator = block.position() + data->segments.at(i).start - 1;
            if (separator >= start && separator < end)
                text[separator - start] = QChar::ParagraphSeparator;
        }
    }
    return text;
}

void ResultDisplay::setEditingHistoryIndex(int index)
{
    if (m_editingHistoryIndex == index)
        return;

    const int previousEditingHistoryIndex = m_editingHistoryIndex;
    m_editingHistoryIndex = index;

    if (m_editingHistoryIndex >= 0 && m_hoveredHistoryIndex >= 0) {
        const int previousHoveredHistoryIndex = m_hoveredHistoryIndex;
        m_hoveredHistoryIndex = -1;
        updateHoverHighlightSelection();
        viewport()->update(hoverActionRectForHistoryIndex(previousHoveredHistoryIndex));
    }
    if (m_editingHistoryIndex >= 0)
        viewport()->unsetCursor();

    updateHoverHighlightSelection();

    if (previousEditingHistoryIndex >= 0)
        viewport()->update(viewport()->rect());
    if (m_editingHistoryIndex >= 0)
        viewport()->update(viewport()->rect());
}

void ResultDisplay::setLoadedSessionCount(int count)
{
    const int normalizedCount = qMax(1, count);
    if (m_loadedSessionCount == normalizedCount)
        return;

    m_loadedSessionCount = normalizedCount;
    viewport()->update();
}

void ResultDisplay::setCloseSessionEnabled(bool enabled)
{
    if (m_closeSessionEnabled == enabled)
        return;

    m_closeSessionEnabled = enabled;
    viewport()->update();
}

void ResultDisplay::setSession(const Session* session, bool renderHistory)
{
    if (m_session == session)
        return;

    m_session = session;
    m_highlighter->setEvaluator(m_session ? m_session->evaluator() : nullptr);
    clear();
    if (renderHistory)
        refresh();
    viewport()->update();
}

void ResultDisplay::append(const QString& expression, Quantity& value,
                           const QString& interpretedExpression)
{
    ++m_count;
    const Evaluator* evaluator = m_session ? m_session->evaluator() : nullptr;

    QStringList lines({ formattedExpressionForDisplay(expression, interpretedExpression, evaluator) });
    QString simplifiedLine;
    if (!value.isNan()) {
        const Settings* settings = Settings::instance();
        EvaluationContext ctx;
        ctx.main.fmt = settings->resultFormat;
        ctx.main.prec = settings->resultPrecision;
        ctx.main.cplx = settings->resultComplexForm;
        ctx.complexOn = settings->complexNumbers;
        ctx.unit = settings->imaginaryUnit;
        ctx.angle = settings->angleUnit;
        ctx.unitExp = settings->unitNegativeExponentStyle;
        ctx.round = settings->resultRoundingMode;
        const HistoryEntry entry(expression, value, interpretedExpression, ctx);
        const QStringList resultLines = formatResultLines(entry, evaluator);
        const QStringList renderedLines = QStringList({ formattedExpressionForDisplay(entry, evaluator) }) + resultLines;
        simplifiedLine = simplifiedExpressionLineForDisplay(entry, evaluator, renderedLines);
        lines.append(resultLines);
    }
    appendHistoryLines(lines, simplifiedLine);
    markHistoryBlockIndexCacheDirty();
}

void ResultDisplay::appendHistoryLines(const QStringList& lines, const QString& simplifiedLine)
{
    const QVector<HistoryDisplayLine> displayLines =
        historyDisplayLines(lines, simplifiedLine, m_inlineResults, m_commentsAbove);
    for (const HistoryDisplayLine& line : displayLines) {
        appendPlainText(line.text);
        setHistoryLineData(document()->lastBlock(), line, m_highlighter);
    }
    appendPlainText(QLatin1String(""));
}

int ResultDisplay::count() const
{
    return m_count;
}

QPair<int, int> ResultDisplay::viewportTopAnchor() const
{
    const QTextBlock block = firstVisibleBlock();
    if (!block.isValid())
        return qMakePair(-1, 0);

    const QRectF blockRect = blockBoundingGeometry(block).translated(contentOffset());
    const int offsetInBlock = qMax(0, qRound(-blockRect.top()));
    return qMakePair(block.blockNumber(), offsetInBlock);
}

void ResultDisplay::restoreViewportTopAnchor(const QPair<int, int>& anchor)
{
    if (anchor.first < 0 || document()->blockCount() <= 0)
        return;

    const int blockNumber = qBound(0, anchor.first, document()->blockCount() - 1);
    const QTextBlock block = document()->findBlockByNumber(blockNumber);
    if (!block.isValid())
        return;

    QScrollBar* bar = verticalScrollBar();
    const int targetValue = qRound(blockBoundingGeometry(block).top()) + anchor.second;
    bar->setValue(qBound(bar->minimum(), targetValue, bar->maximum()));
}

void ResultDisplay::restoreScrollValue(int value)
{
    QScrollBar* bar = verticalScrollBar();
    const int targetValue = value == std::numeric_limits<int>::max()
        ? bar->maximum()
        : qBound(bar->minimum(), value, bar->maximum());
    bar->setValue(targetValue);
    updateScrollToBottomButtonVisibility();
}

QString ResultDisplay::exportHtml() const
{
    QString str;
    m_highlighter->asHtml(str);
    return str;
}

QStringList ResultDisplay::historyLinesForExport(const HistoryEntry& entry) const
{
    return renderedHistoryLinesForDisplay(entry, m_session->evaluator());
}

ResultDisplay::SessionExportEntry ResultDisplay::sessionExportEntry(const HistoryEntry& entry,
                                                                  bool includeComments) const
{
    const QString source = entry.expr();
    SessionExportEntry result;
    result.lines = Evaluator::isCommentOnlyExpression(source)
        ? QStringList{source} : historyLinesForExport(entry);
    if (includeComments) {
        for (qsizetype index = 0; index < result.lines.size(); ++index) {
            QString comment = index == 0 ? MathPreview::commentText(source) : QString();
            if (comment.isEmpty())
                comment = MathPreview::commentText(result.lines.at(index));
            if (!comment.isEmpty())
                result.comments.append(std::move(comment));
        }
    }
    return result;
}

void ResultDisplay::rehighlight()
{
    StartupDiagnostics::AppearanceScope timing("Refresh result highlighting and appearance", this);
    if (StartupDiagnostics::isRecording()) {
        StartupDiagnostics::observeHighlightInputs(timing, this,
            StartupDiagnostics::configuredThemeInputs(), {m_themeSurfaceColor},
            m_session ? m_session->evaluator() : Evaluator::instance());
    }
    m_highlighter->update();
    const QColor backgroundColor = themeSurfaceBackground();
    QPalette palette = this->palette();
    palette.setColor(QPalette::Active, QPalette::Base, backgroundColor);
    palette.setColor(QPalette::Inactive, QPalette::Base, backgroundColor);
    palette.setColor(QPalette::Disabled, QPalette::Base, backgroundColor);
    palette.setColor(QPalette::Active, QPalette::Window, backgroundColor);
    palette.setColor(QPalette::Inactive, QPalette::Window, backgroundColor);
    palette.setColor(QPalette::Disabled, QPalette::Window, backgroundColor);
    StartupDiagnostics::setAppearancePalette(this, palette);
    setAutoFillBackground(true);
    setAttribute(Qt::WA_StyledBackground, true);

    QPalette viewportPalette = viewport()->palette();
    viewportPalette.setColor(QPalette::Active, QPalette::Base, backgroundColor);
    viewportPalette.setColor(QPalette::Inactive, QPalette::Base, backgroundColor);
    viewportPalette.setColor(QPalette::Disabled, QPalette::Base, backgroundColor);
    viewportPalette.setColor(QPalette::Active, QPalette::Window, backgroundColor);
    viewportPalette.setColor(QPalette::Inactive, QPalette::Window, backgroundColor);
    viewportPalette.setColor(QPalette::Disabled, QPalette::Window, backgroundColor);
    StartupDiagnostics::setAppearancePalette(viewport(), viewportPalette);
    viewport()->setAutoFillBackground(true);
    viewport()->setAttribute(Qt::WA_StyledBackground, true);

    updateSurfaceStyleSheet();
    updateScrollBarStyleSheet();
}

void ResultDisplay::applyEditorDisplayStyle()
{
    updateViewportMargins();
}

void ResultDisplay::updateViewportMargins()
{
    const int inset = Settings::instance()->editorDisplayStyle == Settings::EditorDisplayClassic
        ? UiConfig::ClassicTextInset
        : kResultDisplayHorizontalPadding;
    const int padding = qMax(0, inset - qRound(document()->documentMargin()));
    const QMargins margins(padding, bottomAlignmentOffset(), padding, 0);
    if (viewportMargins() == margins)
        return;

    setViewportMargins(margins);
    repositionScrollToBottomButton();
}

void ResultDisplay::updateBottomAlignment()
{
    if (m_bottomAligned || viewportMargins().top() > 0)
        updateViewportMargins();
}

int ResultDisplay::bottomAlignmentOffset() const
{
    if (!m_bottomAligned)
        return 0;

    // Move the viewport down by the space the history leaves free, so that
    // the latest result sits just above the editor. QPlainTextEdit shows every
    // line without scrolling only when the lines, the top document margin and
    // one more pixel fit, so measure the same way.
    const int availableHeight = viewport()->height() + viewportMargins().top();
    qreal contentHeight = document()->documentMargin() + 1;
    for (QTextBlock block = document()->firstBlock(); block.isValid(); block = block.next()) {
        contentHeight += blockBoundingRect(block).height();
        if (contentHeight >= availableHeight)
            return 0;
    }
    return qMax(0, availableHeight - qCeil(contentHeight));
}

bool ResultDisplay::isInBottomAlignmentOffset(const QPoint& pos) const
{
    return viewportMargins().top() > 0 && pos.y() < viewport()->geometry().top();
}

void ResultDisplay::setThemeSurfaceColor(const QColor& color)
{
    m_themeSurfaceColor = color;
    updateSurfaceStyleSheet();
    updateScrollToBottomButtonStyle();
    updateScrollBarStyleSheet();
}

void ResultDisplay::setThemeToolTipColors(const QColor& background,
                                          const QColor& foreground,
                                          const QColor& outline,
                                          int cornerRadius)
{
    m_toolTipBackgroundColor = background;
    m_toolTipForegroundColor = foreground;
    m_toolTipOutlineColor = outline;
    m_toolTipCornerRadius = qMax(0, cornerRadius);
    applyHoverActionPopupTheme();
}

void ResultDisplay::updateSurfaceStyleSheet()
{
    const QString background = themeSurfaceBackground().name();
    StartupDiagnostics::setAppearanceStyleSheet(this, QStringLiteral("QPlainTextEdit { background-color: %1; }")
                      .arg(background));
    StartupDiagnostics::setAppearanceStyleSheet(viewport(), QStringLiteral("QWidget { background-color: %1; }")
                                  .arg(background));
}

void ResultDisplay::setThemeInteractionColors(const QColor& hoverBackground,
                                              const QColor& primaryColor,
                                              const QColor& menuBackground,
                                              const QColor& menuForeground,
                                              const QColor& menuHoverBackground,
                                              const QColor& menuHoverForeground)
{
    m_hoverHighlightColor = hoverBackground;
    m_primaryColor = primaryColor;
    m_contextMenuBackgroundColor = menuBackground;
    m_contextMenuForegroundColor = menuForeground;
    m_contextMenuHoverBackgroundColor = menuHoverBackground;
    m_contextMenuHoverForegroundColor = menuHoverForeground;
    updateHoverHighlightSelection();
}

void ResultDisplay::clear()
{
    m_count = 0;
    m_firstDisplayedHistoryIndex = 0;
    setPlainText(QLatin1String(""));
    markHistoryBlockIndexCacheDirty();
    clearHoverFeedback();
    updateScrollToBottomButtonVisibility();
}

void ResultDisplay::clearHoverFeedback()
{
    const int previousHoveredHistoryIndex = m_hoveredHistoryIndex;
    m_hoveredHistoryIndex = -1;
    setHoveredActionBadge(NoActionBadge);
    setHoverActionToolTip(QString());
    updateHoverHighlightSelection();
    if (previousHoveredHistoryIndex >= 0)
        viewport()->update(hoverActionRectForHistoryIndex(previousHoveredHistoryIndex));
}

QRect ResultDisplay::actionBadgeRect(HoveredActionBadge badge) const
{
    if (badge == CancelActionBadge)
        return cancelGlyphBadgeRectForEditingIndex();
    if (m_hoveredHistoryIndex < 0)
        return QRect();

    switch (badge) {
    case CopyActionBadge:
        return copyGlyphBadgeRectForHistoryIndex(m_hoveredHistoryIndex);
    case EditActionBadge:
        return editGlyphBadgeRectForHistoryIndex(m_hoveredHistoryIndex);
    case SettingsActionBadge:
        return settingsGlyphBadgeRectForHistoryIndex(m_hoveredHistoryIndex);
    case RemoveActionBadge:
        return removeGlyphBadgeRectForHistoryIndex(m_hoveredHistoryIndex);
    default:
        return QRect();
    }
}

ResultDisplay::HoveredActionBadge ResultDisplay::actionBadgeAtPosition(int historyIndex, const QPoint& pos) const
{
    if (historyIndex < 0)
        return NoActionBadge;
    if (copyGlyphBadgeRectForHistoryIndex(historyIndex).contains(pos))
        return CopyActionBadge;
    if (editGlyphBadgeRectForHistoryIndex(historyIndex).contains(pos))
        return EditActionBadge;
    if (settingsGlyphBadgeRectForHistoryIndex(historyIndex).contains(pos))
        return SettingsActionBadge;
    if (removeGlyphBadgeRectForHistoryIndex(historyIndex).contains(pos))
        return RemoveActionBadge;
    return NoActionBadge;
}

int ResultDisplay::historyIndexForActionBadgeAtPosition(const QPoint& pos) const
{
    ensureHistoryBlockIndexCache();
    const int historyCount = m_firstDisplayedHistoryIndex + m_historyBlockRanges.size();
    for (int historyIndex = m_firstDisplayedHistoryIndex; historyIndex < historyCount; ++historyIndex) {
        if (actionBadgeAtPosition(historyIndex, pos) != NoActionBadge)
            return historyIndex;
    }
    return -1;
}

void ResultDisplay::setHoveredActionBadge(HoveredActionBadge badge)
{
    if (m_hoveredActionBadge == badge)
        return;

    const QRect previousRect = actionBadgeRect(m_hoveredActionBadge);
    m_hoveredActionBadge = badge;
    const QRect currentRect = actionBadgeRect(m_hoveredActionBadge);
    if (previousRect.isValid())
        viewport()->update(previousRect.adjusted(-1, -1, 1, 1));
    if (currentRect.isValid())
        viewport()->update(currentRect.adjusted(-1, -1, 1, 1));
}

void ResultDisplay::setHoverActionToolTip(const QString& text)
{
    if (text.isEmpty())
        hideHoverActionPopup();
    else
        showHoverActionPopup(text);
}

void ResultDisplay::applyHoverActionPopupTheme()
{
    ToolTipStyleUtils::applyPopupTheme(
        m_hoverActionPopup,
        m_hoverActionPopupLabel,
        this,
        {m_toolTipBackgroundColor,
         m_toolTipForegroundColor,
         m_toolTipOutlineColor,
         m_toolTipCornerRadius});
}

void ResultDisplay::ensureHoverActionPopup()
{
    if (m_hoverActionPopup != nullptr)
        return;

    m_hoverActionPopup = ToolTipStyleUtils::createPopup(this,
                                                        QStringLiteral("resultActionPopup"),
                                                        QStringLiteral("resultActionPopupLabel"),
                                                        Qt::RichText,
                                                        &m_hoverActionPopupLabel,
                                                        true);
    applyHoverActionPopupTheme();
}

void ResultDisplay::hideHoverActionPopup()
{
    if (m_hoverActionPopup != nullptr)
        m_hoverActionPopup->hide();
}

void ResultDisplay::showHoverActionPopup(const QString& text)
{
    showHoverActionPopup(text, viewport(), QCursor::pos());
}

void ResultDisplay::showHoverActionPopup(const QString& text, QWidget* anchor, const QPoint& globalPos)
{
    ensureHoverActionPopup();
    ToolTipStyleUtils::showPopup(m_hoverActionPopup,
                                 m_hoverActionPopupLabel,
                                 text,
                                 anchor,
                                 globalPos,
                                 m_toolTipCornerRadius);
}

void ResultDisplay::updateHoverActionPopupMask()
{
    if (m_hoverActionPopup == nullptr)
        return;

    ToolTipStyleUtils::applyRoundedPopupMask(m_hoverActionPopup, m_toolTipCornerRadius);
}

QColor ResultDisplay::hoverActionBadgeFillColor() const
{
    const QColor hoverColor = m_hoverHighlightColor.isValid()
        ? m_hoverHighlightColor
        : hoverColorForBackground(themeSurfaceBackground());
    return aaForegroundForBackground(hoverColor, 7.0);
}

QColor ResultDisplay::hoverActionIconColor(HoveredActionBadge badge) const
{
    if (badge == m_hoveredActionBadge && m_primaryColor.isValid())
        return m_primaryColor;
    return m_hoverHighlightColor.isValid()
        ? m_hoverHighlightColor
        : hoverColorForBackground(themeSurfaceBackground());
}


void ResultDisplay::refresh()
{
    StartupDiagnostics::AppearanceScope timing("Render session history", this);
    const Session* session = displaySession(this);
    if (session == nullptr) {
        clear();
        return;
    }
    const int historyCount = session->historySize();
    const int previousScrollValue = verticalScrollBar()->value();
    const bool keepBottomInView = m_bottomAligned
        && previousScrollValue >= verticalScrollBar()->maximum();
    const int firstDisplayedHistoryIndex = firstDisplayedHistoryIndexForCount(historyCount, session);

    const auto appendRenderedHistoryEntry = [this, session](int historyIndex) {
        const HistoryEntry& lastEntry = session->historyEntryAtRef(historyIndex);
        const Evaluator* evaluator = session->evaluator();
        const QStringList renderedLines = renderedHistoryLinesForDisplay(lastEntry, evaluator);
        appendHistoryLines(renderedLines,
                           simplifiedExpressionLineForDisplay(lastEntry, evaluator, renderedLines));
    };

    // Fast path for the common "new evaluation added one history entry" case.
    if (historyCount == m_count + 1
        && historyCount > 0
        && firstDisplayedHistoryIndex == m_firstDisplayedHistoryIndex) {
        clearHoverFeedback();
        appendRenderedHistoryEntry(historyCount - 1);
        m_count = historyCount;
        m_firstDisplayedHistoryIndex = firstDisplayedHistoryIndex;
        markHistoryBlockIndexCacheDirty();
        updateHoverHighlightSelection();
        updateScrollToBottomButtonVisibility();
        return;
    }

    const auto secondDisplayedHistoryBlock = [this]() {
        QTextBlock block = document()->firstBlock();
        while (block.isValid()) {
            if (block.text().isEmpty())
                return block.next();
            block = block.next();
        }
        return QTextBlock();
    };

    const auto removeFirstDisplayedHistoryEntry = [this, &secondDisplayedHistoryBlock]() {
        QTextBlock firstBlock = document()->firstBlock();
        if (!firstBlock.isValid())
            return false;

        QTextBlock nextEntryBlock = secondDisplayedHistoryBlock();
        QTextCursor cursor(document());
        cursor.setPosition(firstBlock.position());
        if (nextEntryBlock.isValid())
            cursor.setPosition(nextEntryBlock.position(), QTextCursor::KeepAnchor);
        else
            cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
        return true;
    };

    const bool appendedPastRenderedWindow =
        historyCount == m_count + 1
        && firstDisplayedHistoryIndex == m_firstDisplayedHistoryIndex + 1;
    const bool historyLimitReplacedOldestEntry =
        historyCount == m_count
        && historyCount > 0
        && firstDisplayedHistoryIndex == m_firstDisplayedHistoryIndex;

    if (appendedPastRenderedWindow || historyLimitReplacedOldestEntry) {
        const bool singleRenderedEntry = document()->firstBlock().isValid()
            && !secondDisplayedHistoryBlock().isValid();
        const HistoryEntry& firstEntry = session->historyEntryAtRef(firstDisplayedHistoryIndex);
        const QString expectedFirstLine = historyDisplayLines(
            renderedHistoryLinesForDisplay(firstEntry, session->evaluator()), QString(),
            m_inlineResults, m_commentsAbove).value(0).text;
        const QString currentFirstLine = document()->firstBlock().isValid()
            ? document()->firstBlock().text()
            : QString();
        const QTextBlock secondBlock = secondDisplayedHistoryBlock();
        const bool canRollRenderedWindow =
            currentFirstLine != expectedFirstLine
            && (singleRenderedEntry || (secondBlock.isValid() && secondBlock.text() == expectedFirstLine));

        if (canRollRenderedWindow) {
            clearHoverFeedback();
            removeFirstDisplayedHistoryEntry();
            appendRenderedHistoryEntry(historyCount - 1);
            m_count = historyCount;
            m_firstDisplayedHistoryIndex = firstDisplayedHistoryIndex;
            markHistoryBlockIndexCacheDirty();
            updateHoverHighlightSelection();
            updateScrollToBottomButtonVisibility();
            return;
        }
    }

    clearHoverFeedback();
    m_count = historyCount;
    m_firstDisplayedHistoryIndex = firstDisplayedHistoryIndex;

    StartupDiagnostics::Scope phaseTiming("Prepare history display text");
    QStringList allLines;
    QVector<QStringList> renderedEntries;
    renderedEntries.reserve(m_count - m_firstDisplayedHistoryIndex);
    allLines.reserve(qMax(1, (m_count - m_firstDisplayedHistoryIndex) * 3));
    for (int i = m_firstDisplayedHistoryIndex; i < m_count; ++i) {
        const HistoryEntry& historyEntry = session->historyEntryAtRef(i);
        renderedEntries.append(renderedHistoryLinesForDisplay(historyEntry, session->evaluator()));
        allLines.append(historyDisplayTexts(historyDisplayLines(
            renderedEntries.constLast(), QString(), m_inlineResults, m_commentsAbove)));
        allLines.append(QLatin1String(""));
    }

    phaseTiming.next("Install history text document");
    // Stacked lines are highlighted as the text goes in, and only the few
    // simplified result lines again. Highlighting the whole
    // text again later costs a second layout pass. Every inline row has
    // parts, so inline rows are highlighted once, after the parts are known.
    m_highlighter->setPaused(m_inlineResults);
    setPlainText(allLines.join(QLatin1String("\n")));
    m_highlighter->setPaused(false);
    phaseTiming.next("Identify history line parts");
    markHistoryLineBlocks(renderedEntries, !m_inlineResults);
    if (m_inlineResults) {
        phaseTiming.next("Highlight inline history rows");
        m_highlighter->rehighlight();
    }
    phaseTiming.next("Restore history scroll and controls");
    verticalScrollBar()->setValue(keepBottomInView
        ? verticalScrollBar()->maximum() : previousScrollValue);

    markHistoryBlockIndexCacheDirty();
    updateHoverHighlightSelection();
    updateScrollToBottomButtonVisibility();
}

void ResultDisplay::refreshLastHistoryEntry()
{
    const Session* session = displaySession(this);
    if (session == nullptr) {
        clear();
        return;
    }
    const int historyCount = session->historySize();
    const int firstDisplayedHistoryIndex = firstDisplayedHistoryIndexForCount(historyCount, session);
    if (historyCount == 0) {
        clear();
        return;
    }

    if (m_count != historyCount
        || m_firstDisplayedHistoryIndex != firstDisplayedHistoryIndex
        || blockCount() <= 0) {
        refresh();
        return;
    }

    QTextBlock endBlock = document()->lastBlock();
    while (endBlock.isValid() && endBlock.text().isEmpty() && endBlock.previous().isValid())
        endBlock = endBlock.previous();

    if (!endBlock.isValid()) {
        refresh();
        return;
    }

    QTextBlock startBlock = endBlock;
    while (startBlock.previous().isValid() && !startBlock.previous().text().isEmpty())
        startBlock = startBlock.previous();

    const HistoryEntry& lastEntry = session->historyEntryAtRef(historyCount - 1);
    QStringList updatedLines = historyDisplayTexts(historyDisplayLines(
        renderedHistoryLinesForDisplay(lastEntry, session->evaluator()), QString(),
        m_inlineResults, m_commentsAbove));
    updatedLines.append(QLatin1String(""));

    clearHoverFeedback();

    QTextCursor cursor(document());
    cursor.setPosition(startBlock.position());
    cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
    cursor.insertText(updatedLines.join(QLatin1String("\n")));
    markHistoryLineBlocks();
    markHistoryBlockIndexCacheDirty();
    updateHoverHighlightSelection();
    updateScrollToBottomButtonVisibility();
}

void ResultDisplay::scrollLines(int numberOfLines)
{
    QScrollBar* bar = verticalScrollBar();
    bar->setValue(bar->value() + numberOfLines);
}

void ResultDisplay::scrollLineUp()
{
    if (m_scrollDirection != 0) {
        stopActiveScrollingAnimation();
        return;
    }

    scrollLines(-1);
}

void ResultDisplay::scrollLineDown()
{
    if (m_scrollDirection != 0) {
        stopActiveScrollingAnimation();
        return;
    }

    scrollLines(1);
}

void ResultDisplay::scrollToDirection(int direction)
{
    m_scrolledLines = 0;
    bool mustStartTimer = (m_scrollDirection == 0);
    m_scrollDirection = direction;
    if (mustStartTimer)
        m_scrollTimer.start(16, this);
}

void ResultDisplay::scrollPageUp()
{
    if (verticalScrollBar()->value() == 0)
        return;

    m_isScrollingPageOnly = true;
    scrollToDirection(-1);
}

void ResultDisplay::scrollPageDown()
{
    if (verticalScrollBar()->value() == verticalScrollBar()->maximum())
        return;

    m_isScrollingPageOnly = true;
    scrollToDirection(1);
}

void ResultDisplay::scrollToTop()
{
    if (verticalScrollBar()->value() == 0)
        return;

    m_isScrollingPageOnly = false;
    scrollToDirection(-1);
}


void ResultDisplay::scrollToBottom()
{
    if (verticalScrollBar()->value() == verticalScrollBar()->maximum())
        return;

    m_isScrollingPageOnly = false;
    scrollToDirection(1);
}

void ResultDisplay::increaseFontPointSize()
{
    QFont newFont = font();
    const int newSize = newFont.pointSize() + 1;
    if (newSize > 96)
        return;
    newFont.setPointSize(newSize);
    setFont(newFont);
}

void ResultDisplay::decreaseFontPointSize()
{
    QFont newFont = font();
    const int newSize = newFont.pointSize() - 1;
    if (newSize < 8)
        return;
    newFont.setPointSize(newSize);
    setFont(newFont);
}

void ResultDisplay::mouseDoubleClickEvent(QMouseEvent* event)
{
    QTextCursor cursor = textCursor();
    // Select the clicked line, or the clicked part of an inline calculation.
    const QTextBlock clickedBlock = cursor.block();
    const std::optional<RowSegment> part = inlineRowSegmentAt(clickedBlock, cursor.positionInBlock());
    if (part) {
        cursor.setPosition(clickedBlock.position() + part->start);
        cursor.setPosition(clickedBlock.position() + part->start + part->length, QTextCursor::KeepAnchor);
    } else {
        cursor.movePosition(QTextCursor::StartOfBlock);
        cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    }
    setTextCursor(cursor);
    const int selectedHistoryIndex = historyIndexAtPosition(event->pos());
    const Session* selectedSession = displaySession(this);
    int expressionBlock = -1;
    int lastBlock = -1;
    const bool expressionPartClicked = part
        && (part->kind == RowSegment::Expression || part->kind == RowSegment::Comment);
    if (selectedSession != nullptr && selectedHistoryIndex >= 0
        && selectedHistoryIndex < selectedSession->historySize()
        && blockRangeForHistoryIndex(selectedHistoryIndex, expressionBlock, lastBlock)
        && (part ? expressionPartClicked : cursor.blockNumber() == expressionBlock)) {
        // Reuse the source expression, including any literal comment text.
        emit expressionSelected(selectedSession->historyEntryAtRef(selectedHistoryIndex).expr());
        return;
    }
    QString text = cursor.selectedText();
    const QString resultMarker = ResultLineFormatUtils::resultLinePrefix(
        text.startsWith(MathDsl::Approximate) ? MathDsl::Approximate : MathDsl::Equals);
    if (text.startsWith(resultMarker)) {
        // Display lines strip unit brackets for readability, but editor input
        // requires canonical expression syntax ("value[unit]") with QuantSp.
        // For result lines (all blocks after the expression block in the same
        // history entry), rehydrate from the underlying Quantity instead of
        // copying the visually simplified text.
        const int historyIndex = historyIndexAtPosition(event->pos());
        if (historyIndex >= 0) {
            int startBlock = -1;
            int endBlock = -1;
            if (blockRangeForHistoryIndex(historyIndex, startBlock, endBlock)
                && (part ? !expressionPartClicked : cursor.blockNumber() > startBlock))
            {
                const Session* session = displaySession(this);
                if (session != nullptr && historyIndex < session->historySize()) {
                    const Quantity value = session->historyEntryAtRef(historyIndex).result();
                    if (!value.isNan()) {
                        QString clipboardText = formatResultForClipboard(value);
                        const QString displayedResultLine = text.mid(resultMarker.size());
                        if (!clipboardText.contains(MathDsl::UnitStart)
                            && !clipboardText.endsWith(MathDsl::Deg)
                            && !clipboardText.endsWith(UnicodeChars::Prime)
                            && !clipboardText.endsWith(UnicodeChars::DoublePrime)) {
                            if (displayedResultLine.endsWith(MathDsl::Deg))
                                clipboardText += MathDsl::Deg;
                            else if (displayedResultLine.endsWith(UnicodeChars::Prime))
                                clipboardText += UnicodeChars::Prime;
                            else if (displayedResultLine.endsWith(UnicodeChars::DoublePrime))
                                clipboardText += UnicodeChars::DoublePrime;
                        }
                        emit expressionSelected(clipboardText);
                        return;
                    }
                }
            }
        }
        text.remove(0, resultMarker.size());
    }
    emit expressionSelected(text);
}

void ResultDisplay::mousePressEvent(QMouseEvent* event)
{
    emit clicked();

    if (m_editingHistoryIndex >= 0) {
        const QRect cancelRect = cancelGlyphBadgeRectForEditingIndex();
        if (event->button() == Qt::LeftButton && cancelRect.isValid() && cancelRect.contains(event->pos())) {
            emit cancelHistoryEditRequested();
            event->accept();
            return;
        }
        QPlainTextEdit::mousePressEvent(event);
        return;
    }

    if (event->button() == Qt::LeftButton && m_hoverHighlightEnabled) {
        const int actionHistoryIndex = m_hoveredHistoryIndex >= 0
            && actionBadgeAtPosition(m_hoveredHistoryIndex, event->pos()) != NoActionBadge
                ? m_hoveredHistoryIndex
                : historyIndexForActionBadgeAtPosition(event->pos());
        const HoveredActionBadge actionBadge = actionBadgeAtPosition(actionHistoryIndex, event->pos());

        if (actionBadge == CopyActionBadge) {
            const Session* session = displaySession(this);
            if (session != nullptr && actionHistoryIndex >= 0 && actionHistoryIndex < session->historySize()) {
                const Quantity value = session->historyEntryAtRef(actionHistoryIndex).result();
                if (!value.isNan())
                    QApplication::clipboard()->setText(formatResultForClipboard(value), QClipboard::Clipboard);
            }
            event->accept();
            return;
        }

        if (actionBadge == EditActionBadge) {
            emit editHistoryEntryRequested(actionHistoryIndex);
            event->accept();
            return;
        }

        if (actionBadge == SettingsActionBadge) {
            emit editHistoryEntryContextRequested(actionHistoryIndex);
            event->accept();
            return;
        }

        if (actionBadge == RemoveActionBadge) {
            emit removeHistoryEntryRequested(actionHistoryIndex);
            event->accept();
            return;
        }
    }

    QPlainTextEdit::mousePressEvent(event);
}

QMenu* ResultDisplay::createContextMenu(const QPoint& pos)
{
    QMenu* menu = new QMenu(this);
    QMenu* copyMenu = menu->addMenu(tr("Copy"));
    QAction* copySelectionAction = copyMenu->addAction(
        tr("Selection") + QLatin1Char('\t') + QKeySequence(QKeySequence::Copy).toString(QKeySequence::NativeText));
    copySelectionAction->setEnabled(textCursor().hasSelection());
    copyMenu->setEnabled(copySelectionAction->isEnabled());
    connect(copySelectionAction, &QAction::triggered, this, &ResultDisplay::copy);
    QAction* selectAllAction = menu->addAction(QIcon::fromTheme(QStringLiteral("edit-select-all")),
        tr("Select All") + QLatin1Char('\t') + QKeySequence(QKeySequence::SelectAll).toString(QKeySequence::NativeText));
    selectAllAction->setEnabled(!document()->isEmpty());
    connect(selectAllAction, &QAction::triggered, this, &ResultDisplay::selectAll);
    const int historyIndex = historyIndexAtPosition(pos);
    if (historyIndex >= 0) {
        const Session* session = displaySession(this);
        if (session == nullptr)
            return menu;
        copyMenu->setEnabled(true);
        copyMenu->addSeparator();
        QAction* copyExpressionAction = copyMenu->addAction(tr("Expression"));
        connect(copyExpressionAction, &QAction::triggered, this, [session, historyIndex]() {
            if (historyIndex < 0 || historyIndex >= session->historySize())
                return;

            QApplication::clipboard()->setText(session->historyEntryAtRef(historyIndex).expr(), QClipboard::Clipboard);
        });
        QAction* copyResultAction = copyMenu->addAction(tr("Result"));
        const bool canCopyResult = historyIndex >= 0
            && historyIndex < session->historySize()
            && !session->historyEntryAtRef(historyIndex).result().isNan();
        copyResultAction->setEnabled(canCopyResult);
        connect(copyResultAction, &QAction::triggered, this, [session, historyIndex]() {
            if (historyIndex < 0 || historyIndex >= session->historySize())
                return;

            const Quantity value = session->historyEntryAtRef(historyIndex).result();
            if (value.isNan())
                return;

            QApplication::clipboard()->setText(formatResultForClipboard(value), QClipboard::Clipboard);
        });
        QAction* copyCalculationAction = copyMenu->addAction(tr("Calculation"));
        int startBlock = -1;
        int endBlock = -1;
        QString calculationText;
        if (blockRangeForHistoryIndex(historyIndex, startBlock, endBlock)) {
            // Use the displayed lines so saved formatting and simplifications
            // are copied exactly as shown, without the blank separator line.
            QTextCursor calculationCursor(document());
            calculationCursor.setPosition(document()->findBlockByNumber(startBlock).position());
            const QTextBlock lastBlock = document()->findBlockByNumber(endBlock);
            calculationCursor.setPosition(lastBlock.position() + lastBlock.length() - 1,
                                          QTextCursor::KeepAnchor);
            calculationText = QTextDocumentFragment(calculationCursor).toPlainText();
        }
        copyCalculationAction->setEnabled(!calculationText.isEmpty());
        connect(copyCalculationAction, &QAction::triggered, this, [calculationText]() {
            QApplication::clipboard()->setText(calculationText, QClipboard::Clipboard);
        });
        QAction* copySingleLineAction = copyMenu->addAction(tr("Calculation as Single Line"));
        copySingleLineAction->setEnabled(!calculationText.isEmpty());
        connect(copySingleLineAction, &QAction::triggered, this, [calculationText]() {
            QString singleLineText = calculationText;
            singleLineText.replace(QLatin1Char('\n'), QLatin1Char(' '));
            QApplication::clipboard()->setText(singleLineText, QClipboard::Clipboard);
        });
        // Typeset the lines as the session export does, without comments.
        QStringList printedLines;
        if (historyIndex < session->historySize())
            printedLines = historyLinesForExport(session->historyEntryAtRef(historyIndex));
        const bool hasMath = std::any_of(printedLines.cbegin(), printedLines.cend(), [](const QString& line) {
            return !MathPreview::withoutComment(line).isEmpty();
        });
        QAction* copyMathMlAction = copyMenu->addAction(tr("Calculation as MathML"));
        copyMathMlAction->setEnabled(hasMath);
        connect(copyMathMlAction, &QAction::triggered, this, [session, printedLines]() {
            QApplication::clipboard()->setText(MathExport::calculationMathMl(printedLines, *session->evaluator()),
                                               QClipboard::Clipboard);
        });
        QAction* copyLatexAction = copyMenu->addAction(tr("Calculation as LaTeX"));
        copyLatexAction->setEnabled(hasMath);
        connect(copyLatexAction, &QAction::triggered, this, [session, printedLines]() {
            QApplication::clipboard()->setText(MathExport::calculationLatex(printedLines, *session->evaluator()),
                                               QClipboard::Clipboard);
        });
        menu->addSeparator();
        QAction* editAction = menu->addAction(tr("Edit Expression"));
        connect(editAction, &QAction::triggered, this, [this, historyIndex]() {
            emit editHistoryEntryRequested(historyIndex);
        });
        QAction* editSettingsAction = menu->addAction(tr("Change Settings"));
        connect(editSettingsAction, &QAction::triggered, this, [this, historyIndex]() {
            emit editHistoryEntryContextRequested(historyIndex);
        });
        QMenu* removeMenu = menu->addMenu(tr("Remove"));
        QAction* removeAction = removeMenu->addAction(tr("This Calculation"));
        connect(removeAction, &QAction::triggered, this, [this, historyIndex]() {
            emit removeHistoryEntryRequested(historyIndex);
        });
        QAction* removeAboveAction = removeMenu->addAction(tr("All Calculations Above"));
        connect(removeAboveAction, &QAction::triggered, this, [this, historyIndex]() {
            emit removeHistoryEntriesAboveRequested(historyIndex);
        });
        QAction* removeBelowAction = removeMenu->addAction(tr("All Calculations Below"));
        connect(removeBelowAction, &QAction::triggered, this, [this, historyIndex]() {
            emit removeHistoryEntriesBelowRequested(historyIndex);
        });
    }

    menu->addSeparator();
    QAction* newSessionAction = menu->addAction(tr("New Tab"));
    connect(newSessionAction, &QAction::triggered, this, [this]() {
        emit newSessionRequested();
    });
    QAction* privateSessionAction = menu->addAction(tr("New Private Tab"));
    connect(privateSessionAction, &QAction::triggered, this, &ResultDisplay::newPrivateSessionRequested);
    QMenu* sessionMenu = menu->addMenu(tr("Session"));
    QAction* openSessionAction = sessionMenu->addAction(tr("Open..."));
    connect(openSessionAction, &QAction::triggered, this, [this]() {
        emit openSessionRequested();
    });
    QAction* importSessionAction = sessionMenu->addAction(tr("&Import..."));
    connect(importSessionAction, &QAction::triggered, this, [this]() {
        emit importSessionRequested();
    });
    QMenu* exportSessionMenu = sessionMenu->addMenu(tr("&Export"));
    QAction* exportJsonAction = exportSessionMenu->addAction(QStringLiteral("JSON"));
    connect(exportJsonAction, &QAction::triggered, this, [this]() {
        emit exportSessionJsonRequested();
    });
    QAction* exportPlainTextAction = exportSessionMenu->addAction(tr("Plain &text"));
    connect(exportPlainTextAction, &QAction::triggered, this, [this]() {
        emit exportSessionPlainTextRequested();
    });
    QAction* exportHtmlAction = exportSessionMenu->addAction(QStringLiteral("&HTML"));
    connect(exportHtmlAction, &QAction::triggered, this, [this]() {
        emit exportSessionHtmlRequested();
    });
    QMenu* mathMlMenu = exportSessionMenu->addMenu(tr("&MathML"));
    mathMlMenu->addAction(tr("&Print-friendly"), this, [this]() {
        emit exportSessionMathMlRequested(false);
    });
    mathMlMenu->addAction(tr("&Current Theme"), this, [this]() {
        emit exportSessionMathMlRequested(true);
    });
    exportSessionMenu->addAction(QStringLiteral("&LaTeX"), this, &ResultDisplay::exportSessionLatexRequested);
    exportSessionMenu->addAction(QStringLiteral("&PDF"), this, &ResultDisplay::exportSessionPdfRequested);
    sessionMenu->addSeparator();
    QAction* duplicateSessionAction = sessionMenu->addAction(tr("Clone..."));
    connect(duplicateSessionAction, &QAction::triggered, this, [this]() {
        emit duplicateSessionRequested();
    });
    QAction* renameSessionAction = sessionMenu->addAction(tr("Rename..."));
    QAction* convertPrivacyAction = sessionMenu->addAction(m_session && m_session->isPrivate()
        ? tr("Keep") : tr("Make Private..."));
    connect(convertPrivacyAction, &QAction::triggered, this, &ResultDisplay::convertSessionPrivacyRequested);
    connect(renameSessionAction, &QAction::triggered, this, [this]() {
        emit renameSessionRequested();
    });
    sessionMenu->addSeparator();
    QAction* clearSessionAction = sessionMenu->addAction(tr("Clear History"));
    connect(clearSessionAction, &QAction::triggered, this, [this]() {
        emit clearSessionRequested();
    });
    QAction* deleteSessionAction = sessionMenu->addAction(tr("Delete"));
    connect(deleteSessionAction, &QAction::triggered, this, [this]() {
        emit deleteSessionRequested();
    });
    sessionMenu->addSeparator();
    QAction* closeSessionAction = sessionMenu->addAction(tr("Close"));
    connect(closeSessionAction, &QAction::triggered, this, [this]() {
        emit closeSessionRequested();
    });
    menu->addSeparator();
    QMenu* splitMenu = menu->addMenu(tr("Split"));
    QAction* splitLeftAction = splitMenu->addAction(tr("Left"));
    connect(splitLeftAction, &QAction::triggered, this, [this]() {
        emit splitLeftRequested();
    });
    QAction* splitRightAction = splitMenu->addAction(tr("Right"));
    connect(splitRightAction, &QAction::triggered, this, [this]() {
        emit splitRightRequested();
    });
    QAction* splitUpAction = splitMenu->addAction(tr("Up"));
    connect(splitUpAction, &QAction::triggered, this, [this]() {
        emit splitUpRequested();
    });
    QAction* splitDownAction = splitMenu->addAction(tr("Down"));
    connect(splitDownAction, &QAction::triggered, this, [this]() {
        emit splitDownRequested();
    });
    QAction* closePaneAction = menu->addAction(tr("Close Pane"));
    connect(closePaneAction, &QAction::triggered, this, [this]() {
        emit closePaneRequested();
    });

    QMainWindow* mainWindow = qobject_cast<QMainWindow*>(window());
    if (mainWindow != 0 && mainWindow->menuBar() != 0 && !mainWindow->menuBar()->isVisible()) {
        menu->addSeparator();
        QMenu* mainMenu = menu->addMenu(tr("Main Menu"));
        const QList<QAction*> topLevelActions = mainWindow->menuBar()->actions();
        for (QAction* topLevelAction : topLevelActions) {
            if (topLevelAction->isSeparator()) {
                mainMenu->addSeparator();
                continue;
            }

            QMenu* sourceSubmenu = topLevelAction->menu();
            if (sourceSubmenu != 0) {
                QMenu* clonedTopLevelSubmenu = mainMenu->addMenu(sourceSubmenu->title());
                clonedTopLevelSubmenu->setEnabled(topLevelAction->isEnabled());
                cloneMenuActions(sourceSubmenu, clonedTopLevelSubmenu);
            }
        }
    }

    applyContextMenuTheme(menu,
                          m_contextMenuBackgroundColor,
                          m_contextMenuForegroundColor,
                          m_contextMenuHoverBackgroundColor,
                          m_contextMenuHoverForegroundColor);
    return menu;
}

void ResultDisplay::contextMenuEvent(QContextMenuEvent* event)
{
    QMenu* menu = createContextMenu(event->pos());
    menu->exec(event->globalPos());
    delete menu;
}

bool ResultDisplay::event(QEvent* event)
{
    // The space above bottom-aligned history is outside the viewport, so
    // QAbstractScrollArea would pass its input to the parent. Handle it like
    // the empty space below the history instead.
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick: {
        QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);
        if (!isInBottomAlignmentOffset(mouseEvent->position().toPoint()))
            break;
        if (event->type() == QEvent::MouseButtonPress) {
            emit clicked();
            QTextCursor cursor = textCursor();
            if (mouseEvent->button() == Qt::LeftButton && cursor.hasSelection()) {
                cursor.clearSelection();
                setTextCursor(cursor);
            }
        }
        event->accept();
        return true;
    }
    case QEvent::MouseMove:
        if (m_hoveredHistoryIndex >= 0
            && isInBottomAlignmentOffset(static_cast<QMouseEvent*>(event)->position().toPoint()))
            clearHoverFeedback();
        break;
    case QEvent::Wheel: {
        QWheelEvent* wheel = static_cast<QWheelEvent*>(event);
        if (!isInBottomAlignmentOffset(wheel->position().toPoint()))
            break;
        wheelEvent(wheel);
        return wheel->isAccepted();
    }
    case QEvent::ContextMenu: {
        QContextMenuEvent* menuEvent = static_cast<QContextMenuEvent*>(event);
        if (menuEvent->reason() == QContextMenuEvent::Keyboard
            || !isInBottomAlignmentOffset(menuEvent->pos()))
            break;
        QContextMenuEvent viewportMenuEvent(menuEvent->reason(),
                                            viewport()->mapFrom(this, menuEvent->pos()),
                                            menuEvent->globalPos(),
                                            menuEvent->modifiers());
        contextMenuEvent(&viewportMenuEvent);
        return true;
    }
    default:
        break;
    }

    const bool handled = QPlainTextEdit::event(event);
    if (event->type() == QEvent::FontChange)
        updateBottomAlignment();
    return handled;
}

void ResultDisplay::leaveEvent(QEvent* event)
{
    QPlainTextEdit::leaveEvent(event);
    viewport()->unsetCursor();
    setHoveredActionBadge(NoActionBadge);
    setHoverActionToolTip(QString());
    if (m_hoveredHistoryIndex >= 0) {
        const int previousHoveredHistoryIndex = m_hoveredHistoryIndex;
        m_hoveredHistoryIndex = -1;
        updateHoverHighlightSelection();
        viewport()->update(hoverActionRectForHistoryIndex(previousHoveredHistoryIndex));
    }
}

void ResultDisplay::timerEvent(QTimerEvent* event)
{
    if (event->timerId() != m_scrollTimer.timerId()) {
        QWidget::timerEvent(event);
        return;
    }

    if (m_isScrollingPageOnly)
        pageScrollEvent();
    else
        fullContentScrollEvent();
}

void ResultDisplay::pageScrollEvent()
{
    if (m_scrolledLines >= linesPerPage()) {
        stopActiveScrollingAnimation();
        return;
    }

    scrollLines(m_scrollDirection * 2);
    m_scrolledLines += 2;
}

void ResultDisplay::fullContentScrollEvent()
{
    QScrollBar* bar = verticalScrollBar();
    int value = bar->value();
    bool shouldStop = (m_scrollDirection == -1 && value <= 0) || (m_scrollDirection == 1 && value >= bar->maximum());

    if (shouldStop && m_scrollDirection != 0) {
        stopActiveScrollingAnimation();
        return;
    }

    scrollLines(m_scrollDirection * 10);
}

void ResultDisplay::wheelEvent(QWheelEvent* event)
{
    if (event->modifiers() == (Qt::ShiftModifier | Qt::ControlModifier)) {
        if (event->angleDelta().y() > 0)
            emit shiftControlWheelUp();
        else
            emit shiftControlWheelDown();
    } else if (event->modifiers() == Qt::ShiftModifier) {
        if (event->angleDelta().y() > 0)
            emit shiftWheelUp();
        else
            emit shiftWheelDown();
    } else if (event->modifiers() == Qt::ControlModifier) {
        if (event->angleDelta().y() > 0)
            emit controlWheelUp();
        else
            emit controlWheelDown();
    } else {
        QPlainTextEdit::wheelEvent(event);
        return;
    }

    event->accept();
}

void ResultDisplay::mouseMoveEvent(QMouseEvent* event)
{
    QPlainTextEdit::mouseMoveEvent(event);

    if (event->buttons() & Qt::LeftButton) {
        setHoverActionToolTip(QString());
        viewport()->unsetCursor();
        setHoveredActionBadge(NoActionBadge);
        return;
    }

    if (m_editingHistoryIndex >= 0) {
        const QRect cancelRect = cancelGlyphBadgeRectForEditingIndex();
        const bool overCancelGlyph = cancelRect.isValid() && cancelRect.contains(event->pos());
        setHoveredActionBadge(overCancelGlyph ? CancelActionBadge : NoActionBadge);
        setHoverActionToolTip(overCancelGlyph ? tr("Cancel editing") : QString());
        if (overCancelGlyph)
            viewport()->setCursor(Qt::PointingHandCursor);
        else
            viewport()->unsetCursor();
        return;
    }

    if (!m_hoverHighlightEnabled) {
        if (m_hoveredHistoryIndex >= 0) {
            const int previousHoveredHistoryIndex = m_hoveredHistoryIndex;
            m_hoveredHistoryIndex = -1;
            setHoveredActionBadge(NoActionBadge);
            updateHoverHighlightSelection();
            viewport()->update(hoverActionRectForHistoryIndex(previousHoveredHistoryIndex));
        }
        setHoverActionToolTip(QString());
        viewport()->unsetCursor();
        return;
    }

    int hoveredHistoryIndex = historyIndexAtPosition(event->pos());
    if (hoveredHistoryIndex < 0)
        hoveredHistoryIndex = historyIndexForActionBadgeAtPosition(event->pos());
    if (hoveredHistoryIndex >= 0
            && (historyBlockOverlapsSessionBadge(hoveredHistoryIndex)
                || historyBlockOverlapsScrollToBottomButton(hoveredHistoryIndex))) {
        hoveredHistoryIndex = -1;
    }
    if (hoveredHistoryIndex != m_hoveredHistoryIndex) {
        const int previousHoveredHistoryIndex = m_hoveredHistoryIndex;
        m_hoveredHistoryIndex = hoveredHistoryIndex;
        updateHoverHighlightSelection();
        if (previousHoveredHistoryIndex >= 0)
            viewport()->update(hoverActionRectForHistoryIndex(previousHoveredHistoryIndex));
        if (m_hoveredHistoryIndex >= 0)
            viewport()->update(hoverActionRectForHistoryIndex(m_hoveredHistoryIndex));
    }

    const HoveredActionBadge actionBadge = actionBadgeAtPosition(m_hoveredHistoryIndex, event->pos());
    const bool overActionGlyph = actionBadge != NoActionBadge;
    setHoveredActionBadge(actionBadge);
    if (overActionGlyph)
        viewport()->setCursor(Qt::PointingHandCursor);
    else
        viewport()->unsetCursor();

    setHoverActionToolTip(actionBadge == CopyActionBadge ? tr("Copy result")
        : actionBadge == EditActionBadge ? tr("Edit expression")
        : actionBadge == SettingsActionBadge ? tr("Change settings")
        : actionBadge == RemoveActionBadge ? tr("Remove calculation")
        : QString());
}

void ResultDisplay::paintEvent(QPaintEvent* event)
{
    QPlainTextEdit::paintEvent(event);

    QPainter painter(viewport());
    drawScrollEdgeGradients(&painter);

    if (m_editingHistoryIndex >= 0) {
        const QRect cancelRect = cancelGlyphBadgeRectForEditingIndex();
        if (!cancelRect.isValid())
            return;

        const QColor badgeFill = hoverActionBadgeFillColor();
        const QColor iconColor = hoverActionIconColor(CancelActionBadge);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::NoPen);
        painter.setBrush(badgeFill);
        painter.drawEllipse(cancelRect);
        painter.setPen(QPen(iconColor, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPointF center = badgeCenter(cancelRect);
        const qreal side = cancelRect.width() * 0.22;
        painter.drawRect(QRectF(center.x() - side, center.y() - side, side * 2.0, side * 2.0));
        return;
    }

    if (!m_hoverHighlightEnabled || m_hoveredHistoryIndex < 0)
        return;

    const QRect copyRect = copyGlyphBadgeRectForHistoryIndex(m_hoveredHistoryIndex);
    const QRect removeRect = removeGlyphBadgeRectForHistoryIndex(m_hoveredHistoryIndex);
    const QRect editRect = editGlyphBadgeRectForHistoryIndex(m_hoveredHistoryIndex);
    const QRect settingsRect = settingsGlyphBadgeRectForHistoryIndex(m_hoveredHistoryIndex);
    if (!copyRect.isValid() || !removeRect.isValid() || !editRect.isValid() || !settingsRect.isValid())
        return;

    painter.setRenderHint(QPainter::Antialiasing, true);

    const QColor badgeFill = hoverActionBadgeFillColor();
    painter.setPen(Qt::NoPen);
    painter.setBrush(badgeFill);
    painter.drawEllipse(copyRect);
    painter.setPen(QPen(hoverActionIconColor(CopyActionBadge), 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const QPointF copyCenter = badgeCenter(copyRect);
    const qreal pageSize = copyRect.width() * 0.33;
    const QRectF backPage(copyCenter.x() - pageSize * 0.72,
                          copyCenter.y() - pageSize * 0.72,
                          pageSize,
                          pageSize);
    const QRectF frontPage(copyCenter.x() - pageSize * 0.28,
                           copyCenter.y() - pageSize * 0.28,
                           pageSize,
                           pageSize);
    const qreal radius = qMax(0.8, copyRect.width() * 0.07);
    painter.drawRoundedRect(backPage, radius, radius);
    painter.drawRoundedRect(frontPage, radius, radius);

    painter.setPen(Qt::NoPen);
    painter.setBrush(badgeFill);
    painter.drawEllipse(editRect);
    painter.setPen(QPen(hoverActionIconColor(EditActionBadge), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const QPointF editCenter = badgeCenter(editRect);
    const qreal editHalf = editRect.width() * 0.20;
    painter.drawLine(QPointF(editCenter.x() - editHalf, editCenter.y() + editHalf),
                     QPointF(editCenter.x() + editHalf, editCenter.y() - editHalf));
    painter.setPen(QPen(hoverActionIconColor(EditActionBadge), 1.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawLine(QPointF(editCenter.x() + editHalf * 0.62, editCenter.y() - editHalf * 0.62),
                     QPointF(editCenter.x() + editHalf * 1.08, editCenter.y() - editHalf * 1.08));

    painter.setPen(Qt::NoPen);
    painter.setBrush(badgeFill);
    painter.drawEllipse(settingsRect);
    painter.setPen(QPen(hoverActionIconColor(SettingsActionBadge), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const QPointF settingsCenter = badgeCenter(settingsRect);
    const qreal gear = settingsRect.width() * 0.16;
    painter.drawEllipse(QRectF(settingsCenter.x() - gear, settingsCenter.y() - gear, gear * 2.0, gear * 2.0));
    painter.drawLine(QPointF(settingsCenter.x() - gear * 1.9, settingsCenter.y()),
                     QPointF(settingsCenter.x() - gear * 1.2, settingsCenter.y()));
    painter.drawLine(QPointF(settingsCenter.x() + gear * 1.2, settingsCenter.y()),
                     QPointF(settingsCenter.x() + gear * 1.9, settingsCenter.y()));
    painter.drawLine(QPointF(settingsCenter.x(), settingsCenter.y() - gear * 1.9),
                     QPointF(settingsCenter.x(), settingsCenter.y() - gear * 1.2));
    painter.drawLine(QPointF(settingsCenter.x(), settingsCenter.y() + gear * 1.2),
                     QPointF(settingsCenter.x(), settingsCenter.y() + gear * 1.9));

    painter.setPen(Qt::NoPen);
    painter.setBrush(badgeFill);
    painter.drawEllipse(removeRect);
    painter.setPen(QPen(hoverActionIconColor(RemoveActionBadge), 1.8, Qt::SolidLine, Qt::RoundCap));
    const QPointF center = badgeCenter(removeRect);
    const qreal half = removeRect.width() * 0.22;
    painter.drawLine(QPointF(center.x() - half, center.y() - half),
                     QPointF(center.x() + half, center.y() + half));
    painter.drawLine(QPointF(center.x() - half, center.y() + half),
                     QPointF(center.x() + half, center.y() - half));
}

void ResultDisplay::resizeEvent(QResizeEvent* event)
{
    // Keep the latest results in view when bottom-aligned history gets less
    // space, for example when the window is made smaller.
    QScrollBar* bar = verticalScrollBar();
    const bool keepBottomInView = m_bottomAligned && bar->value() >= bar->maximum();
    QPlainTextEdit::resizeEvent(event);
    updateBottomAlignment();
    if (keepBottomInView)
        bar->setValue(bar->maximum());
    repositionScrollToBottomButton();
}

void ResultDisplay::scrollContentsBy(int dx, int dy)
{
    QPlainTextEdit::scrollContentsBy(dx, dy);
    updateScrollToBottomButtonVisibility();
    viewport()->update();
}

void ResultDisplay::stopActiveScrollingAnimation()
{
    m_scrollTimer.stop();
    m_scrolledLines = 0;
    m_scrollDirection = 0;
    updateScrollToBottomButtonVisibility();
}

int ResultDisplay::scrollEdgeFadeHeightForCurrentFont() const
{
    const int defaultLineHeight = QFontMetrics(QApplication::font()).height();
    const int currentLineHeight = fontMetrics().height();
    if (defaultLineHeight <= 0 || currentLineHeight <= 0)
        return kResultDisplayFadeHeight;

    const qreal scale = static_cast<qreal>(currentLineHeight) / static_cast<qreal>(defaultLineHeight);
    return qMax(1, qRound(kResultDisplayFadeHeight * scale));
}

void ResultDisplay::drawScrollEdgeGradients(QPainter* painter)
{
    if (painter == nullptr)
        return;

    QScrollBar* bar = verticalScrollBar();
    if (bar == nullptr || bar->maximum() <= bar->minimum())
        return;

    const QRect rect = viewport()->rect();
    const int fadeHeight = qMin(scrollEdgeFadeHeightForCurrentFont(), rect.height() / 2);
    if (fadeHeight <= 0)
        return;

    QColor solid = themeSurfaceBackground();
    QColor transparent = solid;
    solid.setAlpha(255);
    transparent.setAlpha(0);

    painter->save();
    painter->setPen(Qt::NoPen);

    if (bar->value() > bar->minimum()) {
        const QRect topRect(rect.left(), rect.top(), rect.width(), fadeHeight);
        QLinearGradient topGradient(topRect.topLeft(), topRect.bottomLeft());
        topGradient.setColorAt(0.0, solid);
        topGradient.setColorAt(1.0, transparent);
        painter->fillRect(topRect, topGradient);
    }

    if (bar->value() < bar->maximum()) {
        const QRect bottomRect(rect.left(), rect.bottom() - fadeHeight + 1, rect.width(), fadeHeight);
        QLinearGradient bottomGradient(bottomRect.topLeft(), bottomRect.bottomLeft());
        bottomGradient.setColorAt(0.0, transparent);
        bottomGradient.setColorAt(1.0, solid);
        painter->fillRect(bottomRect, bottomGradient);
    }

    painter->restore();
}

void ResultDisplay::repositionScrollToBottomButton()
{
    if (!m_scrollToBottomButton)
        return;

    const int rightMargin = kResultDisplayHorizontalPadding;
    const int bottomMargin = 10;
    QRect viewportRect = viewport()->geometry();
    // Some native styles draw scrollbars over the viewport.
    if (verticalScrollBar()->isVisible())
        viewportRect.setRight(qMin(viewportRect.right(),
            verticalScrollBar()->mapTo(this, QPoint()).x() - 1));
    if (horizontalScrollBar()->isVisible())
        viewportRect.setBottom(qMin(viewportRect.bottom(),
            horizontalScrollBar()->mapTo(this, QPoint()).y() - 1));
    const int x = viewportRect.left()
        + qMax(0, viewportRect.width() - m_scrollToBottomButton->width() - rightMargin);
    const int y = viewportRect.top()
        + qMax(0, viewportRect.height() - m_scrollToBottomButton->height() - bottomMargin);
    m_scrollToBottomButton->move(x, y);
    m_scrollToBottomButton->raise();
}

void ResultDisplay::updateScrollToBottomButtonVisibility()
{
    if (!m_scrollToBottomButton)
        return;

    QScrollBar* bar = verticalScrollBar();
    const bool hasScrollableContent = bar->maximum() > bar->minimum();
    const bool nearBottom = bar->value() >= bar->maximum();
    m_scrollToBottomButton->setVisible(hasScrollableContent && !nearBottom);
}

void ResultDisplay::updateScrollToBottomButtonStyle()
{
    if (!m_scrollToBottomButton)
        return;

    const ScrollToBottomButtonColors colors =
        scrollToBottomButtonColorsForResultBackground(themeSurfaceBackground());
    const QColor foreground = m_scrollToBottomButtonHovered
        ? colors.hoverForeground
        : colors.foreground;

    m_scrollToBottomButton->setIcon(downArrowIcon(foreground));
    m_scrollToBottomButton->setStyleSheet(QStringLiteral(
        "QToolButton {"
        "  border: %4px solid %3;"
        "  border-radius: 15px;"
        "  background: %1;"
        "}"
        "QToolButton:hover {"
        "  background: %2;"
        "}")
        .arg(colors.background.name(),
             colors.hoverBackground.name(),
             colors.outline.name())
        .arg(UiConfig::OutlineStrokeWidth));
}

void ResultDisplay::updateScrollBarStyleSheet()
{
    static const int kBaseScrollBarWidthAt96Dpi = 5;
    static const qreal kReferenceDpi = 96.0;
    const int baseScrollBarWidth = qMax(
        1,
        qRound(kBaseScrollBarWidthAt96Dpi * (logicalDpiX() / kReferenceDpi)));
    const int scrollBarWidth = baseScrollBarWidth * 2;
    const int handleHorizontalMargin = m_scrollBarHovered ? 0 : baseScrollBarWidth / 2;
    const ResultDisplayScrollBarColors colors =
        scrollBarColorsForResultBackground(themeSurfaceBackground());

    StartupDiagnostics::setAppearanceStyleSheet(verticalScrollBar(), QString(
        "QScrollBar:vertical {"
        "   border: 0;"
        "   margin: 0 0 0 0;"
        "   background: %1;"
        "   width: %3px;"
        "}"
        "QScrollBar::handle:vertical {"
        "   background: %2;"
        "   margin: 0 %4px 0 %4px;"
        "}"
        "QScrollBar::handle:vertical:hover {"
        "   background: %5;"
        "}"
        "QScrollBar::handle:vertical:pressed {"
        "   background: %6;"
        "}"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {"
        "   border: 0;"
        "   width: 0;"
        "   height: 0;"
        "   background: %1;"
        "}"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {"
        "   background: %1;"
        "}"
    ).arg(colors.track.name(),
          colors.thumb.name())
      .arg(scrollBarWidth)
      .arg(handleHorizontalMargin)
      .arg(colors.hoverThumb.name(),
           colors.pressedThumb.name()));
}

int ResultDisplay::historyIndexAtPosition(const QPoint& pos) const
{
    // cursorForPosition() picks the nearest line even for points outside.
    if (!viewport()->rect().contains(pos))
        return -1;

    const QTextCursor cursor = cursorForPosition(pos);
    const int blockNumber = cursor.blockNumber();
    if (blockNumber < 0)
        return -1;

    ensureHistoryBlockIndexCache();
    if (blockNumber >= m_blockToHistoryIndex.size())
        return -1;

    const int historyIndex = m_blockToHistoryIndex.at(blockNumber);
    const int localHistoryIndex = historyIndex - m_firstDisplayedHistoryIndex;
    if (localHistoryIndex < 0 || localHistoryIndex >= m_historyBlockRanges.size())
        return -1;

    const QPair<int, int> range = m_historyBlockRanges.at(localHistoryIndex);
    // Separator blank lines are intentionally mapped in the cache; keep them
    // non-interactive while still allowing genuine blank lines inside entries.
    if (blockNumber < range.first || blockNumber > range.second)
        return -1;

    return historyIndex;
}

bool ResultDisplay::blockRangeForHistoryIndex(int historyIndex, int& startBlock, int& endBlock) const
{
    startBlock = -1;
    endBlock = -1;
    const int localHistoryIndex = historyIndex - m_firstDisplayedHistoryIndex;
    if (localHistoryIndex < 0)
        return false;

    ensureHistoryBlockIndexCache();
    if (localHistoryIndex >= m_historyBlockRanges.size())
        return false;

    const QPair<int, int> range = m_historyBlockRanges.at(localHistoryIndex);
    startBlock = range.first;
    endBlock = range.second;
    return startBlock >= 0 && endBlock >= startBlock;
}

QRect ResultDisplay::removeGlyphRectForHistoryIndex(int historyIndex) const
{
    int startBlock = -1;
    int endBlock = -1;
    if (!blockRangeForHistoryIndex(historyIndex, startBlock, endBlock))
        return QRect();

    QTextBlock start = document()->findBlockByNumber(startBlock);
    QTextBlock end = document()->findBlockByNumber(endBlock);
    if (!start.isValid() || !end.isValid())
        return QRect();

    const QRectF startRect = blockBoundingGeometry(start).translated(contentOffset());
    const QRectF endRect = blockBoundingGeometry(end).translated(contentOffset());
    const int top = qRound(startRect.top());
    const int bottom = qRound(endRect.bottom());
    if (bottom <= top)
        return QRect();

    const int side = qMax(12, fontMetrics().height());
    const int spacing = 4;
    const int rightPadding = 6;
    const int left = viewport()->width() - side - rightPadding;
    const int minLeft = side + spacing;
    if (left < minLeft)
        return QRect();

    return QRect(left, top, side, bottom - top);
}

QRect ResultDisplay::removeGlyphBadgeRectForHistoryIndex(int historyIndex) const
{
    const QRect removeLaneRect = removeGlyphRectForHistoryIndex(historyIndex);
    if (!removeLaneRect.isValid())
        return QRect();

    const int diameter = qMin(removeLaneRect.width(), qMax(12, fontMetrics().height() - 2));
    const int left = removeLaneRect.left() + (removeLaneRect.width() - diameter) / 2;
    const int top = removeLaneRect.top() + (removeLaneRect.height() - diameter) / 2;
    return QRect(left, top, diameter, diameter);
}

QRect ResultDisplay::editGlyphRectForHistoryIndex(int historyIndex) const
{
    const QRect removeRect = removeGlyphRectForHistoryIndex(historyIndex);
    if (!removeRect.isValid())
        return QRect();

    const int spacing = 4;
    const int left = removeRect.left() - removeRect.width() - spacing;
    if (left < 0)
        return QRect();

    return QRect(left, removeRect.top(), removeRect.width(), removeRect.height());
}

QRect ResultDisplay::editGlyphBadgeRectForHistoryIndex(int historyIndex) const
{
    const QRect editLaneRect = editGlyphRectForHistoryIndex(historyIndex);
    if (!editLaneRect.isValid())
        return QRect();

    const int diameter = qMin(editLaneRect.width(), qMax(12, fontMetrics().height() - 2));
    const int left = editLaneRect.left() + (editLaneRect.width() - diameter) / 2;
    const int top = editLaneRect.top() + (editLaneRect.height() - diameter) / 2;
    return QRect(left, top, diameter, diameter);
}

QRect ResultDisplay::copyGlyphRectForHistoryIndex(int historyIndex) const
{
    const QRect settingsRect = settingsGlyphRectForHistoryIndex(historyIndex);
    if (!settingsRect.isValid())
        return QRect();

    const int spacing = 4;
    const int left = settingsRect.left() - settingsRect.width() - spacing;
    if (left < 0)
        return QRect();

    return QRect(left, settingsRect.top(), settingsRect.width(), settingsRect.height());
}

QRect ResultDisplay::copyGlyphBadgeRectForHistoryIndex(int historyIndex) const
{
    const QRect copyLaneRect = copyGlyphRectForHistoryIndex(historyIndex);
    if (!copyLaneRect.isValid())
        return QRect();

    const int diameter = qMin(copyLaneRect.width(), qMax(12, fontMetrics().height() - 2));
    const int left = copyLaneRect.left() + (copyLaneRect.width() - diameter) / 2;
    const int top = copyLaneRect.top() + (copyLaneRect.height() - diameter) / 2;
    return QRect(left, top, diameter, diameter);
}

QRect ResultDisplay::settingsGlyphRectForHistoryIndex(int historyIndex) const
{
    const QRect editRect = editGlyphRectForHistoryIndex(historyIndex);
    if (!editRect.isValid())
        return QRect();

    const int spacing = 4;
    const int left = editRect.left() - editRect.width() - spacing;
    if (left < 0)
        return QRect();

    return QRect(left, editRect.top(), editRect.width(), editRect.height());
}

QRect ResultDisplay::settingsGlyphBadgeRectForHistoryIndex(int historyIndex) const
{
    const QRect settingsLaneRect = settingsGlyphRectForHistoryIndex(historyIndex);
    if (!settingsLaneRect.isValid())
        return QRect();

    const int diameter = qMin(settingsLaneRect.width(), qMax(12, fontMetrics().height() - 2));
    const int left = settingsLaneRect.left() + (settingsLaneRect.width() - diameter) / 2;
    const int top = settingsLaneRect.top() + (settingsLaneRect.height() - diameter) / 2;
    return QRect(left, top, diameter, diameter);
}

QRect ResultDisplay::hoverActionRectForHistoryIndex(int historyIndex) const
{
    return copyGlyphRectForHistoryIndex(historyIndex)
        .united(settingsGlyphRectForHistoryIndex(historyIndex))
        .united(editGlyphRectForHistoryIndex(historyIndex))
        .united(removeGlyphRectForHistoryIndex(historyIndex));
}

QRect ResultDisplay::cancelGlyphBadgeRectForEditingIndex() const
{
    if (m_editingHistoryIndex < 0)
        return QRect();
    return removeGlyphBadgeRectForHistoryIndex(m_editingHistoryIndex);
}

bool ResultDisplay::historyBlockOverlapsSessionBadge(int historyIndex) const
{
    int startBlock = -1;
    int endBlock = -1;
    if (!blockRangeForHistoryIndex(historyIndex, startBlock, endBlock))
        return false;
    return false;
}

bool ResultDisplay::historyBlockOverlapsScrollToBottomButton(int historyIndex) const
{
    if (m_scrollToBottomButton == nullptr || !m_scrollToBottomButton->isVisible())
        return false;

    int startBlock = -1;
    int endBlock = -1;
    if (!blockRangeForHistoryIndex(historyIndex, startBlock, endBlock))
        return false;

    const QTextBlock start = document()->findBlockByNumber(startBlock);
    const QTextBlock end = document()->findBlockByNumber(endBlock);
    if (!start.isValid() || !end.isValid())
        return false;

    const QRectF startRect = blockBoundingGeometry(start).translated(contentOffset());
    const QRectF endRect = blockBoundingGeometry(end).translated(contentOffset());
    const QRect historyRect(0,
                            qRound(startRect.top()),
                            viewport()->width(),
                            qMax(1, qRound(endRect.bottom() - startRect.top())));
    const QRect buttonRect(viewport()->mapFrom(this, m_scrollToBottomButton->pos()),
                           m_scrollToBottomButton->size());
    return historyRect.intersects(buttonRect);
}

void ResultDisplay::updateHoverHighlightSelection()
{
    QList<QTextEdit::ExtraSelection> selections;
    if (m_hoveredHistoryIndex < 0 && m_editingHistoryIndex < 0) {
        setExtraSelections(selections);
        return;
    }

    const QColor hoverColor = m_hoverHighlightColor.isValid()
        ? m_hoverHighlightColor
        : hoverColorForBackground(themeSurfaceBackground());

    auto appendSelectionForHistoryIndex = [this, &selections, &hoverColor](int historyIndex) {
        int startBlock = -1;
        int endBlock = -1;
        if (!blockRangeForHistoryIndex(historyIndex, startBlock, endBlock))
            return;

        for (int blockNumber = startBlock; blockNumber <= endBlock; ++blockNumber) {
            QTextBlock block = document()->findBlockByNumber(blockNumber);
            if (!block.isValid())
                continue;

            QTextLayout* layout = block.layout();
            if (layout == nullptr)
                continue;

            const int lineCount = layout->lineCount();
            if (lineCount <= 0)
                continue;

            const int blockPosition = block.position();
            for (int lineIndex = 0; lineIndex < lineCount; ++lineIndex) {
                const QTextLine line = layout->lineAt(lineIndex);
                QTextEdit::ExtraSelection selection;
                selection.cursor = QTextCursor(document());
                selection.cursor.setPosition(blockPosition + line.textStart());
                selection.format.setProperty(QTextFormat::FullWidthSelection, true);
                selection.format.setBackground(hoverColor);
                selections.append(selection);
            }
        }
    };

    if (m_hoverHighlightEnabled && m_hoveredHistoryIndex >= 0)
        appendSelectionForHistoryIndex(m_hoveredHistoryIndex);
    if (m_editingHistoryIndex >= 0 && (!m_hoverHighlightEnabled || m_editingHistoryIndex != m_hoveredHistoryIndex))
        appendSelectionForHistoryIndex(m_editingHistoryIndex);

    setExtraSelections(selections);
}

QColor ResultDisplay::themeSurfaceBackground() const
{
    return m_themeSurfaceColor.isValid()
        ? m_themeSurfaceColor
        : m_highlighter->colorForRole(ColorScheme::Background);
}

void ResultDisplay::markHistoryBlockIndexCacheDirty()
{
    m_historyBlockIndexCacheDirty = true;
}

void ResultDisplay::markHistoryLineBlocks()
{
    const Session* session = displaySession(this);
    if (session == nullptr)
        return;
    const int historySize = session->historySize();
    const int firstDisplayedHistoryIndex = firstDisplayedHistoryIndexForCount(historySize, session);

    QVector<QStringList> renderedEntries;
    renderedEntries.reserve(historySize - firstDisplayedHistoryIndex);
    for (int i = firstDisplayedHistoryIndex; i < historySize; ++i) {
        renderedEntries.append(renderedHistoryLinesForDisplay(
            session->historyEntryAtRef(i), session->evaluator()));
    }
    markHistoryLineBlocks(renderedEntries, true);
}

void ResultDisplay::markHistoryLineBlocks(const QVector<QStringList>& renderedEntries, bool highlight)
{
    const Session* session = displaySession(this);
    if (session == nullptr)
        return;
    const int historySize = session->historySize();
    const int firstDisplayedHistoryIndex = firstDisplayedHistoryIndexForCount(historySize, session);
    SyntaxHighlighter* highlighter = highlight ? m_highlighter : nullptr;

    QTextBlock block = document()->firstBlock();
    for (int i = firstDisplayedHistoryIndex; i < historySize && block.isValid(); ++i) {
        const HistoryEntry& entry = session->historyEntryAtRef(i);
        const QStringList& renderedLines = renderedEntries.at(i - firstDisplayedHistoryIndex);
        const QString simplifiedLine = simplifiedExpressionLineForDisplay(entry, session->evaluator(), renderedLines);
        const QVector<HistoryDisplayLine> displayLines =
            historyDisplayLines(renderedLines, simplifiedLine, m_inlineResults, m_commentsAbove);

        // The lines of the calculation, then the blank separator.
        for (int lineIndex = 0; block.isValid() && !block.text().isEmpty(); ++lineIndex) {
            if (lineIndex < displayLines.size())
                setHistoryLineData(block, displayLines.at(lineIndex), highlighter);
            block = block.next();
        }
        if (block.isValid())
            block = block.next();
    }
}

void ResultDisplay::ensureHistoryBlockIndexCache() const
{
    if (!m_historyBlockIndexCacheDirty)
        return;

    m_blockToHistoryIndex.clear();
    m_historyBlockRanges.clear();

    const Session* session = displaySession(this);
    if (session == nullptr)
        return;
    const int historySize = session->historySize();
    const int firstDisplayedHistoryIndex = firstDisplayedHistoryIndexForCount(historySize, session);
    const int displayedHistoryCount = historySize - firstDisplayedHistoryIndex;
    m_historyBlockRanges.reserve(qMax(0, displayedHistoryCount));

    QTextBlock block = document()->firstBlock();
    for (int i = firstDisplayedHistoryIndex; i < historySize; ++i) {
        const int startBlock = block.isValid() ? block.blockNumber() : -1;
        int endBlock = -1;

        // Reconstruct ranges from the currently displayed text blocks so hover
        // hit-testing always matches what is visible, even after format mode
        // changes that intentionally do not rewrite history lines.
        while (block.isValid()) {
            const int blockNumber = block.blockNumber();
            if (block.text().isEmpty()) {
                // Preserve existing behavior: separator blocks map to this
                // history entry, but are excluded from highlight ranges.
                m_blockToHistoryIndex.append(i);
                block = block.next();
                break;
            }

            m_blockToHistoryIndex.append(i);
            endBlock = blockNumber;
            block = block.next();
        }

        m_historyBlockRanges.append(qMakePair(startBlock, endBlock));
    }

    // Keep the cache shape aligned with the rendered document even if there
    // are stale trailing blocks.
    while (block.isValid()) {
        m_blockToHistoryIndex.append(historySize > 0 ? historySize - 1 : -1);
        block = block.next();
    }

    m_historyBlockIndexCacheDirty = false;
}
