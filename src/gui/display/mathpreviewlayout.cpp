// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/display/mathpreviewlayout.h"

#include "core/evaluator/evaluator.h"
#include "base/mathdsl.h"
#include "base/multiplicationsign.h"
#include "core/format/mathpreviewexpression.h"
#include "base/regexpatterns.h"
#include "base/unicodechars.h"

#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QGlyphRun>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QRawFont>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

namespace MathPreview {
namespace {

#ifdef SPEEDCRUNCH_SYSTEM_MATH_FONT
// Builds without the bundled font look up the font installed on the system.
QRawFont loadMathFont()
{
    const QLatin1String family("STIX Two Math");
    QFont font(family);
    font.setPixelSize(32);
    font.setHintingPreference(QFont::PreferNoHinting);
    // Font matching picks another family when this one is not installed.
    if (QFontInfo(font).family().compare(family, Qt::CaseInsensitive) != 0)
        return QRawFont();
    return QRawFont::fromFont(font);
}
#else
const QString& bundledMathFontPath()
{
    static const QString path = QStringLiteral(":/fonts/STIXTwoMath-Regular.otf");
    return path;
}

QRawFont loadMathFont()
{
    return QRawFont(bundledMathFontPath(), 32, QFont::PreferNoHinting);
}
#endif

struct Box
{
    qreal width = 0;
    qreal ascent = 0;
    qreal descent = 0;
    QPointF pos;
    qreal inkOffset = 0;
    QString text;
    QFont font;
    QGlyphRun glyphs;
    QTransform glyphTransform;
    QPainterPath outline;
    std::vector<Box> children;

    qreal height() const { return ascent + descent; }

    void add(Box box, qreal x, qreal baseline = 0)
    {
        width = std::max(width, x + box.width);
        ascent = std::max(ascent, box.ascent - baseline);
        descent = std::max(descent, box.descent + baseline);
        box.pos += QPointF(x, baseline);
        children.push_back(std::move(box));
    }

    void paint(QPainter& painter, QPointF baseline) const
    {
        baseline += pos;
        if (!text.isEmpty()) {
            painter.setFont(font);
            painter.drawText(baseline + QPointF(inkOffset, 0), text);
        }
        if (!glyphs.isEmpty()) {
            painter.save();
            painter.translate(baseline + QPointF(inkOffset, 0));
            painter.setWorldTransform(glyphTransform, true);
            painter.drawGlyphRun(QPointF(), glyphs);
            painter.restore();
        }
        if (!outline.isEmpty()) {
            painter.save();
            painter.setRenderHint(QPainter::Antialiasing);
            painter.translate(baseline);
            painter.fillPath(outline, painter.pen().brush());
            painter.restore();
        }
        for (const Box& child : children)
            child.paint(painter, baseline);
    }
};

struct Style
{
    bool display = true;
    int script = 0;

    Style scriptStyle() const { return {false, std::min(2, script + 1)}; }
    Style fractionStyle() const { return display ? Style{false, script} : scriptStyle(); }
};

// Indices of MathValueRecords in the OpenType MATH constants table.
enum class Metric {
    Axis = 1, SubShift = 4, SubTop = 5, SubDrop = 6, SuperShift = 7, SuperBottom = 9,
    SuperDrop = 10, ScriptGap = 11, ScriptSpace = 13, UpperGap = 14, UpperRise = 15,
    LowerGap = 16, LowerDrop = 17, NumeratorShift = 28, DisplayNumeratorShift = 29,
    DenominatorShift = 30, DisplayDenominatorShift = 31, NumeratorGap = 32,
    DisplayNumeratorGap = 33, FractionRule = 34, DenominatorGap = 35,
    DisplayDenominatorGap = 36, RadicalGap = 45, DisplayRadicalGap = 46,
    RadicalRule = 47, RadicalBeforeDegree = 49, RadicalAfterDegree = 50
};

struct GlyphPart
{
    quint16 glyph;
    quint16 start;
    quint16 end;
    quint16 advance;
    bool extender;
};

class MathFace
{
public:
    MathFace()
        : raw(loadMathFont())
        , table(raw.fontTable("MATH"))
        , constants(u16(4))
        , variants(u16(8))
    {
#ifdef SPEEDCRUNCH_SYSTEM_MATH_FONT
        if (raw.isValid())
            family = raw.familyName();
#else
        const int id = QFontDatabase::addApplicationFont(bundledMathFontPath());
        const QStringList families = QFontDatabase::applicationFontFamilies(id);
        if (!families.isEmpty())
            family = families.constFirst();
#endif
    }

    quint16 u16(int offset) const
    {
        if (offset < 0 || offset + 2 > table.size())
            return 0;
        return qFromBigEndian<quint16>(table.constData() + offset);
    }

    qreal metric(Metric field, qreal em, qreal fallback) const
    {
        if (constants == 0 || raw.unitsPerEm() <= 0)
            return fallback * em;
        return qint16(u16(constants + 8 + 4 * int(field))) * em / raw.unitsPerEm();
    }

