// SPDX-FileCopyrightText: 2015-2016, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "base/startupdiagnostics.h"

#include "core/session/session.h"
#include "core/session/sessionhistory.h"
#include "core/evaluator/variable.h"
#include "core/evaluator/evaluator.h"
#include "core/evaluator/functions.h"
#include "core/settings/settings.h"
#include "core/session/sessionjsonkeys.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QObject>
#include <algorithm>

static void trimHistory(QList<HistoryEntry>& history, int limit)
{
    if (limit == 0 || history.size() <= limit)
        return;
    history.remove(0, history.size() - limit);
}

class SessionSerialization {
public:
    static void serialize(const Session& session, QJsonObject& json);
    static int deserialize(Session& session, const QJsonObject& json, bool merge);

private:
    static void recoverAns(Session& session);
};

void SessionSerialization::serialize(const Session& session, QJsonObject& json)
{
    const QString globalVariableTag = QObject::tr("Global User Variable");
    const QString globalFunctionTag = QObject::tr("Global User Function");
    const QString globalUnitTag = QObject::tr("Global User Unit");

    json[QLatin1String(SessionJsonKeys::Schema)] = QLatin1String(SessionJsonKeys::SchemaDialect);
    json[QLatin1String(SessionJsonKeys::Id)] = QLatin1String(SessionJsonKeys::SchemaId);
    json[QLatin1String(SessionJsonKeys::Session)] = session.name().isEmpty()
        ? QLatin1String(SessionJsonKeys::SessionValueMain)
        : session.name();
    json[QLatin1String(SessionJsonKeys::Limit)] = session.historyLimit();

    json[QLatin1String(SessionJsonKeys::History)] = session.serializedHistory();

    QJsonArray var_entries;
    const QList<Variable> variables = session.variablesToList();
    for (const Variable& variable : variables) {
        QJsonObject curr_entry_obj;
        if (variable.type() == Variable::BuiltIn && variable.identifier() != QLatin1String("ans"))
            continue;
        if (variable.description().contains(globalVariableTag))
            continue;
        variable.serialize(curr_entry_obj);
        var_entries.append(curr_entry_obj);
    }
    json[QLatin1String(SessionJsonKeys::Variables)] = var_entries;

    QJsonArray func_entries;
    const QList<UserFunction> functions = session.UserFunctionsToList();
    for (const UserFunction& function : functions) {
        QJsonObject curr_entry_obj;
        if (function.description().contains(globalFunctionTag))
            continue;
        function.serialize(curr_entry_obj);
        func_entries.append(curr_entry_obj);
    }
    json[QLatin1String(SessionJsonKeys::Functions)] = func_entries;

    QJsonArray unit_entries;
    const QList<UserUnit> units = session.userUnitsToList();
    for (const UserUnit& unit : units) {
        QJsonObject curr_entry_obj;
        if (unit.description().contains(globalUnitTag))
            continue;
        unit.serialize(curr_entry_obj);
        unit_entries.append(curr_entry_obj);
    }
    json[QLatin1String(SessionJsonKeys::Units)] = unit_entries;

    QJsonArray globals;
    const QStringList definitions = Settings::instance()->startupUserDefinitions.split(QLatin1Char('\n'));
    for (const QString& line : definitions) {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty())
            globals.append(trimmed);
    }
    json[QLatin1String(SessionJsonKeys::Globals)] = globals;
}

