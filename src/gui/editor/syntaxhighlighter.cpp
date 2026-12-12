// SPDX-FileCopyrightText: 2009-2010, 2013-2016, 2018, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/editor/syntaxhighlighter.h"
#include "gui/theme/startupappearance.h"

#include "core/evaluator/evaluator.h"
#include "core/evaluator/functions.h"
#include "base/mathdsl.h"
#include "core/format/numberformatter.h"
#include "core/settings/settings.h"

#include <QPlainTextEdit>
#include <QFontMetricsF>
#include <QTextDocument>
#include <QTextDocumentFragment>

#include <utility>

static const constexpr auto DefaultColorSchemeName = "Terminal";

static QString textNormalizedForHighlighting(QString text)
{
    static const QHash<QChar, QChar> superscriptToAscii {
        {MathDsl::PowNeg, MathDsl::SubOpAl1}, // ⁻ SUPERSCRIPT MINUS.
        {MathDsl::Pow0, QLatin1Char('0')}, // ⁰
        {MathDsl::Pow1, QLatin1Char('1')}, // ¹
        {MathDsl::Pow2, QLatin1Char('2')}, // ²
        {MathDsl::Pow3, QLatin1Char('3')}, // ³
        {MathDsl::Pow4, QLatin1Char('4')}, // ⁴
        {MathDsl::Pow5, QLatin1Char('5')}, // ⁵
        {MathDsl::Pow6, QLatin1Char('6')}, // ⁶
        {MathDsl::Pow7, QLatin1Char('7')}, // ⁷
        {MathDsl::Pow8, QLatin1Char('8')}, // ⁸
        {MathDsl::Pow9, QLatin1Char('9')}, // ⁹
    };

    for (QChar& ch : text) {
        const QChar replacement = superscriptToAscii.value(ch, QChar::Null);
        if (!replacement.isNull())
            ch = replacement;
    }
    return text;
}

static bool isSuperscriptExponentChar(QChar ch)
{
    return ch == MathDsl::PowNeg || MathDsl::isSuperscriptDigit(ch);
}

static bool hasSuperscriptExponent(const QString& tokenText)
{
    for (const QChar ch : tokenText) {
        if (isSuperscriptExponentChar(ch))
            return true;
    }
    return false;
}

static QString stripTrailingAsciiDigits(QString text)
{
    while (!text.isEmpty() && text.at(text.size() - 1).isDigit())
        text.chop(1);
    return text;
}




SyntaxHighlighter::SyntaxHighlighter(QPlainTextEdit* edit, bool inputEditor)
    : QSyntaxHighlighter(edit)
    , m_evaluator(Evaluator::instance())
    , m_inputEditor(inputEditor)
{
    StartupDiagnostics::Scope timing("Initialize syntax highlighter");
    setDocument(edit->document());
    update();
}

const Evaluator* SyntaxHighlighter::evaluator() const
{
    return m_evaluator ? m_evaluator : Evaluator::instance();
}

void SyntaxHighlighter::setEvaluator(const Evaluator* evaluator)
{
    StartupDiagnostics::AppearanceScope timing("Bind syntax highlighter evaluator", parent());
    m_evaluator = evaluator ? evaluator : Evaluator::instance();
    {
        StartupDiagnostics::AppearanceScope highlightTiming(
            m_inputEditor ? "Highlight editor document" : "Highlight result document", parent());
        rehighlight();
    }
}

void SyntaxHighlighter::setColorScheme(ColorScheme&& colorScheme) {
    m_colorScheme = colorScheme;
    m_colorFormats.clear();
}

QTextCharFormat SyntaxHighlighter::format(int position) const
{
    return QSyntaxHighlighter::format(m_formatOffset + position);
}

void SyntaxHighlighter::setFormat(int start, int count, const QTextCharFormat& format)
{
    if (m_formatEnd >= 0)
        count = qMin(count, m_formatEnd - m_formatOffset - start);
    if (count > 0)
        QSyntaxHighlighter::setFormat(m_formatOffset + start, count, format);
}