    int construction(quint16 glyph) const
    {
        if (variants == 0)
            return 0;
        const int coverage = u16(variants + 2);
        const int index = coverage ? coverageIndex(variants + coverage, glyph) : -1;
        if (index < 0 || index >= u16(variants + 6))
            return 0;
        const int offset = u16(variants + 10 + 2 * index);
        return offset ? variants + offset : 0;
    }

    qreal italicsCorrection(quint16 glyph, qreal em) const
    {
        const int info = u16(6);
        const int offset = info ? u16(info) : 0;
        if (!offset)
            return 0;
        const int start = info + offset;
        const int coverage = u16(start);
        const int index = coverage ? coverageIndex(start + coverage, glyph) : -1;
        if (index < 0 || index >= u16(start + 2))
            return 0;
        return qint16(u16(start + 4 + 4 * index)) * em / raw.unitsPerEm();
    }

    QRawFont raw;
    QString family;
    const QByteArray table;
    const int constants;
    const int variants;

private:
    int coverageIndex(int coverage, quint16 glyph) const
    {
        const int format = u16(coverage);
        const int count = u16(coverage + 2);
        for (int index = 0; index < count; ++index) {
            if (format == 1 && u16(coverage + 4 + 2 * index) == glyph)
                return index;
            if (format == 2) {
                const int range = coverage + 4 + 6 * index;
                const int start = u16(range);
                if (glyph >= start && glyph <= u16(range + 2))
                    return u16(range + 4) + glyph - start;
            }
        }
        return -1;
    }
};

const MathFace& mathFace()
{
    static const MathFace face;
    return face;
}

QString mathItalic(const QString& text)
{
    QString result;
    for (char32_t code : text.toUcs4()) {
        if (code == 'h')
            code = UnicodeChars::PlanckConstant.unicode();
        else if (code >= 'a' && code <= 'z')
            code += UnicodeChars::MathematicalItalicSmallACodePoint - 'a';
        else if (code >= 'A' && code <= 'Z')
            code += UnicodeChars::MathematicalItalicCapitalACodePoint - 'A';
        else if (code >= UnicodeChars::GreekSmallLetterAlpha.unicode()
                 && code <= UnicodeChars::GreekSmallLetterOmega.unicode())
            code += UnicodeChars::MathematicalItalicSmallAlphaCodePoint - UnicodeChars::GreekSmallLetterAlpha.unicode();
        else if (code >= UnicodeChars::GreekCapitalAlpha.unicode()
                 && code <= UnicodeChars::GreekCapitalOmega.unicode())
            code += UnicodeChars::MathematicalItalicCapitalAlphaCodePoint - UnicodeChars::GreekCapitalAlpha.unicode();
        result += QString::fromUcs4(&code, 1);
    }
    return result;
}

Token::Operator operation(const Expression& expr)
{
    return Token(Token::stxOperator, expr.text).asOperator();
}

bool hasMissingPart(const Expression& expr)
{
    return expr.kind == Expression::Missing || !expr.closed
        || std::any_of(expr.children.begin(), expr.children.end(), hasMissingPart);
}

class Typesetter
{
public:
    Typesetter(const Evaluator& evaluator, const QFont& fallback, int pixelSize, bool outlineGlyphs)
        : m_evaluator(evaluator)
        , m_face(mathFace())
        , m_outlineGlyphs(outlineGlyphs)
    {
        for (int level = 0; level < int(m_textFonts.size()); ++level) {
            const int defaultPercent[] = {100, 74, 57};
            const int percent = level > 0 && m_face.constants
                ? m_face.u16(m_face.constants + 2 * (level - 1)) : defaultPercent[level];
            const int size = std::max(9, qRound(pixelSize * percent / 100.0));
            QFont font(fallback);
            if (!m_face.family.isEmpty())
                font.setFamilies({m_face.family, fallback.family()});
            font.setStyle(QFont::StyleNormal);
            font.setWeight(QFont::Normal);
            font.setPixelSize(size);
            font.setHintingPreference(QFont::PreferNoHinting);
            m_textFonts[level] = font;
            QRawFont raw = m_face.raw;
#ifdef Q_OS_WIN
            // A raw font loaded from the file always draws antialiased. When
            // the fallback font follows Windows and turns antialiasing down,
            // take the math glyphs from a font that keeps its strategy.
            const bool customAntialiasing
                = fallback.styleStrategy() & (QFont::NoAntialias | QFont::NoSubpixelAntialias);
            if (raw.isValid() && customAntialiasing && !m_face.family.isEmpty()) {
                QFont mathFont = font;
                mathFont.setFamilies({m_face.family});
                const QRawFont fromFont = QRawFont::fromFont(mathFont);
                if (fromFont.isValid() && fromFont.familyName() == m_face.raw.familyName())
                    raw = fromFont;
            }
#endif
            if (raw.isValid())
                raw.setPixelSize(size);
            else
                raw = QRawFont::fromFont(font);
            m_glyphFonts[level] = std::move(raw);
        }
    }

