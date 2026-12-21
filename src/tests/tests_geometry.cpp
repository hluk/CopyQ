// SPDX-License-Identifier: GPL-3.0-or-later

#include "test_utils.h"
#include "tests.h"
#include "tests_common.h"

#include "gui/geometry.h"

#include <QByteArray>
#include <QPoint>

// Real QWidget::saveGeometry() data (Qt 6.4) for a window with the frame at
// 2512,281 and the client area at 2512,318 (37px title bar).
// restoreWindowGeometry() needs the frame position to restore the position of
// a window that is still hidden.
void CoreTests::savedWindowFrameTopLeft()
{
    const auto geometry = QByteArray::fromHex(
        "01d9d0cb00030000000009d00000011900000c54000002e2"
        "000009d00000013e00000c54000002e200000000000000000780"
        "000009d00000013e00000c54000002e2");

    QPoint topLeft;
    QVERIFY( ::savedWindowFrameTopLeft(geometry, &topLeft) );
    QCOMPARE( topLeft, QPoint(2512, 281) );

    QVERIFY( !::savedWindowFrameTopLeft(QByteArray(), &topLeft) );
    QVERIFY( !::savedWindowFrameTopLeft(QByteArrayLiteral("not a window geometry"), &topLeft) );
    QVERIFY( !::savedWindowFrameTopLeft(geometry.left(16), &topLeft) );
}