void SyntaxHighlighter::setFormat(int start, int count, const QColor& color)
{
    if (count <= 0)
        return;
    for (const auto& cached : std::as_const(m_colorFormats)) {
        if (cached.first == color) {
            setFormat(start, count, cached.second);
            return;
        }
    }
    QTextCharFormat format;
    format.setForeground(color);
    m_colorFormats.append(qMakePair(color, format));
    setFormat(start, count, format);
}

void SyntaxHighlighter::highlightBlock(const QString& text)
{
    if (text.isEmpty() || m_paused)
        return;
    const SyntaxHighlightBlockData* blockData =
        dynamic_cast<SyntaxHighlightBlockData*>(currentBlockUserData());
    if (blockData && !blockData->segments.isEmpty()) {
        // A calculation on one row: highlight each part as its own line.
        setFormat(0, text.length(), colorForRole(ColorScheme::Number));
        const bool syntaxHighlighting = Settings::instance()->syntaxHighlighting;
        for (const SyntaxHighlightBlockData::Segment& segment : blockData->segments) {
            const int start = qBound(0, segment.start, int(text.length()));
            const int length = qBound(0, segment.length, int(text.length()) - start);
            if (length == 0)
                continue;
            if (segment.kind == SyntaxHighlightBlockData::Segment::Comment) {
                if (syntaxHighlighting)
                    setFormat(start, length, colorForRole(ColorScheme::Comment));
                continue;
            }
            m_formatOffset = start;
            m_formatEnd = start + length;
            const QString segmentText = text.mid(start, length);
            highlightSyntaxBlock(segmentText);
            spaceDigitGroups(segmentText);
            m_formatOffset = 0;
            m_formatEnd = -1;
        }
        return;
    }
    highlightSyntaxBlock(text);
    spaceDigitGroups(text);
    if (m_inputEditor) {
        if (Settings::instance()->inputDigitGrouping)
            groupInputDigits(text);

        for (const auto& ambiguity : evaluator()->bareUnitAmbiguities(text)) {
            QTextCharFormat underlined = format(ambiguity.start);
            underlined.setUnderlineStyle(QTextCharFormat::WaveUnderline);
            underlined.setToolTip(ambiguity.message());
            setFormat(ambiguity.start, ambiguity.length, underlined);
        }
    }
}

static void setDigitGroupSpacing(QTextCharFormat& format, int percent)
{
    // Relative to the width of the space, so it follows every font size.
    format.setFontLetterSpacingType(QFont::PercentageSpacing);
    format.setFontLetterSpacing(percent);
}

void SyntaxHighlighter::spaceDigitGroups(const QString& text)
{
    const int percent = Settings::instance()->digitGroupSpacingPercent();
    if (percent == 100)
        return;
    // Numbers in comments are prose.
    for (int pos : NumberFormatter::digitGroupSpaces(text.section(MathDsl::CommentSep, 0, 0))) {
        QTextCharFormat spaceFormat = format(pos);
        setDigitGroupSpacing(spaceFormat, percent);
        setFormat(pos, 1, spaceFormat);
    }
}

void SyntaxHighlighter::spaceDigitGroups(QTextDocument* document)
{
    const int percent = Settings::instance()->digitGroupSpacingPercent();
    if (percent == 100)
        return;
    QTextCharFormat spaceFormat;
    setDigitGroupSpacing(spaceFormat, percent);
    QTextCursor cursor(document);
    for (QTextBlock block = document->firstBlock(); block.isValid(); block = block.next()) {
        for (int pos : NumberFormatter::digitGroupSpaces(block.text())) {
            cursor.setPosition(block.position() + pos);
            cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
            cursor.mergeCharFormat(spaceFormat);
        }
    }
}

