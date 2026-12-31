// SPDX-License-Identifier: GPL-3.0-or-later

#include "test_utils.h"
#include "tests.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QRegularExpression>
#include <QSettings>

#include "common/config.h"

#define DRAG(DRAG_PARENT, SOURCE, TARGET) do { \
    KEYS("mouse|PRESS|" SOURCE); \
    KEYS("mouse|DRAG|" SOURCE); \
    KEYS("isDraggingFrom|" DRAG_PARENT); \
    KEYS("mouse|RELEASE|" TARGET); \
} while(false)

#define ITEM(TEXT) "item|text=" TEXT

#define TAB(TEXT) "tab_tree_item|text=" TEXT

void CoreTests::tabTreeDragResize()
{
    RUN("config" << "tab_tree" << "true", "true\n");
    RUN("config" << "show_tab_item_count" << "true", "true\n");

    const auto tabName = QStringLiteral(
        "tab-with-a-very-long-name-that-would-otherwise-make-the-tab-tree-much-wider");
    RUN(QStringLiteral("config('tabs', ['%1'])").arg(tabName), tabName + "\n");
    RUN("tab" << tabName << "add" << "SYNTHETIC_ITEM_1" << "SYNTHETIC_ITEM_2", "");

    const auto widthExpression = QStringLiteral(
        "callPlugin('itemtests', 'widgetProperty', 'tab_tree', 'width')");
    const auto dragHandleToWidthCommand = [&widthExpression](
        const QString &targetWidthExpression, bool inverted = false)
    {
        const QString firstExpression = inverted ? widthExpression : targetWidthExpression;
        const QString secondExpression = inverted ? targetWidthExpression : widthExpression;
        return QStringLiteral(
            "print(callPlugin('itemtests', 'dragWidget', 'tab_tree_resize_handle',"
            " (%1) - (%2)))").arg(firstExpression, secondExpression);
    };

    WAIT_ON_OUTPUT(QStringLiteral("print(%1 > 120)").arg(widthExpression), "true");
    WAIT_ON_OUTPUT(
        "print(callPlugin('itemtests', 'widgetProperty', 'tab_tree_resize_handle', 'visible'))", "true");

    const auto counterVisibleCommand = QStringLiteral(
        "print(String(callPlugin('itemtests', 'widgetProperty', 'tab_item_counter', 'text')) == '2'"
        " && callPlugin('itemtests', 'widgetProperty', 'tab_item_counter', 'visible'))");
    const auto elidedTextExpression = QStringLiteral(
        "String(callPlugin('itemtests', 'widgetProperty', 'tab_tree_item', 'text'))"
        ".indexOf(String.fromCharCode(0x2026)) != -1");
    const auto toolTipExpression = QStringLiteral(
        "String(callPlugin('itemtests', 'widgetProperty', 'tab_tree_item', 'toolTip'))"
        ".indexOf('%1') != -1").arg(tabName);

    RUN(dragHandleToWidthCommand(QStringLiteral("120")), "true");
    WAIT_ON_OUTPUT(QStringLiteral("print(%1 <= 120)").arg(widthExpression), "true");
    WAIT_ON_OUTPUT(counterVisibleCommand, "true");
    WAIT_ON_OUTPUT(QStringLiteral("print(%1)").arg(elidedTextExpression), "true");
    WAIT_ON_OUTPUT(QStringLiteral("print(%1)").arg(toolTipExpression), "true");

    TEST( m_test->stopServer() );
    TEST( m_test->startServer() );
    RUN("show", "");

    WAIT_ON_OUTPUT(QStringLiteral("print(%1 <= 120)").arg(widthExpression), "true");
    WAIT_ON_OUTPUT(counterVisibleCommand, "true");
    WAIT_ON_OUTPUT(QStringLiteral("print(%1)").arg(elidedTextExpression), "true");
    WAIT_ON_OUTPUT(QStringLiteral("print(%1)").arg(toolTipExpression), "true");

    RUN(dragHandleToWidthCommand(QStringLiteral("1000")), "true");
    WAIT_ON_OUTPUT(QStringLiteral("print(%1 > 120)").arg(widthExpression), "true");
    WAIT_ON_OUTPUT(QStringLiteral("print(!%1)").arg(elidedTextExpression), "true");
    WAIT_ON_OUTPUT(QStringLiteral("print(!%1)").arg(toolTipExpression), "true");
    RUN(QStringLiteral(
        "settings('tab_tree_test_natural_width', %1);"
        "print(settings('tab_tree_test_natural_width') > 120)").arg(widthExpression), "true");

    RUN(dragHandleToWidthCommand(QStringLiteral("120")), "true");
    WAIT_ON_OUTPUT(QStringLiteral("print(%1 <= 120)").arg(widthExpression), "true");
    RUN("settings('tab_tree_test_wide_width', settings('tab_tree_test_natural_width') + 20)", "");
    RUN(dragHandleToWidthCommand(QStringLiteral("settings('tab_tree_test_wide_width')")), "true");
    WAIT_ON_OUTPUT(QStringLiteral("print(!%1)").arg(elidedTextExpression), "true");

    const auto longerTabName = tabName + QStringLiteral("-with-an-even-longer-suffix");
    RUN(QStringLiteral("config('tabs', ['%1','%2'])").arg(tabName, longerTabName),
        tabName + "\n" + longerTabName + "\n");
    WAIT_ON_OUTPUT(QStringLiteral(
        "print(%1 > settings('tab_tree_test_wide_width'))").arg(widthExpression), "true");
    WAIT_ON_OUTPUT(counterVisibleCommand, "true");
    RUN(QStringLiteral(
        "settings('tab_tree_test_current_natural_width', %1);"
        "print(settings('tab_tree_test_current_natural_width') > 120)").arg(widthExpression), "true");

    RUN("print(callPlugin('itemtests', 'moveToolBar', 'toolBarTabTree', 'right'))", "true");
    RUN(dragHandleToWidthCommand(QStringLiteral("120"), true), "true");
    WAIT_ON_OUTPUT(QStringLiteral("print(%1 <= 120)").arg(widthExpression), "true");
    WAIT_ON_OUTPUT(QStringLiteral("print(%1)").arg(elidedTextExpression), "true");

    RUN("print(callPlugin('itemtests', 'moveToolBar', 'toolBarTabTree', 'top'))", "true");
    WAIT_ON_OUTPUT(
        "print(!callPlugin('itemtests', 'widgetProperty', 'tab_tree_resize_handle', 'visible'))", "true");

    RUN("print(callPlugin('itemtests', 'moveToolBar', 'toolBarTabTree', 'left'))", "true");
    WAIT_ON_OUTPUT(
        "print(callPlugin('itemtests', 'widgetProperty', 'tab_tree_resize_handle', 'visible'))", "true");
    RUN(dragHandleToWidthCommand(
            QStringLiteral("settings('tab_tree_test_current_natural_width') + 20")), "true");
    WAIT_ON_OUTPUT(QStringLiteral("print(%1 > 120)").arg(widthExpression), "true");
    WAIT_ON_OUTPUT(QStringLiteral("print(!%1)").arg(elidedTextExpression), "true");
}

