// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/editor/editor.h"

#include "core/settings/colorscheme.h"
#include "base/mathdsl.h"
#include "core/session/session.h"
#include "core/settings/settings.h"
#include "gui/editor/constantcompletion.h"
#include "gui/display/displayformatutils.h"
#include "gui/editor/editorcompletion.h"
#include "gui/editor/editorcompletiontheme.h"
#include "gui/editor/editorhistory.h"
#include "gui/editor/editorlivepreview.h"
#include "gui/editor/editorutils.h"
#include "gui/editor/syntaxhighlighter.h"

#include <QAbstractTextDocumentLayout>
#include <QSignalBlocker>
#include <QTextBlock>
#include <QTimer>

using EditorUtils::normalizeExpressionTypedInEditor;

Editor::Editor(QWidget* parent)
    : QPlainTextEdit(parent)
    , m_livePreview(std::make_unique<EditorLivePreview>())
    , m_historyNavigation(std::make_unique<EditorHistoryNavigation>())
    , m_completionTheme(std::make_unique<EditorCompletionTheme>())
{
    m_ownedSession.reset(new Session);
    m_session = m_ownedSession.get();
    m_evaluator = m_session->evaluator();
    m_isAutoCompletionEnabled = true;
    m_completion = new EditorCompletion(this);
    m_constantCompletion = 0;
    m_completionTimer = new QTimer(this);
    m_highlighter = new SyntaxHighlighter(this, true);
    m_highlighter->setEvaluator(m_evaluator);
    updateMatchedParenthesisColors();
    m_matchingTimer = new QTimer(this);
    m_cursorBlinkTimer = new QTimer(this);
    m_cursorBlinkingEnabled = Settings::instance()->cursorBlinking;
    m_customCursorVisible = true;
    m_historyArrowNavigationEnabled = true;
    refreshKeyBindings();

    configureEditorLayout();

    m_cursorBlinkTimer->setSingleShot(false);
    connect(m_cursorBlinkTimer, &QTimer::timeout, this, [this]() {
        m_themedCursorVisible = !m_themedCursorVisible;
        viewport()->update(themedCursorRect());
    });
    connect(m_completion, &EditorCompletion::selectedCompletion,
            this, &Editor::insertCompletion);
    connect(m_completionTimer, SIGNAL(timeout()), SLOT(triggerAutoComplete()));
    connect(m_matchingTimer, SIGNAL(timeout()), SLOT(doMatchingPar()));
    connectLivePreview();
    connect(this, &Editor::textChanged, this, &Editor::checkAutoComplete);
    connect(this, &Editor::textChanged, this, &Editor::checkMatching);
    connect(this, &Editor::textChanged, this, &Editor::showThemedCursorAndRestartBlink);
    connect(this, &Editor::cursorPositionChanged, this, &Editor::updateHeightAndEnsureCursorVisible);
    connect(this, &Editor::cursorPositionChanged, this, &Editor::showThemedCursorAndRestartBlink);
    connect(document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged,
            this, [this](const QSizeF&) { updateHeightAndEnsureCursorVisible(); });

    adjustSize();
    updateHeightAndEnsureCursorVisible();
}

Editor::~Editor() = default;

void Editor::setSession(Session* session)
{
    if (session == nullptr) {
        if (!m_ownedSession)
            m_ownedSession.reset(new Session);
        session = m_ownedSession.get();
    }

    m_session = session;
    m_evaluator = m_session->evaluator();
    {
        // Rebinding the highlighter changes formatting, not the expression.
        const QSignalBlocker blocker(this);
        m_highlighter->setEvaluator(m_evaluator);
    }
    updateHistory();
}

QString Editor::text() const
{
    return toPlainText();
}

void Editor::setText(const QString& text)
{
    // The old value must not outlive its text, such as after a session switch.
    m_livePreview->quantity.reset();
    m_livePreview->clearLastResult();
    setPlainText(Settings::instance()->automaticInputAdjustments ? normalizeExpressionTypedInEditor(text) : text);
    updateHeightAndEnsureCursorVisible();
}

char Editor::radixChar() const
{
    return Settings::instance()->radixCharacter();
}

int Editor::cursorPosition() const
{
    return textCursor().position();
}

void Editor::setCursorPosition(int position)
{
    QTextCursor cursor = textCursor();
    cursor.setPosition(position);
    setTextCursor(cursor);
}

void Editor::doSetTextCursor(const QTextCursor& cursor)
{
    // An edit block delays Qt's layout update. Automatic rewrites can move
    // past the old line ends before it finishes, so refresh the block before
    // Qt tries to scroll the new cursor into view.
    if (m_inputEditInProgress)
        cursor.block().clearLayout();
    QPlainTextEdit::doSetTextCursor(cursor);
}

void Editor::setHistoryArrowNavigationEnabled(bool enabled)
{
    m_historyArrowNavigationEnabled = enabled;
    updateHistoryKeyBindings();
}

void Editor::insertConstant(const QString& constant)
{
    auto formattedConstant = constant;
    if (radixChar() == MathDsl::CommaSep)
        formattedConstant.replace(MathDsl::DotSep, MathDsl::CommaSep);
    formattedConstant = DisplayFormatUtils::applyValueUnitSpacingForDisplay(formattedConstant);
    if (!constant.isNull())
        insert(formattedConstant);
    if (m_constantCompletion) {
        disconnect(m_constantCompletion);
        m_constantCompletion->deleteLater();
        m_constantCompletion = 0;
        emit constantSearchVisibilityChanged();
    }
}

void Editor::cancelConstantCompletion()
{
    if (m_constantCompletion) {
        disconnect(m_constantCompletion);
        m_constantCompletion->deleteLater();
        m_constantCompletion = 0;
        // Native hide events can arrive while the popup still reports visible.
        // Refresh again after clearing the picker, before its deferred deletion.
        emit constantSearchVisibilityChanged();
    }
}

void Editor::evaluate()
{
    triggerEnter();
}

void Editor::showConstantCompletion()
{
    if (m_constantCompletion)
        return;
    m_completionTimer->stop();
    m_completion->hideCompletion();
    m_constantCompletion = new ConstantCompletion(this);
    m_constantCompletion->setThemeColors(m_completionTheme->backgroundColor,
                                         m_completionTheme->foregroundColor,
                                         m_completionTheme->scrollbarThumbColor,
                                         m_completionTheme->scrollbarThumbForegroundColor,
                                         m_completionTheme->selectedRowColor,
                                         m_completionTheme->selectedRowForegroundColor,
                                         m_completionTheme->outlineColor,
                                         m_completionTheme->cornerRadius,
                                         m_completionTheme->searchButtonFill,
                                         m_completionTheme->searchButtonCross);
    connect(m_constantCompletion, &ConstantCompletion::selectedCompletion, this, &Editor::insertConstant);
    connect(m_constantCompletion, &ConstantCompletion::canceledCompletion, this, &Editor::cancelConstantCompletion);
    connect(m_constantCompletion, &ConstantCompletion::visibilityChanged, this, &Editor::constantSearchVisibilityChanged);
    m_constantCompletion->showCompletion();
}

void Editor::triggerEnter()
{
    m_completionTimer->stop();
    m_matchingTimer->stop();
    resetHistoryNavigation();
    emit returnPressed();
}

bool Editor::isConstantSearchVisible() const
{
    return m_constantCompletion && m_constantCompletion->isVisible();
}