void SyntaxHighlighter::groupInputDigits(const QString& text)
{
    // Keep the user's expression intact. For example, typing "1000" leaves
    // four characters in the document even when it appears as "1,000".
    // QSyntaxHighlighter formats belong to the text layout, not to an edit of
    // the document, so grouping creates no cursor stops or undo commands.
    // Copying, saving and evaluation still use the original expression.
    const Settings* settings = Settings::instance();
    const QString separator = settings->digitGroupingSeparator();
    const qreal separatorWidth = QFontMetricsF(document()->defaultFont()).horizontalAdvance(separator)
        * settings->digitGroupSpacingPercent() / 100;
    const auto groupPart = [this, &separator, separatorWidth](int start, int end, int groupSize, bool fractional) {
        for (int boundary : NumberFormatter::digitGroupingPositions(end - start, groupSize, fractional)) {
            // Reserve the separator's width after the preceding digit. Qt uses
            // this width for wrapping and cursor placement. Store the glyph as
            // a format property so Editor can paint it inside that gap.
            const int pos = start + boundary - 1;
            QTextCharFormat fmt = format(pos);
            fmt.setFontLetterSpacingType(QFont::AbsoluteSpacing);
            fmt.setFontLetterSpacing(separatorWidth);
            fmt.setProperty(InputDigitSeparator, separator);
            setFormat(pos, 1, fmt);
        }
    };
    const Tokens tokens = evaluator()->scan(textNormalizedForHighlighting(text));
    for (const Token& token : tokens) {
        if (token.type() != Token::stxNumber)
            continue;

        int start = token.pos();
        const int limit = qMin(text.size(), start + token.size());
        if (start < 0 || start >= limit)
            continue;
        while (start < limit && text.at(start).isSpace())
            ++start;

        int base = 10;
        if (start < limit && text.at(start) == MathDsl::HexPrefixAl1) {
            base = 16;
            ++start;
        } else if (start + 1 < limit && text.at(start) == QLatin1Char('0')) {
            const QChar prefix = text.at(start + 1).toLower();
            if (prefix == QLatin1Char('x')) base = 16;
            else if (prefix == QLatin1Char('b')) base = 2;
            else if (prefix == QLatin1Char('o')) base = 8;
            if (base != 10 || prefix == QLatin1Char('d'))
                start += 2;
        }

        const auto isDigit = [base](QChar ch) {
            ch = ch.toLower();
            const int digit = ch >= QLatin1Char('0') && ch <= QLatin1Char('9')
                ? ch.unicode() - '0'
                : ch >= QLatin1Char('a') && ch <= QLatin1Char('f')
                    ? ch.unicode() - 'a' + 10 : -1;
            return digit >= 0 && digit < base;
        };
        int end = start;
        while (end < limit && isDigit(text.at(end)))
            ++end;

        // Leave manually spaced groups alone rather than adding separators twice.
        int next = end;
        while (next < limit && (text.at(next).isSpace() || text.at(next) == QLatin1Char('_')))
            ++next;
        if (next > end && next < limit && isDigit(text.at(next)))
            continue;

        // Multiple dots or commas include grouping marks. Keep the typed
        // punctuation instead of painting the first mark as a decimal point.
        const QString sourceNumber = text.mid(start, limit - start);
        if (sourceNumber.count(MathDsl::DotSep) + sourceNumber.count(MathDsl::CommaSep) > 1)
            continue;

        const int groupSize = base == 2 || base == 16 ? 4 : 3;
        if (end < limit && QString(text.at(end)) == separator) {
            // A pasted number may already contain the selected grouping marks.
            // Do not mistake those marks for an alternate decimal separator.
            QString mantissa = sourceNumber.trimmed();
            if (base == 10) {
                const int exponentPos = mantissa.indexOf(RegExpPatterns::decimalExponentSuffix());
                if (exponentPos >= 0)
                    mantissa.truncate(exponentPos);
            }
            const QString tail = mantissa.mid(end - start + 1);
            bool groupedTail = base == 10 ? NumberFormatter::isSingleGroupedInteger(mantissa)
                : tail.size() == groupSize && end - start <= groupSize;
            for (QChar ch : tail)
                groupedTail = groupedTail && isDigit(ch);
            if (groupedTail || tail.contains(QChar(settings->decimalSeparator()))
                    || tail.contains(separator))
                continue;
        }
        groupPart(start, end, groupSize, false);
        if (end < limit && Evaluator::isRadixChar(text.at(end))) {
            const int fractionalStart = end + 1;
            int fractionalEnd = fractionalStart;
            while (fractionalEnd < limit && isDigit(text.at(fractionalEnd)))
                ++fractionalEnd;
            groupPart(fractionalStart, fractionalEnd, groupSize, true);
        }
    }
}

