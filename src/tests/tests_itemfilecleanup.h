// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "testinterface.h"

#include <QObject>

class ItemFileCleanupTests final : public QObject
{
    Q_OBJECT

public:
    explicit ItemFileCleanupTests(const TestInterfacePtr &, QObject *parent = nullptr);

private slots:
    void keepsReferencesAcrossBatches() const;
    void invalidatesOnSave() const;
    void skipsCleanupWhileSaving() const;
    void invalidatesOnMoveAndRemove() const;
    void changedTabsAndRootStopCleanup() const;
    void unreadableIndexStopsCleanup() const;
    void invalidItemHeaderStopsCleanup() const;
};