void CoreTests::dragNDropItemOrder()
{
    SKIP_ON_ENV("COPYQ_TESTS_SKIP_DRAG_AND_DROP");

    RUN("config" << "show_simple_items" << "true", "true\n");

    RUN("add" << "ITEM3" << "ITEM2" << "ITEM1", "");
    RUN("read(0,1,2,3)", "ITEM1\nITEM2\nITEM3\n");

    DRAG("ClipboardBrowser", ITEM("ITEM1"), ITEM("ITEM1"));
    RUN("read(0,1,2,3)", "ITEM1\nITEM2\nITEM3\n");

    DRAG("ClipboardBrowser", ITEM("ITEM1"), ITEM("ITEM2"));
    RUN("read(0,1,2,3)", "ITEM1\nITEM2\nITEM3\n");

    DRAG("ClipboardBrowser", ITEM("ITEM1"), ITEM("ITEM3"));
    RUN("read(0,1,2,3)", "ITEM2\nITEM1\nITEM3\n");
}

void CoreTests::dragNDropImageToTabTree()
{
    SKIP_ON_ENV("COPYQ_TESTS_SKIP_DRAG_AND_DROP");
    SKIP_ON_ENV("COPYQ_TESTS_SKIP_PNG");

    // Use image that is too big to be cloned from drag'n'drop data and that is
    // stored in a separate data file.
    QImage image({5000, 8}, QImage::Format_RGB32);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x)
            image.setPixel( x, y, qRgb(x % 251, x % 241, (x * y) % 239) );
    }
    QByteArray png;
    QBuffer buffer(&png);
    QVERIFY(buffer.open(QBuffer::WriteOnly));
    QVERIFY(image.save(&buffer, "PNG"));

    // Ignore files left by other processes.
    const QDir tempDir(QDir::tempPath());
    const QStringList nameFilter(QStringLiteral("CopyQ.*.png"));
    const QStringList oldFiles = tempDir.entryList(nameFilter, QDir::Files);
    const auto newFiles = [&]() {
        QStringList files = QDir(tempDir.path()).entryList(nameFilter, QDir::Files);
        for (const QString &file : oldFiles)
            files.removeAll(file);
        return files;
    };

    RUN("config" << "show_simple_items" << "true", "true\n");
    RUN("config" << "tab_tree" << "true", "true\n");
    RUN("config('tabs', ['TAB1','TAB2'])", "TAB1\nTAB2\n");
    RUN_WITH_INPUT("tab" << "TAB2" << "write" << "image/png" << "-", png, "");
    // Reload the image from the data file.
    RUN("unload" << "TAB2", "TAB2\n");
    RUN("setCurrentTab('TAB2')", "");
    WAIT_ON_OUTPUT("tab" << "TAB2" << "size", "1\n");

    KEYS("mouse|PRESS|item");
    KEYS("mouse|DRAG|item");
    KEYS("isDraggingFrom|ClipboardBrowser");

    // The file must be available to the target application.
    const QStringList files = newFiles();
    QCOMPARE(files.size(), 1);
    QCOMPARE(QImage(tempDir.filePath(files[0])).size(), image.size());

    // The item list can be unloaded before the target application reads the file.
    KEYS("mouse|RELEASE|" TAB("TAB1"));
    WAIT_ON_OUTPUT("tab" << "TAB1" << "size", "1\n");
    RUN("forceUnload" << "TAB2", "");
    QCOMPARE(newFiles(), files);

    // The item must be the same, without link to the temporary file.
    RUN("tab" << "TAB1" << "sha256sum(read('image/png', 0))",
        QCryptographicHash::hash(png, QCryptographicHash::Sha256).toHex() + "\n");
    RUN("tab" << "TAB1" << "read('text/uri-list', 0).length", "0\n");

    TEST( m_test->stopServer() );
    QCOMPARE(newFiles(), QStringList());
}