    Box render(const Expression& expr, Style style = {}) const
    {
        switch (expr.kind) {
        case Expression::Text:
        case Expression::UnitName:
            return text(expr.text, style);
        case Expression::Number:
            return number(expr.text, style);
        case Expression::Identifier:
            return identifier(expr.text, style);
        case Expression::Missing:
            return missing(style);
        case Expression::Prefix: {
            Box out = text(operatorText(expr), style);
            out.add(render(expr.children[0], style), out.width);
            return out;
        }
        case Expression::Postfix: {
            Box out = render(expr.children[0], style);
            out.add(text(expr.text, style), out.width + em(style) * 0.03);
            return out;
        }
        case Expression::Binary:
            return binary(expr, style);
        case Expression::Group:
            return delimit(arguments(expr.children, style), MathDsl::GroupStart, MathDsl::GroupEnd, expr.closed, style);
        case Expression::Unit:
            return delimit(arguments(expr.children, style), MathDsl::UnitStart, MathDsl::UnitEnd, expr.closed, style);
        case Expression::Quantity: {
            Box out = render(expr.children[0], style);
            out.add(render(expr.children[1], style), out.width + em(style) * 0.11);
            return out;
        }
        case Expression::List:
            return list(expr, style);
        case Expression::Call:
            return call(expr, style);
        case Expression::Sequence: {
            Box out;
            for (const Expression& child : expr.children)
                out.add(render(child, style), out.width + (out.width ? em(style) * 0.12 : 0));
            return out;
        }
        }
        Q_UNREACHABLE();
    }

    // The expression, then its results. The first result follows the
    // expression. With several rows, the signs line up.
    std::vector<Box> calculation(const QList<PrintedLine>& lines, bool singleLine) const
    {
        const Style style;
        // A thick space around each sign, as in TeX.
        const qreal space = em(style) * 5 / 18;
        std::vector<Box> rows;
        qsizetype next = 0;
        if (!lines.isEmpty() && lines.constFirst().relation.isNull()) {
            rows.push_back(render(lines.constFirst().math, style));
            next = 1;
        }
        const qreal signX = rows.empty() ? 0 : rows.front().width + space;
        for (qsizetype index = next; index < lines.size(); ++index) {
            Box result = text(QString(lines[index].relation), style);
            result.add(render(lines[index].math, style), result.width + space);
            if (rows.empty() || (!singleLine && index > next))
                rows.emplace_back();
            const qreal x = singleLine && index > next ? rows.back().width + space : signX;
            rows.back().add(std::move(result), x);
        }
        return rows;
    }

private:
    qreal em(Style style) const { return m_textFonts[style.script].pixelSize(); }

    qreal metric(Metric field, Style style, qreal fallback) const
    {
        return m_face.metric(field, em(style), fallback);
    }

    qreal axis(Style style) const { return metric(Metric::Axis, style, 0.25); }

    Box text(const QString& content, Style style) const
    {
        Box box;
        if (content.isEmpty())
            return box;
        box.font = m_textFonts[style.script];
        box.text = content;
        const QFontMetricsF metrics(box.font);
        const QRectF ink = metrics.tightBoundingRect(content);
        box.inkOffset = -std::min<qreal>(0, ink.left());
        box.width = std::max(ink.right(), metrics.horizontalAdvance(content)) + box.inkOffset;
        box.ascent = std::max<qreal>(0, -ink.top());
        box.descent = std::max<qreal>(0, ink.bottom());
        return box;
    }

    Box glyphRun(const QRawFont& font, const QList<quint32>& glyphs,
                 const QList<QPointF>& positions, const QRectF& ink,
                 qreal width, qreal scaleX = 1, qreal scaleY = 1) const
    {
        Box box;
        box.glyphTransform.scale(scaleX, scaleY);
        box.inkOffset = -std::min<qreal>(0, ink.left()) * scaleX;
        box.width = std::max(ink.right(), width) * scaleX + box.inkOffset;
        box.ascent = std::max<qreal>(0, -ink.top() * scaleY);
        box.descent = std::max<qreal>(0, ink.bottom() * scaleY);
        if (m_outlineGlyphs) {
            // Qt can drop scaled raw glyph runs on Wayland. Fill the same
            // glyph outlines with the preview's existing path painter.
            QPainterPath path;
            path.setFillRule(Qt::WindingFill);
            for (qsizetype index = 0; index < glyphs.size(); ++index) {
                path.addPath(font.pathForGlyph(glyphs[index]).translated(positions[index]));
            }
            box.outline = box.glyphTransform.map(path).translated(box.inkOffset, 0);
        }
        if (box.outline.isEmpty()) {
            box.glyphs.setRawFont(font);
            box.glyphs.setGlyphIndexes(glyphs);
            box.glyphs.setPositions(positions);
        }
        return box;
    }

    Box singleGlyph(const QRawFont& font, quint32 glyph, qreal scaleY = 1) const
    {
        const QRectF ink = font.boundingRect(glyph);
        const qreal advance = font.advancesForGlyphIndexes({glyph}).value(0).x();
        return glyphRun(font, {glyph}, {QPointF()}, ink, advance, 1, scaleY);
    }

