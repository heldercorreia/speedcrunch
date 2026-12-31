// SPDX-FileCopyrightText: 2015-2016, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef CORE_SESSION_H
#define CORE_SESSION_H

#include "core/session/plotsession.h"
#include "math/hmath.h"
#include "core/session/sessionhistory.h"
#include "core/evaluator/variable.h"
#include "core/evaluator/userfunction.h"
#include "core/evaluator/userunit.h"
#include <QList>
#include <QString>
#include <QJsonArray>
#include <QJsonObject>
#include <functional>
#include <memory>
#include <optional>

class Evaluator;

// Keys identify tabs in the workspace, never paths supplied to the file system.
// Keep plain calculation names compatible with existing layouts. Qualify those
// containing a slash so even a calculation named "plots/A" is unambiguous.
namespace SessionKey {
inline QString make(const QString& name, bool plot = false)
{
    if (plot)
        return QStringLiteral("plots/") + name;
    return name.contains(QLatin1Char('/')) ? QStringLiteral("sessions/") + name : name;
}

inline bool isPlot(const QString& key)
{
    return key.startsWith(QLatin1String("plots/"));
}

inline QString name(const QString& key)
{
    return key.mid(key.indexOf(QLatin1Char('/')) + 1);
}
} // namespace SessionKey

struct HistoryReplayResult {
    bool success = false;
    int errorIndex = -1;
    QString error;
    bool hasAnswer = false;
};

class Session {
    using HistoryFormatter = std::function<void(HistoryEntry&, const Evaluator&)>;
public:
    enum class ReplayInput { SavedEntries, EditedFirstEntry };

private:
    typedef QList<HistoryEntry> History ;
    // History is loaded on first use, so these change in const accessors.
    mutable History m_history;
    mutable int m_historyHead = 0; // Logical index 0 maps to physical m_historyHead.
    // Restored entries stay as JSON until something reads the history.
    // Sessions in hidden tabs then skip converting all their entries.
    // m_history is empty while saved entries are waiting.
    mutable QJsonArray m_savedHistory;
    mutable qsizetype m_savedHistoryFirst = 0;
    // Sessions in hidden tabs read their saved file when first used. Until
    // then only the name is known, and every other accessor reads the file.
    mutable std::function<void(Session&)> m_deferredFileLoad;
    mutable QString m_deferredFilePath;
    std::unique_ptr<Evaluator> m_evaluator;
    QString m_name;
    QString m_editorText;
    std::optional<PlotSession> m_plot;
    bool m_private = false;
    int m_historyLimit = 1000; // 0: unlimited.
    int physicalHistoryIndex(int logicalIndex) const;
    void normalizeHistoryOrder();
    void bindEvaluator();
    // Every history accessor checks for deferred entries first, so this also
    // reads an unread file.
    bool hasSavedHistory() const
    {
        loadDeferredFile();
        return m_savedHistory.size() > m_savedHistoryFirst;
    }
    void loadSavedHistory() const;
    void convertSavedHistory(const QJsonArray& history, qsizetype first) const;
    void readDeferredFile() const;
    HistoryReplayResult replayHistoryEntries(const QList<HistoryEntry>& entries, int startIndex,
        const HistoryFormatter& formatEntry, ReplayInput input, bool chronological);
    HistoryReplayResult rewriteHistoryInOrder(const QList<HistoryEntry>& entries, int startIndex,
        const HistoryFormatter& formatEntry, ReplayInput input);

public:
    Session();
    Session(QJsonObject & json);
    Session(const Session& other);
    Session& operator=(const Session& other);
    ~Session();

    Evaluator* evaluator() { loadDeferredFile(); return m_evaluator.get(); }
    const Evaluator* evaluator() const { loadDeferredFile(); return m_evaluator.get(); }

    void load();
    void save();

    // Leaves the saved file unread until something other than the name or
    // the private flag is used. The loader fills the session from the file.
    void deferFile(const QString& filePath, std::function<void(Session&)> load);
    bool hasDeferredFile() const { return bool(m_deferredFileLoad); }
    QString deferredFilePath() const { return m_deferredFilePath; }
    void loadDeferredFile() const { if (m_deferredFileLoad) readDeferredFile(); }

    void serialize(QJsonObject &json) const;
    static bool isValidJson(const QJsonObject& json);
    int deSerialize(const QJsonObject & json, bool merge);
    QString key() const { return SessionKey::make(m_name, isPlot()); }
    bool isPlot() const { return m_plot.has_value(); }
    PlotSession& plot() { return m_plot.value(); }
    const PlotSession& plot() const { return m_plot.value(); }
    void createPlot(char angleUnit)
    {
        m_private = false;
        m_plot.emplace().angleUnit = angleUnit;
    }
    QString name() const { return m_name; }
    void setName(const QString& name);
    // Private sessions are never saved, so a session with an unread file is not private.
    bool isPrivate() const { return m_private; }
    void setPrivate(bool value) { loadDeferredFile(); m_private = value && !isPlot(); }
    QString editorText() const { loadDeferredFile(); return m_editorText; }
    void setEditorText(const QString& text) { loadDeferredFile(); m_editorText = text; }
    int historyLimit() const { loadDeferredFile(); return m_historyLimit; }
    void setHistoryLimit(int limit);


    void addVariable(const Variable & var);
    bool hasVariable(const QString & id) const;
    void removeVariable(const QString & id);
    void clearVariables();
    Variable getVariable(const QString & id) const;
    QList<Variable> variablesToList() const;
    bool isBuiltInVariable(const QString &id) const;

    void addHistoryEntry(const HistoryEntry & entry);
    void appendSavedHistory(const QJsonArray& history);
    void deferSavedHistory(const QJsonArray& history);
    bool hasDeferredHistory() const { return hasSavedHistory(); }
    QJsonArray serializedHistory() const;
    bool nextHistoryEntryReachesLimit() const;
    void insertHistoryEntry(const int index, const HistoryEntry & entry);
    void removeHistoryEntryAt(const int index);
    int historySize() const;
    bool historyIsEmpty() const { return historySize() == 0; }
    const HistoryEntry& historyEntryAtRef(const int index) const;
    HistoryEntry historyEntryAt(const int index) const;
    // Reads one entry without loading the rest of the deferred history.
    HistoryEntry peekHistoryEntry(const int index) const;
    QList<HistoryEntry> historyToList() const;
    // Run on the caller's thread while using the shared evaluation settings.
    HistoryReplayResult replayHistory(
        const QList<HistoryEntry>& entries, int startIndex,
        const HistoryFormatter& formatEntry = {},
        ReplayInput input = ReplayInput::SavedEntries);
    HistoryReplayResult moveHistoryEntry(int from, int to, const HistoryFormatter& formatEntry = {});
    HistoryReplayResult insertHistoryExpression(int index, const HistoryEntry& entry,
        const HistoryFormatter& formatEntry = {});
    void applyHistoryLimit();
    void clearHistory();

    void addUserFunction(const UserFunction & func);
    void removeUserFunction(const QString & str);
    void clearUserFunctions();
    bool hasUserFunction(const QString & str) const;
    QList<UserFunction> UserFunctionsToList() const;
    const UserFunction * getUserFunction(const QString & fname) const;

    void addUserUnit(const UserUnit& unit);
    void removeUserUnit(const QString& name);
    void clearUserUnits();
    bool hasUserUnit(const QString& name) const;
    QList<UserUnit> userUnitsToList() const;
    const UserUnit* getUserUnit(const QString& name) const;
};

#endif // CORE_SESSION_H
