// SPDX-License-Identifier: GPL-3.0-or-later

#include "tests_elidetext.h"

#include "common/common.h"

#include <QFont>
#include <QTest>

namespace {

QString elide(const QString &text, int maxLines)
{
    // Wide enough so that no line is shortened.
    const int maxWidthPixels = 10000;
    return elideText(text, QFont(), QString(), false, maxWidthPixels, maxLines);
}

} // namespace

ElideTextTests::ElideTextTests(const TestInterfacePtr &, QObject *parent)
    : QObject(parent)
{
    setProperty("CopyQ_test_id", QStringLiteral("elidetext"));
}

void ElideTextTests::maxLines()
{
    const QString text = QStringLiteral("line 1\nline 2\nline 3\nline 4\nline 5");
    QCOMPARE( elide(text, 1), QStringLiteral("line 1...") );
    QCOMPARE( elide(text, 2), QStringLiteral("line 1\nline 2...") );
    QCOMPARE( elide(text, 3), QStringLiteral("line 1\nline 2\nline 3...") );
    QCOMPARE( elide(text, 5), text );
    QCOMPARE( elide(text, 6), text );

    // Lines are counted from the first non-empty line, including empty lines
    // in between, and the common indentation is removed.
    const QString indentedText = QStringLiteral("\n  line 1\n\n  line 2\n  line 3");
    QCOMPARE( elide(indentedText, 1), QStringLiteral("...line 1...") );
    QCOMPARE( elide(indentedText, 2), QStringLiteral("...line 1...") );
    QCOMPARE( elide(indentedText, 3), QStringLiteral("...\nline 1\n\nline 2...") );
    QCOMPARE( elide(indentedText, 4), QStringLiteral("...\nline 1\n\nline 2\nline 3") );
}