bool Session::isValidJson(const QJsonObject& json)
{
    if (json.value(QLatin1String(SessionJsonKeys::Id)).toString() == QLatin1String(PlotSession::schemaId))
        return PlotSession().fromJson(json);

    auto hasType = [&json](const char* key, bool (QJsonValue::*predicate)() const) {
        const QJsonValue value = json.value(QLatin1String(key));
        return value.isUndefined() || (value.*predicate)();
    };
    auto arrayContainsOnlyObjects = [&json](const char* key) {
        const QJsonValue value = json.value(QLatin1String(key));
        if (value.isUndefined())
            return true;
        if (!value.isArray())
            return false;
        const QJsonArray array = value.toArray();
        for (const QJsonValue& entry : array) {
            if (!entry.isObject())
                return false;
        }
        return true;
    };

    if (json.isEmpty())
        return false;

    const QJsonValue schema = json.value(QLatin1String(SessionJsonKeys::Schema));
    if (!schema.isString() || schema.toString() != QLatin1String(SessionJsonKeys::SchemaDialect))
        return false;
    const QJsonValue id = json.value(QLatin1String(SessionJsonKeys::Id));
    if (!id.isString() || id.toString() != QLatin1String(SessionJsonKeys::SchemaId))
        return false;
    if (json.contains(QLatin1String("scheme")))
        return false;

    if (!hasType(SessionJsonKeys::Session, &QJsonValue::isString)
            || !hasType(SessionJsonKeys::Limit, &QJsonValue::isDouble)
            || !hasType(SessionJsonKeys::History, &QJsonValue::isArray)
            || !hasType(SessionJsonKeys::Variables, &QJsonValue::isArray)
            || !hasType(SessionJsonKeys::Functions, &QJsonValue::isArray)
            || !hasType(SessionJsonKeys::Units, &QJsonValue::isArray)
            || !hasType(SessionJsonKeys::Globals, &QJsonValue::isArray)
            || !arrayContainsOnlyObjects(SessionJsonKeys::History)
            || !arrayContainsOnlyObjects(SessionJsonKeys::Variables)
            || !arrayContainsOnlyObjects(SessionJsonKeys::Functions)
            || !arrayContainsOnlyObjects(SessionJsonKeys::Units)) {
        return false;
    }

    return true;
}

int SessionSerialization::deserialize(Session& session, const QJsonObject& json, bool merge)
{
    StartupDiagnostics::Batch batch;
    StartupDiagnostics::Scope timing("Validate saved session JSON");
    if (!Session::isValidJson(json))
        return false;

    timing.next("Prepare session for deserialization");
    if (!merge) {
        session.clearHistory();
        session.clearVariables();
        session.clearUserFunctions();
        session.clearUserUnits();
        session.setEditorText(QString());
    }
    if (!merge)
        session.setName(json[QLatin1String(SessionJsonKeys::Session)].toString());

    if (json.contains(QLatin1String(SessionJsonKeys::Limit)))
        session.setHistoryLimit(json[QLatin1String(SessionJsonKeys::Limit)].toInt(1000));

    session.evaluator()->initializeBuiltInVariables();

    timing.next("Restore saved history entries (total)");
    const QJsonArray history = json.value(QLatin1String(SessionJsonKeys::History)).toArray();
    if (merge)
        session.appendSavedHistory(history);
    else
        session.deferSavedHistory(history);

    timing.next("Restore saved session variables");
    QJsonArray var_obj = json[QLatin1String(SessionJsonKeys::Variables)].toArray();
    int n = var_obj.size();
    for (int i = 0; i < n; ++i) {
        QJsonObject var = var_obj[i].toObject();
        Variable variable;
        variable.deSerialize(var);
        session.addVariable(variable);
    }

    timing.next("Restore saved session functions");
    QJsonArray func_obj = json[QLatin1String(SessionJsonKeys::Functions)].toArray();
    n = func_obj.size();
    for (int i = 0; i < n; ++i) {
        UserFunction func(func_obj[i].toObject());
        session.addUserFunction(func);
    }

    timing.next("Restore saved session units");
    if (json.contains(QLatin1String(SessionJsonKeys::Units))) {
        QJsonArray unit_obj = json[QLatin1String(SessionJsonKeys::Units)].toArray();
        const int unitCount = unit_obj.size();
        for (int i = 0; i < unitCount; ++i) {
            UserUnit unit(unit_obj[i].toObject());
            session.addUserUnit(unit);
        }
    }
    timing.next("Restore saved global definitions");
    if (!merge && json.contains(QLatin1String(SessionJsonKeys::Globals))) {
        const QJsonArray globalsObj = json[QLatin1String(SessionJsonKeys::Globals)].toArray();
        QStringList lines;
        lines.reserve(globalsObj.size());
        for (const QJsonValue& value : globalsObj) {
            if (value.isString() && !value.toString().trimmed().isEmpty())
                lines.append(value.toString().trimmed());
        }
        if (!lines.isEmpty() && Settings::instance()->startupUserDefinitions.trimmed().isEmpty())
            Settings::instance()->startupUserDefinitions = lines.join(QLatin1Char('\n'));
    }

    timing.next("Recover saved session ans");
    recoverAns(session);
    return true;
}