void CoreTests::dragNDropItemToTabTree()
{
    SKIP_ON_ENV("COPYQ_TESTS_SKIP_DRAG_AND_DROP");

    RUN("config" << "tab_tree" << "true", "true\n");
    RUN("config" << "show_simple_items" << "true", "true\n");
    RUN("config('tabs', ['TAB1','TAB2'])", "TAB1\nTAB2\n");

    RUN("tab" << "TAB1" << "add" << "ITEM0", "");
    RUN("tab" << "TAB2" << "add" << "ITEM3" << "ITEM2" << "ITEM1", "");
    RUN("tab" << "TAB2" << "selectItems" << "1" << "2", "true\n");
    RUN("setCurrentTab('TAB2')", "");

    DRAG("ClipboardBrowser", ITEM("ITEM2"), TAB("TAB1"));
    RUN("tab" << "TAB1" << "read(0,1,2,3)", "ITEM2\nITEM3\nITEM0\n");
    RUN("tab" << "TAB2" << "read(0,1,2,3)", "ITEM1\n\n\n");
}

void CoreTests::dragNDropTreeTab()
{
    SKIP_ON_ENV("COPYQ_TESTS_SKIP_DRAG_AND_DROP");

    RUN("config" << "tab_tree" << "true", "true\n");
    RUN("config('tabs', ['TAB1','TAB2'])", "TAB1\nTAB2\n");
    WAIT_ON_OUTPUT("tab", "TAB1\nTAB2\nCLIPBOARD\n");

    DRAG("tab_tree", TAB("TAB2"), TAB("TAB1"));
    RUN("tab", "TAB1\nTAB1/TAB2\nCLIPBOARD\n");
}

