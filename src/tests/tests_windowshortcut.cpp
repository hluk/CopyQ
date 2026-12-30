// SPDX-License-Identifier: GPL-3.0-or-later
#include "tests_windowshortcut.h"

#include "common/action.h"
#include "common/actionhandlerenums.h"
#include "common/actiontablemodel.h"
#include "common/command.h"
#include "common/globalshortcutcommands.h"

#include <QTest>

WindowShortcutTests::WindowShortcutTests(const TestInterfacePtr &, QObject *parent)
    : QObject(parent)
{
    setProperty("CopyQ_test_id", QStringLiteral("windowshortcut"));
}

#ifdef COPYQ_GLOBAL_SHORTCUTS
void WindowShortcutTests::onlyUnmodifiedToggleMatches() const
{
    Command toggle;
    for (const auto &command : globalShortcutCommands()) {
        if (command.internalId == "copyq_global_toggle")
            toggle = command;
        else
            QVERIFY(!isDefaultToggleShortcut(command));
    }
    QVERIFY(isDefaultToggleShortcut(toggle));
    toggle.globalShortcuts = QStringList{QStringLiteral("Ctrl+Shift+F6"), QStringLiteral("Alt+J")};
    toggle.icon = QStringLiteral("custom icon");
    QVERIFY(isDefaultToggleShortcut(toggle));

    auto changed = toggle;
    changed.internalId.clear();
    QVERIFY(!isDefaultToggleShortcut(changed));
    changed = toggle;
    changed.cmd += QStringLiteral("; add('other effect')");
    QVERIFY(!isDefaultToggleShortcut(changed));
    changed = toggle;
    changed.wait = true;
    QVERIFY(!isDefaultToggleShortcut(changed));
    changed = toggle;
    changed.output = QStringLiteral("text/plain");
    QVERIFY(!isDefaultToggleShortcut(changed));
    changed = toggle;
    changed.inMenu = true;
    QVERIFY(!isDefaultToggleShortcut(changed));
    changed = toggle;
    changed.enable = false;
    QVERIFY(!isDefaultToggleShortcut(changed));
}
#endif

void WindowShortcutTests::completedActionsKeepOrderedIds() const
{
    ActionTableModel model;
    model.setMaxRowCount(4);
    Action running;
    running.setId(model.actionAboutToStart(&running));
    model.actionStarted(&running);
    for (int i = 0; i < 25; ++i) {
        model.actionFinished(QStringLiteral("Toggle window"));
        const auto last = model.index(model.rowCount() - 1, ActionHandlerColumn::name);
        QCOMPARE(last.data(ActionHandlerRole::id).toInt(), running.id() + i + 1);
        QCOMPARE(last.data(ActionHandlerRole::status).toInt(), int(ActionState::Finished));
    }
    Action next;
    next.setId(model.actionAboutToStart(&next));
    QCOMPARE(next.id(), running.id() + 26);
    model.actionStarted(&next);
    model.actionFinished(&running);
    QCOMPARE(model.index(0, 0).data(ActionHandlerRole::status).toInt(), int(ActionState::Finished));
    QCOMPARE(model.index(model.rowCount() - 1, 0).data(ActionHandlerRole::status).toInt(),
             int(ActionState::Running));
    model.actionFinished(&next);
}
