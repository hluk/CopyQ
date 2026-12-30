// SPDX-License-Identifier: GPL-3.0-or-later
#include "tests_action.h"

#include "common/action.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QPointer>
#include <QTest>
#include <QThread>
#include <QTimer>

#include <memory>

namespace {

void startWaitingAction(Action *action)
{
    // A bounded child process that never starts a server or accesses the clipboard.
    action->setCommand(QStringList{
        QCoreApplication::applicationFilePath(),
        QStringLiteral("--action-wait-helper"),
        QStringLiteral("30000"),
    });
    action->start();
}

} // namespace

ActionTests::ActionTests(const TestInterfacePtr &, QObject *parent)
    : QObject(parent)
{
    setProperty("CopyQ_test_id", QStringLiteral("action"));
}

void ActionTests::reentrantWaitTimesOut() const
{
    Action action;
    startWaitingAction(&action);
    QVERIFY(action.isRunning());

    QObject callbackContext;
    qint64 elapsed = -1;
    bool nestedResult = true;
    bool processedEvent = false;
    bool nestedWaitProcessedEvents = false;
    QTimer::singleShot(0, &callbackContext, [&action, &callbackContext, &elapsed,
            &nestedResult, &processedEvent, &nestedWaitProcessedEvents] {
        QTimer::singleShot(0, &callbackContext, [&processedEvent] { processedEvent = true; });
        QElapsedTimer timer;
        timer.start();
        nestedResult = action.waitForFinished(100);
        elapsed = timer.elapsed();
        nestedWaitProcessedEvents = processedEvent;
        action.requestKill();
    });

    const bool finished = action.waitForFinished(5000);
    // Allow for timer granularity, but reject an immediate failure on re-entry.
    QVERIFY(elapsed >= 50);
    QVERIFY(!nestedResult);
    QVERIFY(!nestedWaitProcessedEvents);
    QVERIFY(finished);
}

void ActionTests::reentrantWaitDuringShutdown() const
{
    int loopLevel = -1;
    bool processedEvent = false;
    bool nestedWaitProcessedEvents = true;
    bool finished = false;

    // Quit a worker's event loop without shutting down the test runner.
    std::unique_ptr<QThread> thread(QThread::create([&] {
        Action action;
        startWaitingAction(&action);
        const auto waitAgain = [&] {
            loopLevel = QThread::currentThread()->loopLevel();
            // Returning from a nested wait must not clear the outer guard either.
            action.waitForFinished(0);
            QTimer::singleShot(0, &action, [&] {
                processedEvent = true;
                action.requestKill();
            });
            action.waitForFinished(100);
            nestedWaitProcessedEvents = processedEvent;
        };
        QTimer::singleShot(0, &action, [&action, waitAgain] {
            QThread::currentThread()->quit();
            // Run from the fallback loop after QEventLoop::exec() returns.
            QTimer::singleShot(0, &action, waitAgain);
        });
        finished = action.waitForFinished(5000);
    }));
    thread->start();
    thread->wait();

    QCOMPARE(loopLevel, 0);
    QVERIFY(!nestedWaitProcessedEvents);
    QVERIFY(processedEvent);
    QVERIFY(finished);
}

void ActionTests::reentrantWaitFinishesNormally() const
{
    Action action;
    // The first child exiting must not end the wait for the whole action.
    action.setCommand(
        QStringLiteral("%1 --action-wait-helper 200; %1 --action-wait-helper 50"),
        {QCoreApplication::applicationFilePath()});
    action.start();
    QVERIFY(action.isRunning());

    bool nestedResult = false;
    QTimer::singleShot(0, &action, [&action, &nestedResult] {
        nestedResult = action.waitForFinished(5000) && !action.isRunning();
    });

    QVERIFY(action.waitForFinished(5000));
    QVERIFY(nestedResult);
    QVERIFY(!action.actionFailed());
    QCOMPARE(action.exitCode(), 0);
}

void ActionTests::unboundedReentrantWaitHandlesEvents() const
{
    Action action;
    startWaitingAction(&action);
    QVERIFY(action.isRunning());

    bool nestedResult = false;
    int outerLevel = -1;
    int nestedLevel = -1;
    QTimer::singleShot(0, &action, [&action, &nestedResult, &outerLevel, &nestedLevel] {
        outerLevel = QThread::currentThread()->loopLevel();
        QTimer::singleShot(0, &action, [&action, &nestedLevel] {
            nestedLevel = QThread::currentThread()->loopLevel();
            action.requestKill();
        });
        nestedResult = action.waitForFinished() && !action.isRunning();
    });

    QVERIFY(action.waitForFinished(5000));
    QVERIFY(nestedResult);
    QCOMPARE(nestedLevel, outerLevel);
}

void ActionTests::timeoutAllowsAnotherWait() const
{
    Action action;
    startWaitingAction(&action);
    QVERIFY(action.isRunning());
    QVERIFY(!action.waitForFinished(0));

    QTimer::singleShot(0, &action, &Action::requestKill);
    QVERIFY(action.waitForFinished(5000));
    QVERIFY(action.waitForFinished(0));
}

void ActionTests::differentActionsCanWait() const
{
    Action first;
    Action second;
    startWaitingAction(&first);
    startWaitingAction(&second);
    QVERIFY(first.isRunning());
    QVERIFY(second.isRunning());

    QObject callbackContext;
    bool nestedResult = false;
    QTimer::singleShot(0, &callbackContext, [&first, &second, &nestedResult] {
        QTimer::singleShot(0, &second, &Action::requestKill);
        nestedResult = second.waitForFinished(5000);
        first.requestKill();
    });

    QVERIFY(first.waitForFinished(5000));
    QVERIFY(nestedResult);
}

void ActionTests::deletedWhileWaiting() const
{
    QObject callbackContext;
    auto action = std::make_unique<Action>();
    const QPointer<Action> observer = action.get();
    startWaitingAction(action.get());
    QVERIFY(action->isRunning());

    // Destruction must wake the wait even without an actionFinished signal.
    // Start the watchdog after destruction so process teardown time is irrelevant.
    QTimer watchdog;
    watchdog.setSingleShot(true);
    QTimer::singleShot(0, &callbackContext, [&action, &watchdog] {
        action->blockSignals(true);
        action->requestKill();
        action.reset();
        watchdog.start(100);
    });
    const bool finished = action->waitForFinished(2000);
    QVERIFY(observer.isNull());
    QVERIFY(finished);
    QVERIFY(watchdog.isActive());
}