void CoreTests::dragNDropTreeTabNested()
{
    SKIP_ON_ENV("COPYQ_TESTS_SKIP_DRAG_AND_DROP");

    RUN("config" << "tab_tree" << "true", "true\n");
    RUN("config('tabs', ['a/b/c/d','a/b/c'])", "a/b/c/d\na/b/c\n");
    WAIT_ON_OUTPUT("tab", "a/b/c/d\na/b/c\nCLIPBOARD\n");

    DRAG("tab_tree", TAB("c"), TAB("a"));
    RUN("tab", "a/c\na/c/d\nCLIPBOARD\n");
}

void CoreTests::dragNDropTreeTabChildCollision()
{
    SKIP_ON_ENV("COPYQ_TESTS_SKIP_DRAG_AND_DROP");

    RUN("config" << "tab_tree" << "true", "true\n");

    // Create tabs where dragging group 'a' under 'b' would make
    // child 'a/x' collide with existing 'b/a/x'.
    RUN("config('tabs', ['a/x','b/a/x'])", "a/x\nb/a/x\n");
    WAIT_ON_OUTPUT("tab", "a/x\nb/a/x\nCLIPBOARD\n");

    // Add distinct data to each tab so we can verify nothing is lost.
    RUN("tab" << "a/x" << "add" << "DATA_AX", "");
    RUN("tab" << "b/a/x" << "add" << "DATA_BAX", "");

    // Drag group 'a' onto 'b' — child 'a/x' would become 'b/a/x'
    // which already exists, so the moved tab must be renamed to
    // avoid collision (e.g. 'b/a (1)/x').
    DRAG("tab_tree", TAB("a"), TAB("b"));

    // Both tabs' data must survive.
    // The original 'b/a/x' must keep its data.
    RUN("tab" << "b/a/x" << "read(0)", "DATA_BAX");

    // The moved tab was renamed to avoid collision;
    // verify it exists under a unique name and still has its data.
    QByteArray tabsOutput;
    TEST( m_test->getClientOutput(Args() << "tab", &tabsOutput) );
    const auto tabNames = QString::fromUtf8(tabsOutput).split('\n');

    // Find the renamed tab (not 'b/a/x', not 'CLIPBOARD', not empty).
    bool foundMovedTab = false;
    for (const auto &tabName : tabNames) {
        if (tabName.isEmpty() || tabName == "b/a/x" || tabName == "CLIPBOARD")
            continue;
        // The renamed tab should be under 'b/' and contain the original data.
        QVERIFY2(tabName.startsWith("b/"),
            qPrintable("Moved tab should be under 'b/' but is: " + tabName));
        RUN("tab" << tabName << "read(0)", "DATA_AX");
        foundMovedTab = true;
    }
    QVERIFY2(foundMovedTab, "Moved tab 'a/x' should exist under a unique name after collision");
}

