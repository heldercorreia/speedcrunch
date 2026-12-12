// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CORE_STARTUPDIAGNOSTICS_H
#define CORE_STARTUPDIAGNOSTICS_H

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QString>
#include <QVector>

#include <atomic>
#include <memory>
#include <type_traits>

class QObject;

// Startup diagnostics use fixed phase names and aggregate repeated work.
namespace StartupDiagnostics {

struct Phase {
    QString name;
    bool worker = false;
    qint64 firstStartNs = 0;
    qint64 totalNs = 0;
    qint64 longestNs = 0;
    int calls = 0;
    int running = 0;
};

struct AppearanceCall {
    QString name;
    QString context;
    int widgetId = 0;
    int parentCall = 0;
    qint64 startNs = 0;
    qint64 durationNs = 0;
    // -1 means no comparison, 0 means first call, 1 changed, 2 unchanged.
    int inputs = -1;
    QString inputChanges;
    bool finished = false;
};

struct AppearanceAssignment {
    int call = 0;
    int widgetId = 0;
    bool palette = false;
    int changed = 0;
    int unchanged = 0;
    int skipped = 0;
};

struct Snapshot {
    QVector<Phase> phases;
    QVector<AppearanceCall> appearanceCalls;
    QVector<AppearanceAssignment> appearanceAssignments;
    int omittedAppearanceRecords = 0;
    qint64 elapsedNs = 0;
    qint64 firstPaintNs = -1;
    bool started = false;
    bool complete = false;
};

bool isEnabled();

class Batch;

namespace Detail {
extern std::atomic_bool recording;
extern thread_local Batch* activeBatch;
}

inline bool isRecording() { return Detail::recording.load(); }

void begin();
int appearanceObjectId(const QObject* object);

class Scope {
public:
    explicit Scope(const char* name)
    {
        if (isRecording())
            start(name);
    }

    ~Scope() { finish(); }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

    void next(const char* name)
    {
        finish();
        if (isRecording())
            start(name);
    }

    void finish()
    {
        if (m_index >= 0)
            finishActive();
    }

private:
    void start(const char* name);
    void finishActive();

    [[maybe_unused]] quint64 m_generation = 0;
    [[maybe_unused]] qint64 m_startNs = 0;
    int m_index = -1;
};

// Collect short, repeated phases locally. Merge once so each history field
// does not need to lock or search the shared startup report.
class Batch {
public:
    Batch()
    {
        if (isRecording())
            start();
    }

    ~Batch()
    {
        if (m_active)
            finish();
    }

    Batch(const Batch&) = delete;
    Batch& operator=(const Batch&) = delete;

private:
    friend class BatchedScope;
    void start();
    void finish();

    [[maybe_unused]] QElapsedTimer m_clock;
    QHash<const char*, int> m_indices;
    QVector<Phase> m_phases;
    [[maybe_unused]] Batch* m_previous = nullptr;
    [[maybe_unused]] quint64 m_generation = 0;
    [[maybe_unused]] qint64 m_startNs = 0;
    bool m_active = false;
};

// A BatchedScope records only while a Batch is active on the same thread.
class BatchedScope {
public:
    explicit BatchedScope(const char* name)
    {
        if (Batch* batch = Detail::activeBatch)
            start(name, batch);
    }

    ~BatchedScope() { finish(); }
    BatchedScope(const BatchedScope&) = delete;
    BatchedScope& operator=(const BatchedScope&) = delete;

    void next(const char* name)
    {
        finish();
        if (Batch* batch = Detail::activeBatch)
            start(name, batch);
    }

private:
    void start(const char* name, Batch* batch);
    void finishActive();

    void finish()
    {
        if (m_batch)
            finishActive();
    }

    Batch* m_batch = nullptr;
    [[maybe_unused]] qint64 m_startNs = 0;
    [[maybe_unused]] int m_index = -1;
};

// Context names are fixed at call sites. No user text goes into the report.
class AppearanceContext {
public:
    explicit AppearanceContext(const char* name);
    ~AppearanceContext();
    AppearanceContext(const AppearanceContext&) = delete;
    AppearanceContext& operator=(const AppearanceContext&) = delete;

private:
    QString m_previous;
    [[maybe_unused]] bool m_active = false;
};

class AppearanceScope {
public:
    AppearanceScope(const char* name, QObject* widget = nullptr, const QByteArray& inputs = {});
    template <typename Factory,
              std::enable_if_t<std::is_invocable_r_v<QByteArray, Factory>, int> = 0>
    AppearanceScope(const char* name, QObject* widget, Factory&& inputs)
        : AppearanceScope(name, widget, isRecording() ? inputs() : QByteArray())
    {}
    ~AppearanceScope();
    AppearanceScope(const AppearanceScope&) = delete;
    AppearanceScope& operator=(const AppearanceScope&) = delete;

    void observeInputs(const char* category, const QByteArray& inputs);
    template <typename Factory,
              std::enable_if_t<std::is_invocable_r_v<QByteArray, Factory>, int> = 0>
    void observeInputs(const char* category, Factory&& inputs)
    {
        if (m_index >= 0)
            observeInputs(category, inputs());
    }

private:
    Scope m_timing;
    [[maybe_unused]] int m_previous = -1;
    int m_index = -1;
    [[maybe_unused]] quint64 m_generation = 0;
    [[maybe_unused]] bool m_active = false;
};

void appearanceAssignment(QObject* widget, bool palette, bool changed, bool skipped);
qint64 now();
void recordPhase(const char* name, qint64 startNs, qint64 endNs);

inline std::shared_ptr<Scope> task(const char* name)
{
    return isRecording() ? std::make_shared<Scope>(name) : nullptr;
}

void firstPaintFinished();
void finishWhenIdle();
Snapshot snapshot();

} // namespace StartupDiagnostics

#endif
