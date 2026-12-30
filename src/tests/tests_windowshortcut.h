// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "testinterface.h"

#include <QObject>

class WindowShortcutTests final : public QObject
{
    Q_OBJECT

public:
    explicit WindowShortcutTests(const TestInterfacePtr &, QObject *parent = nullptr);

private slots:
#ifdef COPYQ_GLOBAL_SHORTCUTS
    void onlyUnmodifiedToggleMatches() const;
#endif
    void completedActionsKeepOrderedIds() const;
};
