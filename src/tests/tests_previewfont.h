// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "testinterface.h"

#ifdef Q_OS_WIN
#include <QObject>

class PreviewFontTests final : public QObject
{
    Q_OBJECT
public:
    explicit PreviewFontTests(const TestInterfacePtr &, QObject *parent = nullptr);

private slots:
    void leavesPlainTextAndSingleFontAlone();
    void choosesInstalledFamilyWithoutChangingSelection();
    void leavesComplexTextAndObjectsAlone();
    void respectsSubstitutions();
    void leavesMissingFamiliesToQt();
    void handlesMultipleBlocks();
    void combinesColorChangesWithoutCoveringMissingGlyphs();
};
#endif