void SessionSerialization::recoverAns(Session& session)
{
    const bool hasAns = session.hasVariable("ans");
    // Peek at single entries, so deferred history stays unconverted.
    const bool hasContextHistory = session.historySize() > 0 && session.peekHistoryEntry(0).hasContext();
    const bool needsAnsRecovery = hasContextHistory || !hasAns || session.getVariable("ans").value().isNan();
    if (!needsAnsRecovery)
        return;

    Quantity recoveredValue = CMath::nan();
    for (int i = session.historySize() - 1; i >= 0; --i) {
        const Quantity value = session.peekHistoryEntry(i).result();
        if (!value.isNan()) {
            recoveredValue = value;
            break;
        }
    }

    if (recoveredValue.isNan() && hasContextHistory) {
        ScopedEvaluationContext context(*Settings::instance());
        Evaluator* evaluator = session.evaluator();
        for (int i = 0; i < session.historySize(); ++i) {
            const HistoryEntry entry = session.historyEntryAtRef(i);
            context.apply(entry.contextRef());
            evaluator->setExpression(evaluator->autoFix(entry.expr()));
            const Quantity value = evaluator->evalUpdateAns();
            if (evaluator->error().isEmpty() && !value.isNan())
                recoveredValue = value;
        }
    }

    if (!recoveredValue.isNan())
        session.addVariable(Variable("ans", recoveredValue, Variable::BuiltIn));
}

Session::Session()
    : m_evaluator(new Evaluator)
    , m_name(QLatin1String(SessionJsonKeys::SessionValueMain))
{
    bindEvaluator();
}

Session::Session(QJsonObject& json)
    : Session()
{
    deSerialize(json, false);
}

Session::Session(const Session& other)
    : m_history((other.loadDeferredFile(), other.m_history))
    , m_historyHead(other.m_historyHead)
    , m_savedHistory(other.m_savedHistory)
    , m_savedHistoryFirst(other.m_savedHistoryFirst)
    , m_evaluator(new Evaluator)
    , m_name(other.m_name)
    , m_editorText(other.m_editorText)
    , m_plot(other.m_plot)
    , m_private(other.m_private)
    , m_historyLimit(other.m_historyLimit)
{
    bindEvaluator();
    m_evaluator->copySymbolContextFrom(*other.m_evaluator);
}

Session& Session::operator=(const Session& other)
{
    if (this == &other)
        return *this;

    other.loadDeferredFile();
    // The copied contents replace the unread file.
    m_deferredFileLoad = nullptr;
    m_deferredFilePath.clear();
    m_history = other.m_history;
    m_historyHead = other.m_historyHead;
    m_savedHistory = other.m_savedHistory;
    m_savedHistoryFirst = other.m_savedHistoryFirst;
    m_name = other.m_name;
    m_editorText = other.m_editorText;
    m_plot = other.m_plot;
    m_private = other.m_private;
    m_historyLimit = other.m_historyLimit;
    bindEvaluator();
    m_evaluator->copySymbolContextFrom(*other.m_evaluator);
    return *this;
}

