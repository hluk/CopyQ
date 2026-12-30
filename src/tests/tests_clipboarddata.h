// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "testinterface.h"

#include <QObject>

class ClipboardDataTests final : public QObject {
    Q_OBJECT
public:
    explicit ClipboardDataTests(const TestInterfacePtr &test, QObject *parent = nullptr);

private slots:
    void initTestCase();
    void imageReadOnce();
    void imageFormatFallback();
    void animatedImageIsPreserved();
    void externalDataRoundTrip();
    void keepVerifiedFileReference();
};
