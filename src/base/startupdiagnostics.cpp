// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "base/startupdiagnostics.h"

#ifdef SPEEDCRUNCH_ENABLE_STARTUP_DIAGNOSTICS
#include <QCoreApplication>
#include <QMutex>
#include <QPointer>
#include <QThread>
#endif

namespace StartupDiagnostics {

std::atomic_bool Detail::recording{false};
thread_local Batch* Detail::activeBatch = nullptr;

#ifdef SPEEDCRUNCH_ENABLE_STARTUP_DIAGNOSTICS

bool isEnabled() { return true; }

namespace Detail {
namespace {

struct State {
    QMutex mutex;
    QElapsedTimer clock;
    QVector<Phase> phases;
    QVector<AppearanceCall> appearanceCalls;
    QVector<AppearanceAssignment> appearanceAssignments;
    QVector<QPointer<const QObject>> widgets;
    QHash<const QObject*, int> widgetIds;
    QHash<QString, QByteArray> previousInputs;
    QHash<quint64, int> assignmentIndices;
    int omittedAppearanceRecords = 0;
    quint64 generation = 0;
    int openScopes = 0;
    qint64 firstPaintNs = -1;
    qint64 finishedNs = 0;
};

State& state()
{
    static State value;
    return value;
}

thread_local QString appearanceContext;
thread_local int appearanceCall = -1;

int widgetId(State& state, const QObject* widget)
{
    if (!widget)
        return 0;
    const int previous = state.widgetIds.value(widget, 0);
    // A deleted widget's address can be reused during pane restoration.
    if (previous > 0 && state.widgets.at(previous - 1) == widget)
        return previous;
    if (state.widgets.size() >= 2048)
        return -1;
    state.widgets.append(QPointer<const QObject>(widget));
    const int id = state.widgets.size();
    state.widgetIds.insert(widget, id);
    return id;
}

int phaseIndex(State& state, const char* name, qint64 startNs)
{
    const bool worker = QCoreApplication::instance()
        && QThread::currentThread() != QCoreApplication::instance()->thread();
    const QString label = QString::fromLatin1(name);
    for (int i = 0; i < state.phases.size(); ++i) {
        if (state.phases[i].name == label && state.phases[i].worker == worker)
            return i;
    }
    state.phases.append(Phase{label, worker, startNs});
    return state.phases.size() - 1;
}

} // namespace
} // namespace Detail

void begin()
{
    auto& state = Detail::state();
    QMutexLocker lock(&state.mutex);
    ++state.generation;
    state.phases.clear();
    state.appearanceCalls.clear();
    state.appearanceAssignments.clear();
    state.widgets.clear();
    state.widgetIds.clear();
    state.previousInputs.clear();
    state.assignmentIndices.clear();
    state.omittedAppearanceRecords = 0;
    Detail::appearanceContext.clear();
    Detail::appearanceCall = -1;
    state.openScopes = 0;
    state.firstPaintNs = -1;
    state.finishedNs = 0;
    state.clock.start();
    Detail::recording.store(true);
}

int appearanceObjectId(const QObject* object)
{
    if (!isRecording())
        return -1;
    auto& state = Detail::state();
    QMutexLocker lock(&state.mutex);
    return Detail::widgetId(state, object);
}

void Scope::start(const char* name)
{
    auto& state = Detail::state();
    QMutexLocker lock(&state.mutex);
    if (!Detail::recording.load())
        return;
    m_generation = state.generation;
    m_startNs = state.clock.nsecsElapsed();
    m_index = Detail::phaseIndex(state, name, m_startNs);
    ++state.phases[m_index].running;
    ++state.openScopes;
}

void Scope::finishActive()
{
    auto& state = Detail::state();
    QMutexLocker lock(&state.mutex);
    if (m_generation == state.generation) {
        const qint64 elapsed = state.clock.nsecsElapsed() - m_startNs;
        auto& phase = state.phases[m_index];
        phase.totalNs += elapsed;
        phase.longestNs = qMax(phase.longestNs, elapsed);
        ++phase.calls;
        --phase.running;
        --state.openScopes;
    }
    m_index = -1;
}

void Batch::start()
{
    auto& state = Detail::state();
    QMutexLocker lock(&state.mutex);
    if (!Detail::recording.load())
        return;
    m_generation = state.generation;
    m_startNs = state.clock.nsecsElapsed();
    m_clock.start();
    ++state.openScopes;
    m_previous = Detail::activeBatch;
    Detail::activeBatch = this;
    m_active = true;
}

void Batch::finish()
{
    Detail::activeBatch = m_previous;
    auto& state = Detail::state();
    QMutexLocker lock(&state.mutex);
    if (m_generation != state.generation)
        return;
    for (const Phase& collected : m_phases) {
        int index = 0;
        while (index < state.phases.size()
               && (state.phases[index].name != collected.name
                   || state.phases[index].worker != collected.worker))
            ++index;
        if (index == state.phases.size()) {
            state.phases.append(collected);
        } else {
            auto& phase = state.phases[index];
            phase.firstStartNs = qMin(phase.firstStartNs, collected.firstStartNs);
            phase.totalNs += collected.totalNs;
            phase.longestNs = qMax(phase.longestNs, collected.longestNs);
            phase.calls += collected.calls;
        }
    }
    --state.openScopes;
}

void BatchedScope::start(const char* name, Batch* batch)
{
    m_batch = batch;
    m_index = m_batch->m_indices.value(name, -1);
    if (m_index < 0) {
        m_index = m_batch->m_phases.size();
        const bool worker = QCoreApplication::instance()
            && QThread::currentThread() != QCoreApplication::instance()->thread();
        m_batch->m_phases.append(Phase{QString::fromLatin1(name), worker});
        m_batch->m_indices.insert(name, m_index);
    }
    m_startNs = m_batch->m_clock.nsecsElapsed();
    auto& phase = m_batch->m_phases[m_index];
    if (phase.firstStartNs == 0)
        phase.firstStartNs = m_batch->m_startNs + m_startNs;
}

void BatchedScope::finishActive()
{
    const qint64 elapsed = m_batch->m_clock.nsecsElapsed() - m_startNs;
    auto& phase = m_batch->m_phases[m_index];
    phase.totalNs += elapsed;
    phase.longestNs = qMax(phase.longestNs, elapsed);
    ++phase.calls;
    m_batch = nullptr;
}

AppearanceContext::AppearanceContext(const char* name)
    : m_previous(Detail::appearanceContext), m_active(isRecording())
{
    if (m_active) {
        Detail::appearanceContext = m_previous.isEmpty()
            ? QString::fromLatin1(name)
            : m_previous + QStringLiteral(" / ") + QString::fromLatin1(name);
    }
}

AppearanceContext::~AppearanceContext()
{
    if (m_active)
        Detail::appearanceContext = m_previous;
}

AppearanceScope::AppearanceScope(const char* name, QObject* widget,
                                 const QByteArray& inputs)
    : m_timing(name), m_previous(Detail::appearanceCall)
{
    auto& state = Detail::state();
    if (!isRecording())
        return;
    QMutexLocker lock(&state.mutex);
    m_generation = state.generation;
    if (state.appearanceCalls.size() >= 512) {
        ++state.omittedAppearanceRecords;
        Detail::appearanceCall = -1;
        m_active = true;
        return;
    }
    const int id = Detail::widgetId(state, widget);
    AppearanceCall call;
    call.name = QString::fromLatin1(name);
    call.context = Detail::appearanceContext.isEmpty()
        ? QStringLiteral("Other startup callbacks") : Detail::appearanceContext;
    call.widgetId = id;
    call.parentCall = m_previous + 1;
    call.startNs = state.clock.nsecsElapsed();
    if (!inputs.isEmpty() && id >= 0) {
        const QString key = call.name + QString::number(id);
        const auto previous = state.previousInputs.constFind(key);
        call.inputs = previous == state.previousInputs.constEnd()
            ? 0 : (*previous == inputs ? 2 : 1);
        state.previousInputs.insert(key, inputs);
    }
    m_index = state.appearanceCalls.size();
    state.appearanceCalls.append(call);
    Detail::appearanceCall = m_index;
    m_active = true;
}

AppearanceScope::~AppearanceScope()
{
    if (!m_active)
        return;
    Detail::appearanceCall = m_previous;
    auto& state = Detail::state();
    QMutexLocker lock(&state.mutex);
    if (m_index >= 0 && m_generation == state.generation) {
        auto& call = state.appearanceCalls[m_index];
        call.durationNs = state.clock.nsecsElapsed() - call.startNs;
        call.finished = true;
    }
}

void AppearanceScope::observeInputs(const char* category, const QByteArray& inputs)
{
    if (m_index < 0 || inputs.isEmpty())
        return;
    auto& state = Detail::state();
    QMutexLocker lock(&state.mutex);
    if (m_generation != state.generation)
        return;
    auto& call = state.appearanceCalls[m_index];
    if (call.widgetId < 0)
        return;
    const QString label = QString::fromLatin1(category);
    const QString key = call.name + QString::number(call.widgetId) + label;
    const auto previous = state.previousInputs.constFind(key);
    const QString change = previous == state.previousInputs.constEnd()
        ? QStringLiteral("first")
        : (*previous == inputs ? QStringLiteral("unchanged") : QStringLiteral("changed"));
    state.previousInputs.insert(key, inputs);
    if (!call.inputChanges.isEmpty())
        call.inputChanges += QLatin1Char(' ');
    call.inputChanges += label + QLatin1Char('=') + change;
}

void appearanceAssignment(QObject* widget, bool palette, bool changed, bool skipped)
{
    if (!isRecording() || Detail::appearanceCall < 0)
        return;
    auto& state = Detail::state();
    QMutexLocker lock(&state.mutex);
    const int id = Detail::widgetId(state, widget);
    const int call = Detail::appearanceCall + 1;
    if (id < 0) {
        ++state.omittedAppearanceRecords;
        return;
    }
    const quint64 key = (quint64(call) << 32) | (quint64(id) << 1) | quint64(palette);
    int index = state.assignmentIndices.value(key, -1);
    if (index < 0) {
        if (state.appearanceAssignments.size() >= 2048) {
            ++state.omittedAppearanceRecords;
            return;
        }
        index = state.appearanceAssignments.size();
        state.appearanceAssignments.append(AppearanceAssignment{call, id, palette});
        state.assignmentIndices.insert(key, index);
    }
    auto& assignment = state.appearanceAssignments[index];
    if (skipped)
        ++assignment.skipped;
    else if (changed)
        ++assignment.changed;
    else
        ++assignment.unchanged;
}

// Time on the startup clock, or -1 when not recording.
qint64 now()
{
    auto& state = Detail::state();
    QMutexLocker lock(&state.mutex);
    return Detail::recording.load() ? state.clock.nsecsElapsed() : -1;
}

// Record a phase whose boundaries come from events instead of a scope,
// such as the moment Qt reports a native window inside a Qt call.
void recordPhase(const char* name, qint64 startNs, qint64 endNs)
{
    if (startNs < 0 || endNs < startNs)
        return;
    auto& state = Detail::state();
    QMutexLocker lock(&state.mutex);
    if (!Detail::recording.load())
        return;
    auto& phase = state.phases[Detail::phaseIndex(state, name, startNs)];
    phase.firstStartNs = qMin(phase.firstStartNs, startNs);
    phase.totalNs += endNs - startNs;
    phase.longestNs = qMax(phase.longestNs, endNs - startNs);
    ++phase.calls;
}

void firstPaintFinished()
{
    auto& state = Detail::state();
    QMutexLocker lock(&state.mutex);
    if (!Detail::recording.load() || state.firstPaintNs >= 0)
        return;
    state.firstPaintNs = state.clock.nsecsElapsed();
}

// The dispatcher reaches this point after handling paints and queued callbacks.
void finishWhenIdle()
{
    auto& state = Detail::state();
    QMutexLocker lock(&state.mutex);
    if (!Detail::recording.load() || state.firstPaintNs < 0 || state.openScopes != 0)
        return;
    state.finishedNs = state.clock.nsecsElapsed();
    Detail::recording.store(false);
}

Snapshot snapshot()
{
    auto& state = Detail::state();
    QMutexLocker lock(&state.mutex);
    Snapshot result;
    result.started = state.clock.isValid();
    if (!result.started)
        return result;
    result.phases = state.phases;
    result.appearanceCalls = state.appearanceCalls;
    result.appearanceAssignments = state.appearanceAssignments;
    result.omittedAppearanceRecords = state.omittedAppearanceRecords;
    result.complete = !Detail::recording.load();
    result.elapsedNs = result.complete ? state.finishedNs : state.clock.nsecsElapsed();
    result.firstPaintNs = state.firstPaintNs;
    return result;
}

#else

bool isEnabled() { return false; }
void begin() {}
int appearanceObjectId(const QObject*) { return -1; }
void Scope::start(const char*) {}
void Scope::finishActive() {}
void Batch::start() {}
void Batch::finish() {}
void BatchedScope::start(const char*, Batch*) {}
void BatchedScope::finishActive() {}
AppearanceContext::AppearanceContext(const char*) {}
AppearanceContext::~AppearanceContext() = default;
AppearanceScope::AppearanceScope(const char* name, QObject*, const QByteArray&) : m_timing(name) {}
AppearanceScope::~AppearanceScope() = default;
void AppearanceScope::observeInputs(const char*, const QByteArray&) {}
void appearanceAssignment(QObject*, bool, bool, bool) {}
qint64 now() { return -1; }
void recordPhase(const char*, qint64, qint64) {}
void firstPaintFinished() {}
void finishWhenIdle() {}
Snapshot snapshot() { return {}; }

#endif

} // namespace StartupDiagnostics
