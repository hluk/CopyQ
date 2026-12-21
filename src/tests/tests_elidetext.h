// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "testinterface.h"

#include <QObject>

class ElideTextTests final : public QObject {
    Q_OBJECT
public:
    explicit ElideTextTests(const TestInterfacePtr &test = {}, QObject *parent = nullptr);
private slots:
    void maxLines();
};
