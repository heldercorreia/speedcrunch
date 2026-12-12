// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/display/resultdisplay.h"

#include "core/format/mathexport.h"
#include "core/format/mathpreviewexpression.h"
#include "base/regexpatterns.h"
#include "core/session/session.h"
#include "core/settings/settings.h"
#include "gui/editor/syntaxhighlighter.h"

#include <QLocale>
#include <QXmlStreamWriter>

#include <algorithm>

namespace {

QString xmlText(QString text)
{
    text.replace(RegExpPatterns::invalidXmlCharacter(), QString(QChar::ReplacementCharacter));
    return text;
}

QString stylesheet(const SyntaxHighlighter* theme, bool showSeparator)
{
    QString css = QStringLiteral(R"CSS(
body {
    box-sizing: border-box;
    max-width: 65rem;
    margin: 0 auto;
    padding: 1.5rem clamp(1rem, 4vw, 3rem);
    background: var(--background, white);
    color: var(--result, #181818);
    font: 1rem/1.5 system-ui, sans-serif;
}
h1 { margin: 0 0 1.25rem; font-size: 1.4rem; overflow-wrap: anywhere; }
article { padding: .75rem 0; }
math { margin: 0; font-size: 1.3em; }
.math-line { overflow: auto hidden; padding-block: .35rem; }
.comment { margin: .35rem 0; white-space: pre-wrap; overflow-wrap: anywhere; }
@media print {
    body { max-width: none; padding: 0; }
    article { break-inside: avoid; }
    .math-line { overflow: visible; }
}
)CSS");
    if (showSeparator) {
        css += QStringLiteral(R"CSS(article {
    border-block-start: 1px solid currentColor;
    border-color: color-mix(in srgb, currentColor 25%, transparent);
}
)CSS");
    }
    if (!theme)
        return css;

    css += QStringLiteral(":root {\n");
    for (const auto& role : ColorScheme::roleNames())
        css += QStringLiteral("    --") + role.first + QStringLiteral(": ")
            + theme->colorForRole(role.second).name() + QStringLiteral(";\n");
    css += QStringLiteral(R"CSS(}
.expression mn { color: var(--number); }
.expression mi { color: var(--variable); }
.expression mo { color: var(--operator); }
.expression .delimiter { color: var(--parens); }
.expression .function { color: var(--function); }
.expression .unit { color: var(--unit); }
.comment { color: var(--comment); }
)CSS");
    return css;
}

// The text of each comment without its ? marker, as in the PDF and LaTeX
// exports. Comments without any text are left out.
QStringList noteTexts(const QStringList& comments)
{
    QStringList notes;
    for (const QString& comment : comments) {
        QString note = MathPreview::noteText(comment);
        if (!note.isEmpty())
            notes.append(std::move(note));
    }
    return notes;
}

void writeComments(QXmlStreamWriter& writer, const QStringList& notes)
{
    for (const QString& note : notes) {
        writer.writeStartElement(QStringLiteral("p"));
        writer.writeAttribute(QStringLiteral("class"), QStringLiteral("comment"));
        writer.writeCharacters(xmlText(note));
        writer.writeEndElement();
    }
}

} // namespace

QString ResultDisplay::exportMathMl(bool useCurrentTheme) const
{
    if (!m_session)
        return {};

    const Settings& settings = *Settings::instance();
    const bool showComments = settings.exportComments != Settings::ExportComments::Hidden;
    const bool commentsAbove = settings.exportComments == Settings::ExportComments::Above;
    const bool showSeparator = settings.exportSeparator == Settings::ExportSeparator::On;

    QString html;
    QXmlStreamWriter writer(&html);
    writer.setAutoFormatting(true);
    writer.writeDTD(QStringLiteral("<!DOCTYPE html>"));
    writer.writeStartElement(QStringLiteral("html"));
    writer.writeAttribute(QStringLiteral("lang"), QLocale().bcp47Name());
    writer.writeStartElement(QStringLiteral("head"));
    writer.writeEmptyElement(QStringLiteral("meta"));
    writer.writeAttribute(QStringLiteral("charset"), QStringLiteral("utf-8"));
    writer.writeEmptyElement(QStringLiteral("meta"));
    writer.writeAttribute(QStringLiteral("name"), QStringLiteral("viewport"));
    writer.writeAttribute(QStringLiteral("content"), QStringLiteral("width=device-width, initial-scale=1"));
    const QString title = xmlText(m_session->name());
    writer.writeTextElement(QStringLiteral("title"), title);
    writer.writeTextElement(QStringLiteral("style"),
                            stylesheet(useCurrentTheme ? m_highlighter : nullptr, showSeparator));
    writer.writeEndElement();
    writer.writeStartElement(QStringLiteral("body"));
    writer.writeStartElement(QStringLiteral("main"));
    if (settings.exportTitle)
        writer.writeTextElement(QStringLiteral("h1"), title);

    const Evaluator& evaluator = *m_session->evaluator();
    const int count = m_session->historySize();
    for (int index = 0; index < count; ++index) {
        const SessionExportEntry entry = sessionExportEntry(m_session->historyEntryAtRef(index), showComments);
        const bool hasMath = std::any_of(entry.lines.cbegin(), entry.lines.cend(), [](const QString& line) {
            return !MathPreview::withoutComment(line).isEmpty();
        });
        const QStringList notes = noteTexts(entry.comments);
        if (!hasMath && notes.isEmpty())
            continue;

        writer.writeStartElement(QStringLiteral("article"));
        if (commentsAbove)
            writeComments(writer, notes);
        if (settings.exportSingleLine && hasMath) {
            writer.writeStartElement(QStringLiteral("div"));
            writer.writeAttribute(QStringLiteral("class"), QStringLiteral("math-line"));
            MathExport::writeStyledCalculationMathMl(writer, entry.lines, evaluator);
            writer.writeEndElement();
        } else {
            for (qsizetype lineIndex = 0; lineIndex < entry.lines.size(); ++lineIndex) {
                const QString formula = MathPreview::withoutComment(entry.lines.at(lineIndex));
                if (formula.isEmpty())
                    continue;
                writer.writeStartElement(QStringLiteral("div"));
                writer.writeAttribute(QStringLiteral("class"), QStringLiteral("math-line"));
                MathExport::writeStyledMathMl(writer, formula, lineIndex > 0, evaluator);
                writer.writeEndElement();
            }
        }
        if (!commentsAbove)
            writeComments(writer, notes);
        writer.writeEndElement();
    }
    writer.writeEndDocument();
    return html;
}