Session::~Session() = default;

void Session::bindEvaluator()
{
    if (!m_evaluator)
        m_evaluator.reset(new Evaluator);
    m_evaluator->initializeBuiltInVariables();
}

int Session::physicalHistoryIndex(int logicalIndex) const
{
    const int size = m_history.size();
    if (size == 0)
        return -1;
    return (m_historyHead + logicalIndex) % size;
}

void Session::normalizeHistoryOrder()
{
    if (m_historyHead == 0 || m_history.isEmpty())
        return;

    History normalized;
    normalized.reserve(m_history.size());
    for (int i = 0; i < m_history.size(); ++i)
        normalized.append(m_history.at(physicalHistoryIndex(i)));

    m_history.swap(normalized);
    m_historyHead = 0;
}

void Session::serialize(QJsonObject &json) const
{
    loadDeferredFile();
    if (m_plot)
        json = m_plot->toJson(m_name);
    else
        SessionSerialization::serialize(*this, json);
}

int Session::deSerialize(const QJsonObject &json, bool merge=false)
{
    // An invalid document leaves the session unchanged, so read the file first.
    loadDeferredFile();
    StartupDiagnostics::Scope timing("Deserialize session");
    if (json.value(QLatin1String(SessionJsonKeys::Id)).toString() == QLatin1String(PlotSession::schemaId)) {
        PlotSession plot;
        if (merge || m_private || !plot.fromJson(json))
            return 0;
        m_plot = std::move(plot);
        setName(json.value(QLatin1String(SessionJsonKeys::Session)).toString());
        return 1;
    }
    return !m_plot && SessionSerialization::deserialize(*this, json, merge);
}

void Session::setName(const QString& name)
{
    const QString trimmed = name.trimmed();
    m_name = trimmed.isEmpty()
        ? QLatin1String(SessionJsonKeys::SessionValueMain)
        : trimmed;
}

void Session::deferFile(const QString& filePath, std::function<void(Session&)> load)
{
    m_deferredFilePath = filePath;
    m_deferredFileLoad = std::move(load);
}

void Session::readDeferredFile() const
{
    // Clear first, so the loader can use the accessors that read the file.
    const std::function<void(Session&)> load = std::move(m_deferredFileLoad);
    m_deferredFileLoad = nullptr;
    m_deferredFilePath.clear();
    // Sessions are never const objects; constness only reflects lazy loading.
    load(const_cast<Session&>(*this));
}

void Session::setHistoryLimit(int limit)
{
    loadDeferredFile();
    m_historyLimit = std::max(0, limit);
    applyHistoryLimit();
}

void Session::addVariable(const Variable &var)
{
    evaluator()->symbolContext().variables().add(var);
}

bool Session::hasVariable(const QString &id) const
{
    return evaluator()->symbolContext().variables().contains(id);
}

void Session::removeVariable(const QString &id)
{
    evaluator()->symbolContext().variables().remove(id);
}

void Session::clearVariables()
{
    evaluator()->symbolContext().variables().clear();
}

Variable Session::getVariable(const QString &id) const
{
    return evaluator()->symbolContext().variables().get(id);
}

QList<Variable> Session::variablesToList() const
{
    return evaluator()->symbolContext().variables().toList();
}

bool Session::isBuiltInVariable(const QString & id) const
{
    // Defining variables with the same name as existing functions is not supported for now.
    if(FunctionRepo::instance()->find(id))
        return true;
    if(!hasVariable(id))
        return false;

    return getVariable(id).type() == Variable::BuiltIn;
}

void Session::addHistoryEntry(const HistoryEntry &entry)
{
    loadSavedHistory();
    const int limit = historyLimit();
    if (limit > 0) {
        if (m_history.size() < limit) {
            m_history.append(entry);
        } else if (limit > 0) {
            m_history[m_historyHead] = entry;
            m_historyHead = (m_historyHead + 1) % limit;
        }
        return;
    }

    m_history.append(entry);
}