void SyntaxHighlighter::highlightSyntaxBlock(const QString& text)
{
    // Default color for the text
    setFormat(0, text.length(), colorForRole(ColorScheme::Number));

    if (!Settings::instance()->syntaxHighlighting)
        return;

    if (text.startsWith(MathDsl::Equals) || text.startsWith(MathDsl::Approximate)) {
        setFormat(0, 1, colorForRole(ColorScheme::Operator));
        setFormat(1, text.length(), colorForRole(ColorScheme::Result));
        return;
    }

    int questionMarkIndex = text.indexOf(MathDsl::CommentSep);
    if (questionMarkIndex != -1)
        setFormat(questionMarkIndex, text.length(), colorForRole(ColorScheme::Comment));

    const QString normalizedText = textNormalizedForHighlighting(text);
    Tokens tokens = evaluator()->scan(normalizedText);
    const QStringList functionNames = tokens.isEmpty()
        ? QStringList() : FunctionRepo::instance()->getIdentifiers();
    int unitBracketDepth = 0;

    for (int i = 0; i < tokens.count(); ++i) {
        const Token& token = tokens.at(i);
        const QString tokenText = token.text().toLower();
        QColor color;
        const bool insideUnitBrackets = unitBracketDepth > 0;

        switch (token.type()) {
        case Token::stxNumber:
        case Token::stxUnknown:
            color = colorForRole(ColorScheme::Number);
            if (insideUnitBrackets)
                color = colorForRole(ColorScheme::Unit);
            // TODO: color thousand separators differently? It might help troubleshooting issues
            break;

        case Token::stxOperator:
            color = colorForRole(ColorScheme::Operator);
            if (insideUnitBrackets)
                color = colorForRole(ColorScheme::Unit);
            break;

        case Token::stxSep:
            color = colorForRole(ColorScheme::Separator);
            if (insideUnitBrackets)
                color = colorForRole(ColorScheme::Unit);
            break;

        case Token::stxOpenPar:
        case Token::stxClosePar:
            color = colorForRole(ColorScheme::Parens);
            if (token.text() == QString(MathDsl::UnitStart)
                    || token.text() == QString(MathDsl::UnitEnd))
                color = colorForRole(ColorScheme::Unit);
            break;

        case Token::stxVariableIdentifier:
            color = colorForRole(ColorScheme::Variable);
            break;
        case Token::stxIdentifier:
            color = colorForRole(ColorScheme::Variable);
            if (evaluator()->hasUserFunction(token.text())
                || functionNames.contains(tokenText, Qt::CaseInsensitive))
                color = colorForRole(ColorScheme::Function);
            else if (i + 1 < tokens.count()
                     && tokens.at(i + 1).type() == Token::stxOpenPar
                     && token.pos() >= 0
                     && token.pos() + token.size() <= text.size()) {
                const QString originalTokenText = text.mid(token.pos(), token.size());
                if (hasSuperscriptExponent(originalTokenText)) {
                    const QString baseName = stripTrailingAsciiDigits(token.text());
                    if (evaluator()->hasUserFunction(baseName)
                        || functionNames.contains(baseName.toLower(), Qt::CaseInsensitive)) {
                        color = colorForRole(ColorScheme::Function);
                    }
                }
            }
            break;

        case Token::stxUnitIdentifier:
            color = colorForRole(ColorScheme::Unit);
            break;

        default:
            break;
        };

        setFormat(token.pos(), token.size(), color);
        if ((token.type() == Token::stxIdentifier
             || token.type() == Token::stxUnitIdentifier)
                && token.pos() >= 0
                && token.pos() + token.size() <= text.size()) {
            const QString originalTokenText = text.mid(token.pos(), token.size());
            for (int j = 0; j < originalTokenText.size(); ++j) {
                if (isSuperscriptExponentChar(originalTokenText.at(j)))
                    setFormat(token.pos() + j, 1, token.type() == Token::stxUnitIdentifier
                        ? colorForRole(ColorScheme::Unit)
                        : colorForRole(ColorScheme::Number));
            }
        }

        if (token.type() == Token::stxOpenPar
                && token.text() == QString(MathDsl::UnitStart))
            ++unitBracketDepth;
        else if (token.type() == Token::stxClosePar
                && token.text() == QString(MathDsl::UnitEnd))
            unitBracketDepth = qMax(0, unitBracketDepth - 1);
    }

    for (int i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        if (ch == MathDsl::ListStart || ch == MathDsl::ListEnd)
            setFormat(i, 1, colorForRole(ColorScheme::List));
    }
}