    Box rule(qreal width, qreal thickness, Style style) const
    {
        const QRawFont& font = m_glyphFonts[style.script];
        const quint32 glyph = font.glyphIndexesForString(QString(MathDsl::SubOp)).value(0);
        const QRectF ink = font.boundingRect(glyph);
        if (!glyph || ink.isEmpty())
            return text(QString(MathDsl::SubOp), style);

        // Stretch the minus glyph to make the bar, using its ink bounds.
        const qreal scaleX = width / ink.width();
        const qreal scaleY = thickness / ink.height();
        const QPointF origin(-ink.left(), -ink.center().y());
        return glyphRun(font, {glyph}, {origin}, ink.translated(origin),
                        ink.width(), scaleX, scaleY);
    }

    Box assemble(const QRawFont& font, int offset, qreal height) const
    {
        const int assembly = m_face.u16(offset);
        if (!assembly)
            return {};
        const int start = offset + assembly;
        const int count = m_face.u16(start + 4);
        const qreal scale = font.pixelSize() / font.unitsPerEm();
        const int minOverlap = m_face.u16(m_face.variants);
        QList<GlyphPart> parts;
        for (int index = 0; index < count; ++index) {
            const int record = start + 6 + 10 * index;
            parts.append({m_face.u16(record), m_face.u16(record + 2), m_face.u16(record + 4),
                          m_face.u16(record + 6), bool(m_face.u16(record + 8) & 1)});
        }
        if (std::none_of(parts.begin(), parts.end(), [](const GlyphPart& part) { return part.extender; }))
            return {};

        for (int repeats = 0; repeats <= 64; ++repeats) {
            QList<GlyphPart> sequence;
            for (const GlyphPart& part : std::as_const(parts)) {
                const int copies = part.extender ? repeats : 1;
                for (int copy = 0; copy < copies; ++copy)
                    sequence.append(part);
            }
            int maxHeight = 0;
            int adjustableOverlap = 0;
            for (int index = 0; index < sequence.size(); ++index) {
                maxHeight += sequence[index].advance;
                if (index > 0) {
                    maxHeight -= minOverlap;
                    adjustableOverlap += std::min(sequence[index - 1].end, sequence[index].start) - minOverlap;
                }
            }
            if (maxHeight * scale < height)
                continue;

            const qreal overlapRatio = adjustableOverlap > 0
                ? std::clamp((maxHeight - height / scale) / adjustableOverlap, 0.0, 1.0) : 0;
            QPainterPath outline;
            outline.setFillRule(Qt::WindingFill);
            qreal advance = 0;
            for (int index = 0; index < sequence.size(); ++index) {
                const GlyphPart& part = sequence[index];
                if (index > 0) {
                    const GlyphPart& previous = sequence[index - 1];
                    const int connector = std::min(previous.end, part.start);
                    advance += previous.advance - minOverlap - (connector - minOverlap) * overlapRatio;
                }
                outline.addPath(font.pathForGlyph(part.glyph).translated(0, -advance * scale));
            }
            // Paint the joined outlines once so overlapping parts have no seams.
            const QRectF ink = outline.boundingRect();
            Box box;
            box.width = ink.width();
            box.ascent = ink.height();
            box.outline = outline.translated(-ink.left(), -ink.bottom());
            return box;
        }
        return {};
    }

    Box verticalGlyph(QChar symbol, qreal height, Style style,
                      qreal* italicCorrection = nullptr) const
    {
        const QRawFont& font = m_glyphFonts[style.script];
        const QString textSymbol(symbol);
        quint32 glyph = font.glyphIndexesForString(textSymbol).value(0);
        if (!glyph)
            return text(textSymbol, style);

        const int construction = m_face.construction(glyph);
        const int count = construction ? m_face.u16(construction + 2) : 0;
        QRectF ink = font.boundingRect(glyph);
        for (int index = 0; index < count && ink.height() < height; ++index) {
            glyph = m_face.u16(construction + 4 + 4 * index);
            ink = font.boundingRect(glyph);
        }
        if (italicCorrection)
            *italicCorrection = m_face.italicsCorrection(glyph, em(style));
        if (construction && ink.height() < height) {
            Box assembled = assemble(font, construction, height);
            if (!assembled.outline.isEmpty())
                return assembled;
        }
        const qreal scale = ink.height() > 0 ? std::max<qreal>(1, height / ink.height()) : 1;
        return singleGlyph(font, glyph, scale);
    }

    qreal centerOnAxis(const Box& box, Style style) const
    {
        return (box.ascent - box.descent) / 2 - axis(style);
    }

    Box missing(Style style) const
    {
        Box glyph = text(QString(UnicodeChars::WhiteSquare), style.scriptStyle());
        Box box;
        const qreal y = centerOnAxis(glyph, style);
        box.add(std::move(glyph), em(style) * 0.06, y);
        box.width += em(style) * 0.06;
        return box;
    }