void Session::appendSavedHistory(const QJsonArray& history)
{
    loadSavedHistory();
    convertSavedHistory(history, m_historyLimit > 0
        ? qMax(qsizetype(0), history.size() - m_historyLimit) : 0);
}

void Session::deferSavedHistory(const QJsonArray& history)
{
    if (!m_history.isEmpty() || hasSavedHistory()) {
        appendSavedHistory(history);
        return;
    }
    m_savedHistory = history;
    m_savedHistoryFirst = m_historyLimit > 0
        ? qMax(qsizetype(0), history.size() - m_historyLimit) : 0;
}

void Session::loadSavedHistory() const
{
    if (!hasSavedHistory()) {
        m_savedHistory = QJsonArray();
        m_savedHistoryFirst = 0;
        return;
    }
    StartupDiagnostics::Batch batch;
    StartupDiagnostics::Scope timing("Load deferred session history");
    const QJsonArray history = m_savedHistory;
    const qsizetype first = m_savedHistoryFirst;
    m_savedHistory = QJsonArray();
    m_savedHistoryFirst = 0;
    convertSavedHistory(history, first);
}

void Session::convertSavedHistory(const QJsonArray& history, qsizetype first) const
{
    const qsizetype retained = history.size() - first;
    const qsizetype growth = m_historyLimit > 0
        ? qMin(retained, qsizetype(m_historyLimit) - m_history.size()) : retained;
    if (growth > 0) {
        StartupDiagnostics::Scope timing("Reserve restored history storage");
        m_history.reserve(m_history.size() + growth);
    }

    for (qsizetype i = first; i < history.size(); ++i) {
        // Parsing is part of insertion when constructing directly in storage.
        StartupDiagnostics::BatchedScope timing("Append restored history entry");
        const QJsonObject entry = history.at(i).toObject();
        if (m_historyLimit > 0 && m_history.size() == m_historyLimit) {
            m_history[m_historyHead].deSerialize(entry);
            m_historyHead = (m_historyHead + 1) % m_historyLimit;
        } else {
            m_history.emplaceBack(entry);
        }
    }
}

QJsonArray Session::serializedHistory() const
{
    if (hasSavedHistory()) {
        // Write deferred entries back unchanged instead of converting them.
        if (m_savedHistoryFirst == 0)
            return m_savedHistory;
        QJsonArray retained;
        for (qsizetype i = m_savedHistoryFirst; i < m_savedHistory.size(); ++i)
            retained.append(m_savedHistory.at(i));
        return retained;
    }

    QJsonArray entries;
    for (int i = 0; i < historySize(); ++i) {
        QJsonObject entry;
        historyEntryAtRef(i).serialize(entry);
        entries.append(entry);
    }
    return entries;
}

int Session::historySize() const
{
    if (hasSavedHistory())
        return int(m_savedHistory.size() - m_savedHistoryFirst);
    return m_history.size();
}

bool Session::nextHistoryEntryReachesLimit() const
{
    const int limit = historyLimit();
    return limit > 0 && historySize() == limit - 1;
}

void Session::insertHistoryEntry(const int index, const HistoryEntry &entry)
{
    loadSavedHistory();
    normalizeHistoryOrder();
    m_history.insert(index, entry);
    trimHistory(m_history, historyLimit());
}

void Session::removeHistoryEntryAt(const int index)
{
    loadSavedHistory();
    normalizeHistoryOrder();
    m_history.removeAt(index);
}

const HistoryEntry& Session::historyEntryAtRef(const int index) const
{
    loadSavedHistory();
    return m_history.at(physicalHistoryIndex(index));
}

HistoryEntry Session::historyEntryAt(const int index) const
{
    return historyEntryAtRef(index);
}

