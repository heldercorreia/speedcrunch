// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/mathpreviewlayout.h"

#include "core/evaluator.h"
#include "core/mathdsl.h"
#include "core/symboliccalculus.h"
#include "gui/mathpreviewexpression.h"

#include <QFontDatabase>
#include <QFontMetricsF>
#include <QGlyphRun>
#include <QPainter>
#include <QPainterPath>
#include <QRawFont>
#include <QRegularExpression>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

namespace MathPreview {
namespace {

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
        : raw(QStringLiteral(":/fonts/STIXTwoMath-Regular.otf"), 32, QFont::PreferNoHinting)
        , table(raw.fontTable("MATH"))
        , constants(u16(4))
        , variants(u16(8))
    {
        const int id = QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/STIXTwoMath-Regular.otf"));
        const QStringList families = QFontDatabase::applicationFontFamilies(id);
        if (!families.isEmpty())
            family = families.constFirst();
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
            code = 0x210e;
        else if (code >= 'a' && code <= 'z')
            code += 0x1d44e - 'a';
        else if (code >= 'A' && code <= 'Z')
            code += 0x1d434 - 'A';
        else if (code >= 0x03b1 && code <= 0x03c9)
            code += 0x1d6fc - 0x03b1;
        else if (code >= 0x0391 && code <= 0x03a9)
            code += 0x1d6e2 - 0x0391;
        result += QString::fromUcs4(&code, 1);
    }
    return result;
}

const Expression& ungroup(const Expression& expr)
{
    if (expr.kind == Expression::Group && expr.closed && expr.children.size() == 1)
        return ungroup(expr.children.constFirst());
    return expr;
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
    Typesetter(const Evaluator& evaluator, const QFont& fallback, int pixelSize)
        : m_evaluator(evaluator)
        , m_face(mathFace())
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
            return delimit(arguments(expr.children, style), "(", ")", expr.closed, style);
        case Expression::Unit:
            return delimit(arguments(expr.children, style), "[", "]", expr.closed, style);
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
        box.glyphs.setRawFont(font);
        box.glyphs.setGlyphIndexes(glyphs);
        box.glyphs.setPositions(positions);
        box.glyphTransform.scale(scaleX, scaleY);
        box.inkOffset = -std::min<qreal>(0, ink.left()) * scaleX;
        box.width = std::max(ink.right(), width) * scaleX + box.inkOffset;
        box.ascent = std::max<qreal>(0, -ink.top() * scaleY);
        box.descent = std::max<qreal>(0, ink.bottom() * scaleY);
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

    Box verticalGlyph(const QString& symbol, qreal height, Style style,
                      qreal* italicCorrection = nullptr) const
    {
        const QRawFont& font = m_glyphFonts[style.script];
        quint32 glyph = font.glyphIndexesForString(symbol).value(0);
        if (!glyph)
            return text(symbol, style);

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
        Box glyph = text(QStringLiteral("□"), style.scriptStyle());
        Box box;
        const qreal y = centerOnAxis(glyph, style);
        box.add(std::move(glyph), em(style) * 0.06, y);
        box.width += em(style) * 0.06;
        return box;
    }

    Box identifier(const QString& name, Style style) const
    {
        if (name == QLatin1String("pi") && m_evaluator.isBuiltInVariable(name))
            return text(mathItalic(QStringLiteral("π")), style);
        if (name == QLatin1String("ans") || FunctionRepo::instance()->find(name))
            return text(name, style);
        return text(mathItalic(name), style);
    }

    Box number(const QString& spelling, Style style) const
    {
        static const QRegularExpression scientific(
            QStringLiteral(R"(^([0-9.,_\s]+)[eE]([+−-]?[0-9]+)$)"));
        const auto match = scientific.match(spelling);
        if (!match.hasMatch())
            return text(spelling, style);
        QString exponent = match.captured(2);
        exponent.replace(MathDsl::SubOpAl1, MathDsl::SubOp);
        Box out = text(match.captured(1), style);
        const qreal gap = em(style) * 0.17;
        out.add(text(QStringLiteral("×"), style), out.width + gap);
        out.add(scripts(text(QStringLiteral("10"), style), text(exponent, style.scriptStyle()), {}, style),
                out.width + gap);
        return out;
    }

    QString operatorText(const Expression& expr) const
    {
        switch (operation(expr)) {
        case Token::Subtraction:
            return QString(MathDsl::SubOp);
        case Token::UnitConversion:
            return QString(MathDsl::TransOp);
        default:
            return expr.text;
        }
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

    Box delimit(Box body, const QString& leftMark, const QString& rightMark,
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
        Box sign = verticalGlyph(QStringLiteral("√"), body.height() + gap + thickness, style);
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
                out.add(text(QStringLiteral(";"), style), out.width);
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
            const Style child = style.fractionStyle();
            const Expression& typedDenominator = right.kind == Expression::Prefix ? right.children[0] : right;
            if (typedDenominator.kind != Expression::Quantity)
                return fraction(render(ungroup(left), child), render(ungroup(right), child), style);

            // A unit on an ungrouped divisor can apply to the quotient.
            const Expression& value = ungroup(left);
            const bool signedLiteral = value.kind == Expression::Prefix
                && (operation(value) == Token::Addition || operation(value) == Token::Subtraction)
                && ungroup(value.children.constFirst()).kind == Expression::Number;
            if (value.kind == Expression::Number || signedLiteral) {
                Box denominator = render(typedDenominator.children[0], child);
                if (right.kind == Expression::Prefix) {
                    Box sign = text(operatorText(right), child);
                    sign.add(std::move(denominator), sign.width);
                    denominator = std::move(sign);
                }
                Box out = fraction(render(value, child), std::move(denominator), style);
                out.add(render(typedDenominator.children[1], style), out.width + em(style) * 0.11);
                return out;
            }
            return join(render(left, style), QStringLiteral("/"), render(right, style), em(style) * 0.13, style);
        }
        if (op == Token::Exponentiation) {
            Box base = render(left, style);
            if (left.kind == Expression::Call && isLargeOperator(left))
                base = delimit(std::move(base), "(", ")", true, style);
            return scripts(std::move(base), render(ungroup(right), style.scriptStyle()), {}, style);
        }

        QString symbol = operatorText(expr);
        qreal gap = em(style) * 0.19;
        if (expr.text.isEmpty())
            gap = em(style) * 0.09;
        else if (op == Token::Multiplication) {
            symbol = left.kind == Expression::Number && right.kind == Expression::Number
                ? QString(MathDsl::MulCrossOp) : QString(MathDsl::MulDotOp);
            gap = em(style) * 0.13;
        }
        return join(render(left, style), symbol, render(right, style), gap, style);
    }

    Box list(const Expression& expr, Style style) const
    {
        const auto& rows = expr.children;
        const int columns = rows.isEmpty() ? 0 : rows.constFirst().children.size();
        const bool matrix = columns > 0 && std::all_of(rows.begin(), rows.end(), [columns](const Expression& row) {
            return row.kind == Expression::List && row.closed && row.children.size() == columns;
        });
        if (!matrix)
            return delimit(arguments(rows, style), "{", "}", expr.closed, style);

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
        return delimit(std::move(body), "[", "]", expr.closed, style);
    }

    QString functionName(const Expression& expr) const
    {
        const Function* function = FunctionRepo::instance()->find(expr.text);
        return function ? function->identifier() : expr.text;
    }

    bool isLargeOperator(const Expression& expr) const
    {
        const QString name = functionName(expr);
        return name == QLatin1String("diff") || name == QLatin1String("integrate")
            || name == QLatin1String("lim") || name == QLatin1String("summation");
    }

    bool isVariable(const Expression& expr) const
    {
        return expr.kind == Expression::Identifier && expr.text != QLatin1String("ans")
            && expr.text != QString(UnicodeChars::Infinity) && !m_evaluator.isBuiltInVariable(expr.text)
            && !FunctionRepo::instance()->find(expr.text) && !m_evaluator.hasUserFunction(expr.text);
    }

    void collectVariables(const Expression& expr, QSet<QString>& names) const
    {
        if (isVariable(expr))
            names.insert(expr.text);
        for (const Expression& child : expr.children)
            collectVariables(child, names);
    }

    Expression variableFor(const Expression& body, const Expression* specified, bool defaultToX) const
    {
        if (specified)
            return ungroup(*specified);
        QSet<QString> names;
        collectVariables(body, names);
        if (names.size() == 1)
            return {Expression::Identifier, *names.constBegin(), {}};
        if (names.isEmpty() && defaultToX)
            return {Expression::Identifier, QStringLiteral("x"), {}};
        return {Expression::Missing, {}, {}};
    }

    Box bound(const Expression& value, Style style) const
    {
        const Expression& expr = ungroup(value);
        if (expr.kind == Expression::Identifier && SymbolicCalculus::isNamedInfinity(expr.text)
            && !m_evaluator.hasVariable(expr.text))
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
        if (expr.kind == Expression::Binary) {
            const Token::Operator op = operation(expr);
            if (op != Token::Invalid && Token::precedence(op) <= Token::precedence(Token::Addition))
                body = delimit(std::move(body), "(", ")", true, style);
        }
        return body;
    }

    Box bigOperator(const QString& symbol, Style style, qreal* correction = nullptr) const
    {
        const qreal defaultHeight = (symbol == QLatin1String("∫") ? 1.65 : 1.20) * em(style);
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
        const Expression variable = variableFor(body, explicitVariable ? &args[1] : nullptr, true);
        qreal correction = 0;
        Box sign = bigOperator(QStringLiteral("∫"), style, &correction);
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
            || (args.size() == 2 && isVariable(ungroup(args[1])));
        const bool hasOrder = args.size() == 3 || (args.size() == 2 && !explicitVariable);
        const Expression variable = variableFor(body, explicitVariable ? &args[1] : nullptr, true);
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

    QString approachDirection(const Expression& value) const
    {
        const Expression& direction = ungroup(value);
        if (direction.kind == Expression::Number) {
            if (direction.text == QLatin1String("1"))
                return QStringLiteral("+");
            if (direction.text == QLatin1String("0"))
                return QStringLiteral("");
        }
        if (direction.kind == Expression::Prefix && ungroup(direction.children[0]).kind == Expression::Number
            && ungroup(direction.children[0]).text == QLatin1String("1"))
            return operatorText(direction);
        return {};
    }

    Box limit(const QList<Expression>& args, Style style) const
    {
        const Expression& body = args[0];
        bool hasVariable = args.size() == 4;
        QString direction;
        if (args.size() == 3) {
            const Expression& second = ungroup(args[1]);
            direction = approachDirection(args[2]);
            const bool unboundInfinity = SymbolicCalculus::isNamedInfinity(second.text)
                && !m_evaluator.hasVariable(second.text);
            hasVariable = isVariable(second) && !unboundInfinity;
            if (hasVariable && !direction.isNull()) {
                QSet<QString> names;
                collectVariables(body, names);
                if (names.size() <= 1 && !names.contains(second.text))
                    return {}; // The three-argument form is ambiguous.
            }
        }
        if (args.size() == 4)
            direction = approachDirection(args[3]);
        else if (hasVariable)
            direction = QStringLiteral("");
        if (direction.isNull() && (args.size() == 4 || (args.size() == 3 && !hasVariable)))
            return {};

        const Style inner = style.scriptStyle();
        Box variable = render(variableFor(body, hasVariable ? &args[1] : nullptr, true), inner);
        Box point = bound(args[hasVariable ? 2 : 1], inner);
        if (!direction.isEmpty())
            point = scripts(std::move(point), text(direction, inner.scriptStyle()), {}, inner);
        Box approach = join(std::move(variable), QStringLiteral("→"), std::move(point), em(inner) * 0.14, inner);
        Box out = stack(text(QStringLiteral("lim"), style), {}, std::move(approach), style);
        out.add(operatorBody(body, style), out.width + em(style) * 0.15);
        return out;
    }

    Box summation(const QList<Expression>& args, Style style) const
    {
        const Style inner = style.scriptStyle();
        Box lower = join(identifier(QStringLiteral("n"), inner), QStringLiteral("="), render(args[0], inner),
                         em(inner) * 0.12, inner);
        Box out = stack(bigOperator(QStringLiteral("∑"), style), render(args[1], inner), std::move(lower), style);
        out.add(operatorBody(args[2], style), out.width + em(style) * 0.15);
        return out;
    }

    Box call(const Expression& expr, Style style) const
    {
        const QString name = functionName(expr);
        const QList<Expression>& args = expr.children;
        const auto argument = [&](int index, Style argumentStyle) {
            return index < args.size() ? render(ungroup(args[index]), argumentStyle) : missing(argumentStyle);
        };
        Box out;
        if (name == QLatin1String("list"))
            return list(expr, style);
        if ((name == QLatin1String("sqrt") || name == QLatin1String("cbrt")) && args.size() <= 1) {
            Box degree = name == QLatin1String("cbrt") ? text(QStringLiteral("3"), {false, 2}) : Box{};
            out = radical(argument(0, style), std::move(degree), style);
        } else if (name == QLatin1String("root") && args.size() <= 2) {
            out = radical(argument(1, style), argument(0, {false, 2}), style);
        } else if (name == QLatin1String("exp") && args.size() <= 1) {
            out = scripts(identifier(QStringLiteral("e"), style), argument(0, style.scriptStyle()), {}, style);
        } else if ((name == QLatin1String("abs") || name == QLatin1String("norm")) && args.size() <= 1) {
            const QString bar = name == QLatin1String("abs") ? QStringLiteral("|") : QStringLiteral("‖");
            out = delimit(argument(0, style), bar, bar, expr.closed, style);
            return out;
        } else if (name == QLatin1String("integrate") && !args.isEmpty() && args.size() <= 4) {
            out = integral(args, style);
        } else if (name == QLatin1String("diff") && !args.isEmpty() && args.size() <= 3) {
            out = derivative(args, style);
        } else if (name == QLatin1String("lim") && args.size() >= 2 && args.size() <= 4) {
            out = limit(args, style);
        } else if (name == QLatin1String("summation") && args.size() == 3) {
            out = summation(args, style);
        }
        if (out.width > 0) {
            if (!expr.closed && !std::any_of(args.begin(), args.end(), hasMissingPart))
                out.add(missing(style), out.width + em(style) * 0.09);
            return out;
        }

        Box head = text(expr.text, style);
        int firstArgument = 0;
        if (name == QLatin1String("log") && args.size() == 2) {
            head = scripts(text(name, style), {}, argument(0, style.scriptStyle()), style);
            firstArgument = 1;
        } else if ((name == QLatin1String("log2") || name == QLatin1String("log10")) && args.size() == 1) {
            head = scripts(text(QStringLiteral("log"), style), {},
                           text(name.mid(3), style.scriptStyle()), style);
        }
        Box result;
        result.add(std::move(head), 0);
        result.add(delimit(arguments(args.mid(firstArgument), style), "(", ")", expr.closed, style),
                   result.width + em(style) * 0.04);
        return result;
    }

    const Evaluator& m_evaluator;
    const MathFace& m_face;
    std::array<QFont, 3> m_textFonts;
    std::array<QRawFont, 3> m_glyphFonts;
};

} // namespace

struct Layout::Data
{
    Box box;
};

Layout::Layout(const QStringList& lines, const Evaluator& evaluator, const QFont& fallback, int pixelSize)
    : m_data(std::make_unique<Data>())
{
    if (lines.isEmpty())
        return;
    const Typesetter typesetter(evaluator, fallback, pixelSize);
    std::vector<Box> rows;
    qreal width = 0;
    for (const QString& line : lines) {
        Box row = typesetter.render(parse(line, evaluator));
        width = std::max(width, row.width);
        rows.push_back(std::move(row));
    }
    for (Box& row : rows) {
        const qreal x = (width - row.width) / 2;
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

} // namespace MathPreview