    Box identifier(const QString& name, Style style) const
    {
        if (name == QLatin1String("pi") && m_evaluator.isBuiltInVariable(name))
            return text(QString::fromUcs4(&UnicodeChars::MathematicalItalicSmallPiCodePoint, 1), style);
        if (name == QLatin1String("ans") || FunctionRepo::instance()->find(name))
            return text(name, style);
        return text(mathItalic(name), style);
    }

    Box number(const QString& spelling, Style style) const
    {
        const auto match = RegExpPatterns::decimalScientificLiteral().match(spelling);
        if (!match.hasMatch())
            return text(spelling, style);
        QString exponent = match.captured(2).mid(1);
        exponent.replace(MathDsl::SubOpAl1, MathDsl::SubOp);
        Box out = text(match.captured(1), style);
        const qreal gap = em(style) * 0.17;
        out.add(text(QString(MultiplicationSign::sign(MathDsl::MulCrossOp)), style), out.width + gap);
        out.add(scripts(text(QStringLiteral("10"), style), text(exponent, style.scriptStyle()), {}, style),
                out.width + gap);
        return out;
    }

    Box join(Box left, const QString& op, Box right, qreal gap, Style style) const
    {
        Box out;
        out.add(std::move(left), 0);
        if (!op.isEmpty())
            out.add(text(op, style), out.width + gap);
        out.add(std::move(right), out.width + gap);
        return out;
    }

    Box fraction(Box numerator, Box denominator, Style style) const
    {
        const qreal width = std::max(numerator.width, denominator.width) + em(style) * 0.2;
        const qreal thickness = metric(Metric::FractionRule, style, 0.05);
        const qreal bar = -axis(style);
        const qreal numGap = metric(style.display ? Metric::DisplayNumeratorGap : Metric::NumeratorGap, style, 0.12);
        const qreal denomGap = metric(style.display ? Metric::DisplayDenominatorGap : Metric::DenominatorGap, style, 0.12);
        const qreal up = std::max(
            metric(style.display ? Metric::DisplayNumeratorShift : Metric::NumeratorShift, style, 0.62),
            numerator.descent - bar + thickness / 2 + numGap);
        const qreal down = std::max(
            metric(style.display ? Metric::DisplayDenominatorShift : Metric::DenominatorShift, style, 0.56),
            denominator.ascent + bar + thickness / 2 + denomGap);
        const qreal numX = (width - numerator.width) / 2;
        const qreal denomX = (width - denominator.width) / 2;
        Box out;
        out.add(std::move(numerator), numX, -up);
        out.add(rule(width, thickness, style), 0, bar);
        out.add(std::move(denominator), denomX, down);
        return out;
    }

    Box scripts(Box base, Box superscript, Box subscript, Style style) const
    {
        qreal up = std::max({metric(Metric::SuperShift, style, 0.42),
                            base.ascent - metric(Metric::SuperDrop, style, 0.25),
                            superscript.descent + metric(Metric::SuperBottom, style, 0.12)});
        qreal down = std::max({metric(Metric::SubShift, style, 0.2),
                              base.descent + metric(Metric::SubDrop, style, 0.06),
                              subscript.ascent - metric(Metric::SubTop, style, 0.32)});
        if (superscript.width && subscript.width) {
            const qreal gap = up + down - superscript.descent - subscript.ascent;
            down += std::max<qreal>(0, metric(Metric::ScriptGap, style, 0.16) - gap);
        }
        Box out;
        const qreal start = base.width;
        out.add(std::move(base), 0);
        if (superscript.width)
            out.add(std::move(superscript), start, -up);
        if (subscript.width)
            out.add(std::move(subscript), start, down);
        out.width += metric(Metric::ScriptSpace, style, 0.035);
        return out;
    }

    Box stack(Box base, Box upper, Box lower, Style style) const
    {
        const qreal width = std::max({base.width, upper.width, lower.width});
        const qreal up = base.ascent + std::max(metric(Metric::UpperRise, style, 0.26),
                                               upper.descent + metric(Metric::UpperGap, style, 0.13));
        const qreal down = base.descent + std::max(metric(Metric::LowerDrop, style, 0.35),
                                                   lower.ascent + metric(Metric::LowerGap, style, 0.13));
        Box out;
        const qreal baseX = (width - base.width) / 2;
        out.add(std::move(base), baseX);
        if (upper.width) {
            const qreal x = (width - upper.width) / 2;
            out.add(std::move(upper), x, -up);
        }
        if (lower.width) {
            const qreal x = (width - lower.width) / 2;
            out.add(std::move(lower), x, down);
        }
        return out;
    }