HistoryEntry Session::peekHistoryEntry(const int index) const
{
    if (hasSavedHistory())
        return HistoryEntry(m_savedHistory.at(m_savedHistoryFirst + index).toObject());
    return historyEntryAtRef(index);
}

QList<HistoryEntry> Session::historyToList() const
{
    loadSavedHistory();
    if (m_historyHead == 0)
        return m_history;

    QList<HistoryEntry> ordered;
    ordered.reserve(m_history.size());
    for (int i = 0; i < m_history.size(); ++i)
        ordered.append(historyEntryAtRef(i));
    return ordered;
}

HistoryReplayResult Session::replayHistory(
    const QList<HistoryEntry>& entries, int startIndex,
    const HistoryFormatter& formatEntry, ReplayInput input)
{
    return replayHistoryEntries(entries, startIndex, formatEntry, input, false);
}

HistoryReplayResult Session::replayHistoryEntries(
    const QList<HistoryEntry>& entries, int startIndex,
    const HistoryFormatter& formatEntry, ReplayInput input, bool chronological)
{
    if (startIndex < 0 || startIndex > entries.size() || startIndex > historySize()) {
        return {false, -1, QCoreApplication::translate("MainWindow", "Invalid recalculation start index")};
    }

    ScopedEvaluationContext context(*Settings::instance());
    const Session previousState = *this;
    Evaluator* evaluator = this->evaluator();
    const QString ans = QStringLiteral("ans");

    if (startIndex == 0 && !chronological) {
        Quantity baselineAnswer = evaluator->hasVariable(ans)
            ? evaluator->getVariable(ans).value() : Quantity(CMath::nan());
        for (int i = previousState.historySize() - 1; i >= 0 && baselineAnswer.isNan(); --i)
            baselineAnswer = previousState.historyEntryAtRef(i).result();

        clearHistory();
        clearVariables();
        clearUserFunctions();
        evaluator->initializeBuiltInVariables();
        if (!baselineAnswer.isNan())
            evaluator->setVariable(ans, baselineAnswer, Variable::BuiltIn);
    } else {
        while (historySize() > startIndex)
            removeHistoryEntryAt(historySize() - 1);
    }

    for (int i = startIndex; i < entries.size(); ++i) {
        const HistoryEntry& entry = entries.at(i);
        const QString expression = entry.expr();
        context.apply(entry.contextRef());
        const QString fixedExpression = evaluator->autoFix(expression);
        const auto expressionInput = i == startIndex && input == ReplayInput::EditedFirstEntry
            ? Evaluator::ExpressionInput::CalculatorEditor : Evaluator::ExpressionInput::Flexible;
        evaluator->setExpression(fixedExpression, expressionInput);
        Quantity result = evaluator->evalUpdateAns();
        QString error = evaluator->error();
        const bool comment = Evaluator::isCommentOnlyExpression(fixedExpression);
        const bool definition = evaluator->isUserFunctionAssign() || evaluator->isUserUnitAssign();
        if (chronological && error.isEmpty()
            && (evaluator->isUserDefinitionDelete() || (!definition && result.isNan() && !comment))) {
            error = QCoreApplication::translate("MainWindow", "This expression does not produce a history entry.");
        }
        if (!error.isEmpty()) {
            *this = previousState;
            return {false, i, error};
        }

        if (definition)
            result = CMath::nan();
        else if (result.isNan() && !comment)
            continue;

        HistoryEntry rebuiltEntry(expression, result, evaluator->interpretedExpression(), entry.contextRef());
        rebuiltEntry.setEditTimestamp(entry.editTimestamp());
        if (formatEntry)
            formatEntry(rebuiltEntry, *evaluator);
        addHistoryEntry(rebuiltEntry);
    }

    const bool hasAnswer = evaluator->hasVariable(ans) && !evaluator->getVariable(ans).value().isNan();
    return {true, -1, {}, hasAnswer};
}

