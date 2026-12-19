// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "tests/testinterface.h"

#include <QObject>

class PortalShortcutsTests final : public QObject
{
    Q_OBJECT

public:
    explicit PortalShortcutsTests(const TestInterfacePtr &test, QObject *parent = nullptr);

private slots:
    void initTestCase();
    void cleanupTestCase();
    void init();
    void cleanup();

    void serviceOwnerChangeDuringCreateSession();

private:
    TestInterfacePtr m_test;
};