    Box delimit(Box body, QChar leftMark, QChar rightMark,
                bool closed, Style style) const
    {
        const qreal radius = std::max(body.ascent - axis(style), body.descent + axis(style));
        const qreal height = std::max(em(style) * 0.78, 2 * radius - em(style) * 0.10);
        Box left = verticalGlyph(leftMark, height, style);
        Box right = closed ? verticalGlyph(rightMark, height, style) : missing(style);
        const qreal leftY = centerOnAxis(left, style);
        const qreal rightY = closed ? centerOnAxis(right, style) : 0;
        const qreal gap = em(style) * 0.045;
        Box out;
        out.add(std::move(left), 0, leftY);
        out.add(std::move(body), out.width + gap);
        out.add(std::move(right), out.width + gap, rightY);
        return out;
    }

    Box radical(Box body, Box degree, Style style) const
    {
        const qreal thickness = metric(Metric::RadicalRule, style, 0.05);
        const qreal gap = metric(style.display ? Metric::DisplayRadicalGap : Metric::RadicalGap, style, 0.13);
        Box sign = verticalGlyph(UnicodeChars::SquareRoot, body.height() + gap + thickness, style);
        const qreal signY = body.descent - sign.descent;
        const qreal roof = signY - sign.ascent;
        const qreal bodyX = sign.width;
        const qreal tail = em(style) * 0.07;
        const qreal roofStart = bodyX - thickness;
        Box out;
        qreal signX = 0;
        if (degree.width) {
            const qreal before = std::max<qreal>(0, metric(Metric::RadicalBeforeDegree, style, 0.12));
            const qreal after = metric(Metric::RadicalAfterDegree, style, -0.28);
            const qreal degreeY = body.descent - sign.height() * 0.58 - degree.descent;
            signX = std::max<qreal>(0, before + degree.width + after);
            out.add(std::move(degree), before, degreeY);
        }
        const qreal roofWidth = body.width + tail + thickness;
        out.add(std::move(sign), signX, signY);
        out.add(rule(roofWidth, thickness, style), signX + roofStart, roof + thickness / 2);
        out.add(std::move(body), signX + bodyX);
        return out;
    }

    Box arguments(const QList<Expression>& values, Style style) const
    {
        Box out;
        const qreal gap = em(style) * 0.12;
        for (const Expression& value : values) {
            if (out.width)
                out.add(text(QString(MathDsl::FunArgSep), style), out.width);
            out.add(render(value, style), out.width ? out.width + gap : 0);
        }
        return out;
    }

    Box binary(const Expression& expr, Style style) const
    {
        const Expression& left = expr.children[0];
        const Expression& right = expr.children[1];
        const Token::Operator op = operation(expr);
        if (op == Token::Division) {
            const auto parts = fractionParts(expr);
            if (!parts)
                return join(render(left, style), QString(MathDsl::DivOp), render(right, style), em(style) * 0.13, style);
            const Style child = style.fractionStyle();
            Box out = fraction(render(parts->numerator, child), render(parts->denominator, child), style);
            if (parts->trailingUnit)
                out.add(render(*parts->trailingUnit, style), out.width + em(style) * 0.11);
            return out;
        }
        if (op == Token::Exponentiation) {
            Box base = render(left, style);
            if (isLargeOperator(left))
                base = delimit(std::move(base), MathDsl::GroupStart, MathDsl::GroupEnd, true, style);
            return scripts(std::move(base), render(ungroup(right), style.scriptStyle()), {}, style);
        }

        QString symbol = operatorText(expr);
        qreal gap = em(style) * 0.19;
        if (expr.text.isEmpty())
            gap = em(style) * 0.09;
        else if (op == Token::Multiplication) {
            symbol = MultiplicationSign::signForOperands(
                left.kind == Expression::Number && right.kind == Expression::Number);
            gap = em(style) * 0.13;
        }
        return join(render(left, style), symbol, render(right, style), gap, style);
    }

    Box list(const Expression& expr, Style style) const
    {
        const auto& rows = expr.children;
        const int columns = matrixColumnCount(expr);
        if (columns == 0)
            return delimit(arguments(rows, style), MathDsl::ListStart, MathDsl::ListEnd, expr.closed, style);

        QList<qreal> widths(columns, 0);
        std::vector<std::vector<Box>> cells;
        for (const Expression& row : rows) {
            std::vector<Box> cellsInRow;
            for (int col = 0; col < columns; ++col) {
                Box cell = render(row.children[col], style);
                widths[col] = std::max(widths[col], cell.width);
                cellsInRow.push_back(std::move(cell));
            }
            cells.push_back(std::move(cellsInRow));
        }

        const qreal columnGap = em(style) * 0.56;
        const qreal rowGap = em(style) * 0.28;
        Box grid;
        for (auto& cellsInRow : cells) {
            Box row;
            qreal x = 0;
            for (int col = 0; col < columns; ++col) {
                Box& cell = cellsInRow[col];
                const qreal cellX = x + (widths[col] - cell.width) / 2;
                row.add(std::move(cell), cellX);
                x += widths[col] + columnGap;
            }
            row.width = x - columnGap;
            const qreal baseline = grid.children.empty() ? row.ascent : grid.descent + rowGap + row.ascent;
            grid.add(std::move(row), 0, baseline);
        }
        Box body;
        const qreal y = centerOnAxis(grid, style);
        body.add(std::move(grid), 0, y);
        return delimit(std::move(body), UnicodeChars::LeftSquareBracket, UnicodeChars::RightSquareBracket,
                        expr.closed, style);
    }