HistoryReplayResult Session::rewriteHistoryInOrder(
    const QList<HistoryEntry>& entries, int startIndex,
    const HistoryFormatter& formatEntry, ReplayInput input)
{
    Session candidate = *this;
    Evaluator* evaluator = candidate.evaluator();
    ScopedEvaluationContext context(*Settings::instance());
    const QString ans = QStringLiteral("ans");
    using Kind = Evaluator::HistoryDefinitionKind;
    QList<Evaluator::HistoryDefinition> prefixDefinitions;
    prefixDefinitions.reserve(startIndex);

    // The live evaluator holds the final values. Keep definitions from outside
    // the history, but remove every local definition made by a history entry.
    bool historySetsAnswer = false;
    for (int i = 0; i < historySize(); ++i) {
        const HistoryEntry& entry = historyEntryAtRef(i);
        context.apply(entry.contextRef());
        const auto definition = evaluator->historyDefinition(entry.expr());
        if (i < startIndex)
            prefixDefinitions.append(definition);
        switch (definition.kind) {
        case Kind::Variable:
            if (!evaluator->isGlobalUserVariable(definition.name))
                candidate.removeVariable(definition.name);
            break;
        case Kind::Function:
            if (!evaluator->isGlobalUserFunction(definition.name))
                candidate.removeUserFunction(definition.name);
            break;
        case Kind::Unit:
            if (!evaluator->isGlobalUserUnit(definition.name))
                candidate.removeUserUnit(definition.name);
            break;
        case Kind::None:
            break;
        }
        historySetsAnswer |= definition.kind != Kind::Function && definition.kind != Kind::Unit
            && !entry.result().isNan() && !Evaluator::isCommentOnlyExpression(entry.expr());
    }
    if (historySetsAnswer)
        candidate.removeVariable(ans);

    // The prefix retains its stored results, including nondeterministic ones.
    // Function and unit definitions also need their evaluator state restored.
    for (int i = 0; i < startIndex; ++i) {
        const HistoryEntry& entry = entries.at(i);
        const auto& definition = prefixDefinitions.at(i);
        context.apply(entry.contextRef());
        if (definition.kind == Kind::Function || definition.kind == Kind::Unit) {
            evaluator->setExpression(evaluator->autoFix(entry.expr()));
            evaluator->evalUpdateAns();
            if (!evaluator->error().isEmpty())
                return {false, i, evaluator->error()};
            continue;
        }
        if (entry.result().isNan() || Evaluator::isCommentOnlyExpression(entry.expr()))
            continue;
        if (definition.kind == Kind::Variable)
            evaluator->setVariable(definition.name, entry.result(), Variable::UserDefined, definition.description);
        evaluator->setVariable(ans, entry.result(), Variable::BuiltIn);
    }

    const auto replay = candidate.replayHistoryEntries(entries, startIndex, formatEntry, input, true);
    if (replay.success)
        *this = candidate;
    return replay;
}

HistoryReplayResult Session::moveHistoryEntry(int from, int to, const HistoryFormatter& formatEntry)
{
    if (from < 0 || from >= historySize() || to < 0 || to >= historySize() || qAbs(from - to) != 1)
        return {false, -1, QCoreApplication::translate("MainWindow", "Invalid history position")};

    const bool movesComment = Evaluator::isCommentOnlyExpression(historyEntryAtRef(from).expr())
        || Evaluator::isCommentOnlyExpression(historyEntryAtRef(to).expr());
    if (movesComment) {
        normalizeHistoryOrder();
        m_history.move(from, to);
        const QString ans = QStringLiteral("ans");
        return {true, -1, {}, hasVariable(ans) && !getVariable(ans).value().isNan()};
    }

    QList<HistoryEntry> entries = historyToList();
    entries.move(from, to);
    return rewriteHistoryInOrder(entries, qMin(from, to), formatEntry, ReplayInput::SavedEntries);
}