void SyntaxHighlighter::update()
{
    StartupDiagnostics::AppearanceScope timing("Update syntax highlighter", parent());
    updateColorScheme();

    QColor backgroundColor = colorForRole(ColorScheme::Background);
    QWidget* parentWidget = static_cast<QWidget*>(parent());
    QPalette pal = parentWidget->palette();
    pal.setColor(QPalette::Active, QPalette::Base, backgroundColor);
    pal.setColor(QPalette::Inactive, QPalette::Base, backgroundColor);
    StartupDiagnostics::setAppearancePalette(parentWidget, pal);

    {
        StartupDiagnostics::AppearanceScope highlightTiming(
            m_inputEditor ? "Highlight editor document" : "Highlight result document", parent());
        rehighlight();
    }
}

void SyntaxHighlighter::updateColorScheme()
{
    const Settings* settings = Settings::instance();
    const QString name = settings->colorScheme;
    if (name == QLatin1String("Custom")) {
        const QJsonDocument customDoc = QJsonDocument::fromJson(settings->customColorSchemeJson.toUtf8());
        ColorScheme customScheme(customDoc);
        if (customScheme.isValid())
            setColorScheme(std::move(customScheme));
        else
            setColorScheme(ColorScheme::loadByName(DefaultColorSchemeName));
    } else {
        setColorScheme(ColorScheme::loadByName(name));
    }
}

// Original code snippet from StackOverflow.
// http://stackoverflow.com/questions/15280452/how-can-i-get-highlighted-text-from-a-qsyntaxhighlighter-into-an-html-string
void SyntaxHighlighter::asHtml(QString& html)
{
    // Create a new document from all the selected text document.
    QTextCursor cursor(document());
    cursor.select(QTextCursor::Document);
    QTextDocument* tempDocument(new QTextDocument);
    Q_ASSERT(tempDocument);
    QTextCursor tempCursor(tempDocument);

    tempCursor.insertFragment(cursor.selection());
    tempCursor.select(QTextCursor::Document);
    // Set the default foreground for the inserted characters.
    QTextCharFormat textfmt = tempCursor.charFormat();
    textfmt.setForeground(Qt::gray);
    tempCursor.setCharFormat(textfmt);

    // Apply the additional formats set by the syntax highlighter
    const QTextBlock firstBlock = document()->findBlock(cursor.selectionStart());
    const QTextBlock endBlock = document()->findBlock(cursor.selectionEnd()).next();
    const int selectionStart = cursor.selectionStart();
    const int endOfDocument = tempDocument->characterCount() - 1;
    for(QTextBlock current = firstBlock; current.isValid() && current != endBlock; current = current.next()) {
        const QTextLayout* layout(current.layout());

        foreach(const QTextLayout::FormatRange &range, layout->formats()) {
            const int start = current.position() + range.start - selectionStart;
            const int end = start + range.length;
            if(end <= 0 || start >= endOfDocument)
                continue;
            tempCursor.setPosition(qMax(start, 0));
            tempCursor.setPosition(qMin(end, endOfDocument), QTextCursor::KeepAnchor);
            tempCursor.setCharFormat(range.format);
        }
    }

    // Reset the user states since they are not interesting
    for(QTextBlock block = tempDocument->begin(); block.isValid(); block = block.next())
        block.setUserState(-1);

    // Make sure the text appears pre-formatted, and set the background we want.
    tempCursor.select(QTextCursor::Document);
    QTextBlockFormat blockFormat = tempCursor.blockFormat();
    blockFormat.setNonBreakableLines(true);
    blockFormat.setBackground(colorForRole(ColorScheme::Background));
    tempCursor.setBlockFormat(blockFormat);

    // Finally retreive the syntax higlighted and formatted html.
    html = tempCursor.selection().toHtml();
    delete tempDocument;

    // Inject CSS, so to avoid a white margin
    html.replace("<head>", QString("<head> <style> body {background-color: %1;}</style>")
                                    .arg(colorForRole(ColorScheme::Background).name()));
}
