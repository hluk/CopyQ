// SPDX-License-Identifier: GPL-3.0-or-later

#include "itemfakevimtests.h"

#include "tests/test_utils.h"

#include <QDir>

#ifdef Q_OS_DARWIN
#define FAKEVIM_CTRL "META"
#else
#define FAKEVIM_CTRL "CTRL"
#endif

ItemFakeVimTests::ItemFakeVimTests(const TestInterfacePtr &test, QObject *parent)
    : QObject(parent)
    , m_test(test)
{
    setProperty("CopyQ_test_id", QStringLiteral("itemfakevim"));
    const QVariantMap settings{
        {QStringLiteral("really_enable"), true},
        {QStringLiteral("source_file"), QString(ItemFakeVimTests::fileNameToSource())},
    };
    setProperty("CopyQ_test_settings", settings);
}

QString ItemFakeVimTests::fileNameToSource()
{
    return QDir::tempPath() + "/itemfakevim.rc";
}

void ItemFakeVimTests::initTestCase()
{
    TEST(m_test->initTestCase());
}

void ItemFakeVimTests::cleanupTestCase()
{
    TEST(m_test->cleanupTestCase());
}

void ItemFakeVimTests::init()
{
    TEST(m_test->init());

    // Don't use default external editor.
    RUN("config" << "editor" << "", "\n");
}

void ItemFakeVimTests::cleanup()
{
    TEST( m_test->cleanup() );
}

void ItemFakeVimTests::createItem()
{
    const QString tab1 = testTab(1);
    const Args args = Args() << "tab" << tab1;

    RUN(args << "size", "0\n");

    RUN(args << "edit", "");
    KEYS(":iABC" << "ENTER" << ":DEF"
        << "ESC" << "::wq" << "ENTER");

    RUN(args << "read" << "0", "ABC\nDEF");

    KEYS("F2" << ":GccXYZ" << "ESC" << "::w" << "ENTER");
    RUN(args << "read" << "0", "ABC\nXYZ");
    KEYS(":p:wq" << "ENTER");
    RUN(args << "read" << "0", "ABC\nXYZ\nDEF");
}

void ItemFakeVimTests::pasteAfterWrappedLine()
{
    const Args args = Args() << "tab" << testTab(1);
    const QString longLine = QStringLiteral("wrapped text ").repeated(100).trimmed();

    RUN(args << "add" << ("short\n" + longLine), "");
    RUN(args << "edit" << "0", "");
    KEYS(":ggyyjp:wq" << "ENTER");
    RUN(args << "read" << "0", ("short\n" + longLine + "\nshort").toUtf8());
}

void ItemFakeVimTests::blockSelection()
{
    const QString tab1 = testTab(1);
    const Args args = Args() << "tab" << tab1;

    RUN(args << "edit", "");
    KEYS(":iABC" << "ENTER" << ":DEF" << "ENTER" << ":GHI" << "ESC" << "::wq" << "ENTER");
    RUN(args << "read" << "0", "ABC\nDEF\nGHI");

    RUN(args << "edit" << "0", "");
    KEYS(":ggl" << FAKEVIM_CTRL "+V" << ":jjs_" << "ESC" << "::wq" << "ENTER");
    RUN(args << "read" << "0", "A_C\nD_F\nG_I");

    // Test block insert with 'I' command.
    // Start from "A_C\nD_F\nG_I" (result of previous 's' test).
    RUN(args << "edit" << "0", "");
    KEYS(":ggl" << FAKEVIM_CTRL "+V" << ":jjI_" << "ESC" << "::wq" << "ENTER");
    RUN(args << "read" << "0", "A__C\nD__F\nG__I");
}

void ItemFakeVimTests::search()
{
    const QString tab1 = testTab(1);
    const Args args = Args() << "tab" << tab1;

    RUN(args << "edit", "");
    KEYS(":iABC" << "ENTER" << ":DEF" << "ENTER" << ":GHI" << "ESC" << "::wq" << "ENTER");
    RUN(args << "read" << "0", "ABC\nDEF\nGHI");

    RUN(args << "edit" << "0", "");
    KEYS(":gg/[EH]" << "ENTER" << ":r_nr_" << "F2");
    RUN(args << "read" << "0", "ABC\nD_F\nG_I");
}

void ItemFakeVimTests::incDecNumbers()
{
    const QString tab1 = testTab(1);
    const Args args = Args() << "tab" << tab1;

    RUN(args << "add" << " 0", "");
    RUN(args << "edit" << "0", "");
    KEYS(FAKEVIM_CTRL "+a" << "F2");
    RUN(args << "read" << "0", " 1");

    RUN(args << "add" << " -1", "");
    RUN(args << "edit" << "0", "");
    KEYS(FAKEVIM_CTRL "+a" << "F2");
    RUN(args << "read" << "0", " 0");

    RUN(args << "add" << " 0xff", "");
    RUN(args << "edit" << "0", "");
    KEYS(FAKEVIM_CTRL "+a" << "F2");
    RUN(args << "read" << "0", " 0x100");

    RUN(args << "add" << "9 9 9", "");
    RUN(args << "edit" << "0", "");
    KEYS("l" << FAKEVIM_CTRL "+a" << "l" << FAKEVIM_CTRL "+a" << "F2");
    RUN(args << "read" << "0", "9 10 10");

    RUN(args << "add" << "-1 -1 -1", "");
    RUN(args << "edit" << "0", "");
    KEYS(":ll" << "2" << FAKEVIM_CTRL "+a" << "l" << "3" << FAKEVIM_CTRL "+a" << "F2");
    RUN(args << "read" << "0", "-1 1 2");

    RUN(args << "add" << "1 1 1", "");
    RUN(args << "edit" << "0", "");
    KEYS("l" << "2" << FAKEVIM_CTRL "+x" << "l" << "3" << FAKEVIM_CTRL "+x" << "F2");
    RUN(args << "read" << "0", "1 -1 -2");
}

void ItemFakeVimTests::undoGroupsInsertSession()
{
    const QString tab1 = testTab(1);
    const Args args = Args() << "tab" << tab1;

    // Type "Hello" in insert mode, then undo in the same session.
    // Undo should remove the entire insert session, not just one character.
    RUN(args << "edit", "");
    KEYS(":iHello" << "ESC" << ":u:wq" << "ENTER");
    RUN(args << "read" << "0", "");
}