HistoryReplayResult Session::insertHistoryExpression(
    int index, const HistoryEntry& entry, const HistoryFormatter& formatEntry)
{
    const int size = historySize();
    if (index < 0 || index > size)
        return {false, -1, QCoreApplication::translate("MainWindow", "Invalid history position")};
    if (index == 0 && historyLimit() > 0 && size >= historyLimit()) {
        return {false, index, QCoreApplication::translate(
            "MainWindow", "Increase the history size limit to insert before the oldest entry.")};
    }

    if (Evaluator::isCommentOnlyExpression(entry.expr())) {
        ScopedEvaluationContext context(*Settings::instance());
        context.apply(entry.contextRef());
        HistoryEntry comment(entry.expr(), CMath::nan(), {}, entry.contextRef());
        if (formatEntry) {
            const Evaluator commentEvaluator;
            formatEntry(comment, commentEvaluator);
        }
        insertHistoryEntry(index, comment);
        const QString ans = QStringLiteral("ans");
        return {true, -1, {}, hasVariable(ans) && !getVariable(ans).value().isNan()};
    }

    QList<HistoryEntry> entries = historyToList();
    entries.insert(index, entry);
    return rewriteHistoryInOrder(entries, index, formatEntry, ReplayInput::EditedFirstEntry);
}

void Session::applyHistoryLimit()
{
    if (hasSavedHistory()) {
        // Drop the oldest deferred entries, as trimming loaded ones would.
        if (m_historyLimit > 0) {
            m_savedHistoryFirst = qMax(m_savedHistoryFirst,
                                       m_savedHistory.size() - m_historyLimit);
        }
        return;
    }
    normalizeHistoryOrder();
    trimHistory(m_history, historyLimit());
}

void Session::clearHistory()
{
    // Keep the rest of an unread file's contents.
    loadDeferredFile();
    m_history.clear();
    m_historyHead = 0;
    m_savedHistory = QJsonArray();
    m_savedHistoryFirst = 0;
}

void Session::addUserFunction(const UserFunction &func)
{
    if(func.opcodes.isEmpty()) {
        // We need to compile the function, so pretend the user typed it.
        QString expression = func.name() + "(" + func.arguments().join(";") + ")=" + func.expression();
        if (!func.description().isEmpty())
            expression += " ? " + func.description();
        evaluator()->setExpression(expression);
        // The function was checked when it was defined, and units it refers
        // to may not exist yet (e.g. global units are applied afterwards).
        evaluator()->setSkipUserFunctionDryRun(true);
        evaluator()->eval();
    } else {
        evaluator()->symbolContext().functions().add(func);
    }
}

void Session::removeUserFunction(const QString &str)
{
    evaluator()->symbolContext().functions().remove(str);
}

void Session::clearUserFunctions()
{
    evaluator()->symbolContext().functions().clear();
}

bool Session::hasUserFunction(const QString &str) const
{
    return evaluator()->symbolContext().functions().contains(str);
}

QList<UserFunction> Session::UserFunctionsToList() const
{
    return evaluator()->symbolContext().functions().toList();
}

const UserFunction * Session::getUserFunction(const QString &fname) const
{
    return evaluator()->symbolContext().functions().get(fname);
}

void Session::addUserUnit(const UserUnit& unit)
{
    const QString name = unit.name();
    if (name.isEmpty())
        return;
    evaluator()->symbolContext().units().add(unit);
}

void Session::removeUserUnit(const QString& name)
{
    evaluator()->symbolContext().units().remove(name);
}

void Session::clearUserUnits()
{
    evaluator()->symbolContext().units().clear();
}

bool Session::hasUserUnit(const QString& name) const
{
    return evaluator()->symbolContext().units().contains(name);
}

QList<UserUnit> Session::userUnitsToList() const
{
    return evaluator()->symbolContext().units().toList();
}

const UserUnit* Session::getUserUnit(const QString& name) const
{
    return evaluator()->symbolContext().units().get(name);
}