    Box bound(const Expression& value, Style style) const
    {
        const Expression& expr = ungroup(value);
        if (isUnboundInfinity(expr, m_evaluator))
            return text(QString(UnicodeChars::Infinity), style);
        if (expr.kind == Expression::Prefix) {
            Box sign = text(operatorText(expr), style);
            sign.add(bound(expr.children.constFirst(), style), sign.width);
            return sign;
        }
        return render(expr, style);
    }

    Box operatorBody(const Expression& expr, Style style) const
    {
        Box body = render(expr, style);
        if (needsOperatorBodyGrouping(expr))
            body = delimit(std::move(body), MathDsl::GroupStart, MathDsl::GroupEnd, true, style);
        return body;
    }

    Box bigOperator(QChar symbol, Style style, qreal* correction = nullptr) const
    {
        const qreal defaultHeight = (symbol == UnicodeChars::Integral ? 1.65 : 1.20) * em(style);
        const qreal height = style.display ? defaultHeight : em(style) * 0.96;
        Box glyph = verticalGlyph(symbol, height, style, correction);
        const qreal y = centerOnAxis(glyph, style);
        Box out;
        out.add(std::move(glyph), 0, y);
        return out;
    }

    Box integral(const QList<Expression>& args, Style style) const
    {
        const bool definite = args.size() >= 3;
        const bool explicitVariable = args.size() == 2 || args.size() == 4;
        const Expression& body = args[0];
        const Expression variable = calculusVariable(body, explicitVariable ? &args[1] : nullptr, m_evaluator);
        qreal correction = 0;
        Box sign = bigOperator(UnicodeChars::Integral, style, &correction);
        Box out;
        const qreal signWidth = sign.width;
        const qreal upperBaseline = -sign.ascent + em(style) * 0.22;
        const qreal lowerBaseline = sign.descent + em(style) * 0.10;
        out.add(std::move(sign), 0);
        if (definite) {
            out.add(bound(args[args.size() - 1], style.scriptStyle()), signWidth, upperBaseline);
            const qreal x = signWidth - std::min(signWidth, std::max(correction, em(style) * 0.12));
            out.add(bound(args[args.size() - 2], style.scriptStyle()), x, lowerBaseline);
        }
        out.add(operatorBody(body, style), out.width + em(style) * 0.15);
        out.add(text(QStringLiteral("d"), style), out.width + em(style) * 0.17);
        out.add(render(variable, style), out.width + em(style) * 0.035);
        return out;
    }

    Box derivative(const QList<Expression>& args, Style style) const
    {
        const Expression& body = args[0];
        const bool explicitVariable = args.size() == 3
            || (args.size() == 2 && isCalculusVariable(ungroup(args[1]), m_evaluator));
        const bool hasOrder = args.size() == 3 || (args.size() == 2 && !explicitVariable);
        const Expression variable = calculusVariable(body, explicitVariable ? &args[1] : nullptr, m_evaluator);
        const Style inner = style.fractionStyle();
        Box numerator = text(QStringLiteral("d"), inner);
        Box denominator = render(variable, inner);
        if (hasOrder) {
            Box order = render(ungroup(args.constLast()), inner.scriptStyle());
            numerator = scripts(std::move(numerator), order, {}, inner);
            denominator = scripts(std::move(denominator), std::move(order), {}, inner);
        }
        Box differential = text(QStringLiteral("d"), inner);
        differential.add(std::move(denominator), differential.width + em(inner) * 0.035);
        Box out = fraction(std::move(numerator), std::move(differential), style);
        out.add(operatorBody(body, style), out.width + em(style) * 0.15);
        return out;
    }

    Box limit(const QList<Expression>& args, Style style) const
    {
        const auto limit = limitArguments(args, m_evaluator);
        if (!limit)
            return {};

        const Style inner = style.scriptStyle();
        Box variable = render(limit->variable, inner);
        Box point = bound(args[limit->pointIndex], inner);
        if (!limit->direction.isEmpty())
            point = scripts(std::move(point), text(limit->direction, inner.scriptStyle()), {}, inner);
        Box approach = join(std::move(variable), QString(UnicodeChars::RightwardsArrow), std::move(point),
                            em(inner) * 0.14, inner);
        Box out = stack(text(QStringLiteral("lim"), style), {}, std::move(approach), style);
        out.add(operatorBody(args[0], style), out.width + em(style) * 0.15);
        return out;
    }

    Box indexed(QChar symbol, const QList<Expression>& args, Style style) const
    {
        const Style inner = style.scriptStyle();
        Box lower = join(identifier(QStringLiteral("n"), inner), QString(MathDsl::Equals), bound(args[0], inner),
                         em(inner) * 0.12, inner);
        Box out = stack(bigOperator(symbol, style), bound(args[1], inner), std::move(lower), style);
        out.add(operatorBody(args[2], style), out.width + em(style) * 0.15);
        return out;
    }