void CoreTests::dragNDropTreeTabPartialRenameFailure()
{
    SKIP_ON_ENV("COPYQ_TESTS_SKIP_DRAG_AND_DROP");

    RUN("config" << "tab_tree" << "true", "true\n");

    // Two child tabs under 'a' plus an unrelated tab under 'b'
    // so group 'b' exists in the tree.
    RUN("config('tabs', ['a/x','a/y','b/z'])", "a/x\na/y\nb/z\n");
    WAIT_ON_OUTPUT("tab", "a/x\na/y\nb/z\nCLIPBOARD\n");

    // Add data to each tab.
    RUN("tab" << "a/x" << "add" << "DATA_AX", "");
    RUN("tab" << "a/y" << "add" << "DATA_AY", "");
    RUN("tab" << "b/z" << "add" << "DATA_BZ", "");

    // Plant a blocker file at the destination path for 'b/a/y'.
    // QFile::copy() will refuse to overwrite the existing file, making
    // moveItems() fail for that one tab while 'a/x' -> 'b/a/x' succeeds.
    const QString blockerPath = tabDataFileBasePath()
        + QString::fromUtf8(QByteArray("b/a/y").toBase64()).replace('/', '-')
        + QStringLiteral(".dat");
    QVERIFY(QFile(blockerPath).open(QIODevice::WriteOnly));

    // The ERROR log from moveItems() and the rollback warning are expected.
    m_test->ignoreErrors(QRegularExpression(
        "Failed to move.*Destination file exists|Rolling back tab renames"));

    // Drag group 'a' onto 'b'.
    // No tree-level group collision (b has no child 'a'), so renameToUnique
    // does NOT fire.  moveItems will fail for 'a/y' \u2192 'b/a/y' because the
    // destination .dat file already exists.
    DRAG("tab_tree", TAB("a"), TAB("b"));
    RUN("tab", "a/x\na/y\nb/z\nCLIPBOARD\n");

    // With all-or-nothing rollback, the entire group move is reverted.
    // Both 'a/x' and 'a/y' remain at their original paths with data intact.

    // Remove the blocker file before restart.
    QVERIFY(QFile::remove(blockerPath));

    TEST( m_test->stopServer() );
    TEST( m_test->startServer() );
    RUN("show", "");

    // All tabs must be at their original names with data intact.
    RUN("tab" << "a/x" << "read(0)", "DATA_AX");
    RUN("tab" << "a/y" << "read(0)", "DATA_AY");
    RUN("tab" << "b/z" << "read(0)", "DATA_BZ");

    RUN("tab", "a/x\na/y\nb/z\nCLIPBOARD\n");
    RUN("config('tabs')", "a/x\na/y\nb/z\nCLIPBOARD\n");
}

void CoreTests::dragNDropTreeTabKeepsCollapsedState()
{
    SKIP_ON_ENV("COPYQ_TESTS_SKIP_DRAG_AND_DROP");

    RUN("config" << "tab_tree" << "true", "true\n");
    RUN("config('tabs', ['a/b','a/c','x'])", "a/b\na/c\nx\n");
    WAIT_ON_OUTPUT("tab", "a/b\na/c\nx\nCLIPBOARD\n");

    // Stop the server, inject collapsed state for group 'a', and restart.
    const QString tabsIniPath = stateFilePath("_tabs.ini");
    TEST( m_test->stopServer() );
    {
        QSettings settings(tabsIniPath, QSettings::IniFormat);
        settings.setValue("TabWidget/collapsed_tabs", QStringList{"a"});
        settings.sync();
    }
    TEST( m_test->startServer() );
    RUN("show", "");

    // Drag tab 'x' onto group 'a' \u2014 it becomes 'a/x'.
    // Group 'a' was collapsed; it must stay collapsed after the move.
    DRAG("tab_tree", TAB("x"), TAB("a"));
    RUN("tab", "a/b\na/c\na/x\nCLIPBOARD\n");

    // Verify collapsed state is preserved in the config file.
    {
        QSettings settings(tabsIniPath, QSettings::IniFormat);
        const QStringList collapsed = settings.value("TabWidget/collapsed_tabs").toStringList();
        QVERIFY2(collapsed.contains("a"),
            qPrintable("Group 'a' should remain collapsed but collapsed_tabs = ["
                       + collapsed.join(", ") + "]"));
    }
}
