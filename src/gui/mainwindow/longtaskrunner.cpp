// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/mainwindow/longtaskrunner.h"

#include "core/evaluator/evaluator.h"

#include <QApplication>
#include <QCoreApplication>
#include <QProgressDialog>
#include <QTimer>
#include <QWidget>

#include <atomic>
#include <chrono>
#include <exception>
#include <thread>

namespace {

class Text {
    Q_DECLARE_TR_FUNCTIONS(LongTaskRunner)
};

// Most work ends before anyone would notice, without any dialog.
constexpr auto QuietWait = std::chrono::milliseconds(400);

void runWithProgress(const Evaluator::LongTask& task)
{
    std::atomic<bool> cancel{false};
    std::atomic<bool> done{false};
    std::exception_ptr failure;
    // The task only does algebra with its own data, so it can run here.
    std::thread worker([&]() {
        try {
            task(cancel);
        } catch (...) {
            failure = std::current_exception();
        }
        done.store(true);
    });

    const auto quietEnd = std::chrono::steady_clock::now() + QuietWait;
    while (!done.load() && std::chrono::steady_clock::now() < quietEnd)
        std::this_thread::sleep_for(std::chrono::milliseconds(2));

    if (!done.load()) {
        QWidget* parent = QApplication::activeWindow();
        QProgressDialog dialog(Text::tr("Calculating…"), Text::tr("Cancel"), 0, 0, parent);
        dialog.setWindowTitle(QCoreApplication::applicationName());
        dialog.setWindowModality(Qt::ApplicationModal);
        dialog.setMinimumDuration(0);
        dialog.setAutoClose(false);
        dialog.setAutoReset(false);
        // The work checks the flag often, so it ends soon after.
        QObject::connect(&dialog, &QProgressDialog::canceled, &dialog, [&]() { cancel.store(true); });
        QTimer poll;
        QObject::connect(&poll, &QTimer::timeout, &dialog, [&]() {
            if (done.load())
                dialog.done(0);
        });
        poll.start(20);
        dialog.exec();
        // The dialog can close in other ways; the work must stop then too.
        if (!done.load())
            cancel.store(true);
    }
    worker.join();
    if (failure)
        std::rethrow_exception(failure);
}

} // namespace

void LongTaskRunner::install()
{
    Evaluator::setLongTaskRunner(runWithProgress);
}