    Box call(const Expression& expr, Style style) const
    {
        const CallType type = callType(expr);
        const QList<Expression>& args = expr.children;
        const auto argument = [&](int index, Style argumentStyle) {
            return index < args.size() ? render(ungroup(args[index]), argumentStyle) : missing(argumentStyle);
        };
        Box out;
        if (type == CallType::List)
            return list(expr, style);
        if (type == CallType::SquareRoot || type == CallType::CubeRoot) {
            Box degree = type == CallType::CubeRoot ? text(QString(MathDsl::Dig3), {false, 2}) : Box{};
            out = radical(argument(0, style), std::move(degree), style);
        } else if (type == CallType::Root) {
            out = radical(argument(1, style), argument(0, {false, 2}), style);
        } else if (type == CallType::Hypot) {
            out = radical(render(hypotRadicand(args), style), {}, style);
        } else if (type == CallType::Exponential) {
            out = scripts(identifier(QStringLiteral("e"), style), argument(0, style.scriptStyle()), {}, style);
        } else if (type == CallType::Absolute || type == CallType::Norm) {
            const QChar bar = type == CallType::Absolute ? UnicodeChars::VerticalLine : UnicodeChars::DoubleVerticalLine;
            out = delimit(argument(0, style), bar, bar, expr.closed, style);
            return out;
        } else if (type == CallType::Integral) {
            out = integral(args, style);
        } else if (type == CallType::Derivative) {
            out = derivative(args, style);
        } else if (type == CallType::Limit) {
            out = limit(args, style);
        } else if (type == CallType::Summation || type == CallType::Product) {
            out = indexed(largeOperatorSymbol(type), args, style);
        }
        if (out.width > 0) {
            if (!expr.closed && !std::any_of(args.begin(), args.end(), hasMissingPart))
                out.add(missing(style), out.width + em(style) * 0.09);
            return out;
        }

        const QChar letter = functionSymbol(expr);
        Box head = text(letter.isNull() ? typesetFunctionName(expr) : mathItalic(QString(letter)), style);
        int firstArgument = 0;
        qreal gap = em(style) * 0.04;
        if (type == CallType::ListSum || type == CallType::ListProduct) {
            head = bigOperator(largeOperatorSymbol(type), style);
            gap = em(style) * 0.08;
        } else if (type == CallType::Log) {
            head = scripts(text(QStringLiteral("log"), style), {}, argument(0, style.scriptStyle()), style);
            firstArgument = 1;
        } else if (type == CallType::Log2 || type == CallType::Log10) {
            head = scripts(text(QStringLiteral("log"), style), {},
                           text(type == CallType::Log2 ? QString(MathDsl::Dig2) : QStringLiteral("10"),
                                style.scriptStyle()), style);
        }
        Box result;
        result.add(std::move(head), 0);
        result.add(delimit(arguments(args.mid(firstArgument), style), MathDsl::GroupStart, MathDsl::GroupEnd,
                           expr.closed, style),
                   result.width + gap);
        return result;
    }

    const Evaluator& m_evaluator;
    const MathFace& m_face;
    const bool m_outlineGlyphs;
    std::array<QFont, 3> m_textFonts;
    std::array<QRawFont, 3> m_glyphFonts;
};

} // namespace

struct Layout::Data
{
    Box box;
};

Layout::Layout(const QStringList& lines, const Evaluator& evaluator, const QFont& fallback, int pixelSize,
               Lines kind)
    : m_data(std::make_unique<Data>())
{
    if (lines.isEmpty())
        return;
    const bool outlineGlyphs = kind == Lines::Typed
        && QGuiApplication::platformName().startsWith(QLatin1String("wayland"));
    const Typesetter typesetter(evaluator, fallback, pixelSize, outlineGlyphs);
    std::vector<Box> rows;
    if (kind == Lines::Typed) {
        for (const QString& line : lines)
            rows.push_back(typesetter.render(parse(line, evaluator)));
    } else {
        rows = typesetter.calculation(parseCalculation(lines, evaluator), kind == Lines::InlineCalculation);
    }
    qreal width = 0;
    for (const Box& row : rows)
        width = std::max(width, row.width);
    for (Box& row : rows) {
        // Typed lines are centered. The rows of a calculation start at the
        // left, so that their signs line up.
        const qreal x = kind == Lines::Typed ? (width - row.width) / 2 : 0;
        const qreal gap = m_data->box.children.empty() ? 0 : pixelSize * 0.35;
        const qreal baseline = m_data->box.descent + gap + row.ascent;
        m_data->box.add(std::move(row), x, baseline);
    }
}

Layout::~Layout() = default;

QSizeF Layout::size() const
{
    return {m_data->box.width, m_data->box.height()};
}

void Layout::paint(QPainter& painter, QPointF topLeft) const
{
    m_data->box.paint(painter, topLeft + QPointF(0, m_data->box.ascent));
}

bool hasMathFont()
{
    return mathFace().raw.isValid();
}

} // namespace MathPreview
