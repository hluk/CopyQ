// SPDX-License-Identifier: GPL-3.0-or-later

#include "test_utils.h"
#include "tests.h"

#include "common/commandstatus.h"
#include "common/settings.h"

#include <QRegularExpression>
#include <QStandardPaths>

void CoreTests::tabEncryption()
{
    const QString tab = testTab(1);
    const Args args = Args("tab") << tab << "separator" << " ";

    // Enable tab encryption - this should work even if the encryption support
    // is not build into the app.
    RUN("config" << "encrypt_tabs" << "true", "true\n");

    // Verify tab doesn't exist yet
    QVERIFY( !hasTab(tab) );

    // Add test data to the tab
    RUN(args << "size", "0\n");
    RUN(args << "add" << "test data 3" << "test data 2" << "test data 1", "");
    QVERIFY( hasTab(tab) );

    // Verify data was added correctly
    RUN(args << "size", "3\n");
    RUN(args << "read" << "0" << "1" << "2", "test data 1 test data 2 test data 3");

    // Verify tab reloads properly
    RUN("unload" << tab, tab + "\n");
    RUN(args << "size", "3\n");
    RUN(args << "read" << "0" << "1" << "2", "test data 1 test data 2 test data 3");

    // Restart server to verify encryption/decryption works
    // The COPYQ_PASSWORD environment variable should be used automatically
    TEST( m_test->stopServer() );
    TEST( m_test->startServer() );
    RUN("show", "");
    KEYS(clipboardBrowserId);

    // Verify tab still exists
    QVERIFY( hasTab(tab) );

    // Verify data persisted and was decrypted correctly
    RUN(args << "size", "3\n");
    RUN(args << "read" << "0" << "1" << "2", "test data 1 test data 2 test data 3");

#ifdef WITH_QCA_ENCRYPTION
    // Password is needed when disabling encryption
    RUN_MULTIPLE(
        [&]{ KEYS(passwordEntryCurrentId << ":TEST123" << "ENTER"); },
        [&]{ RUN("config" << "encrypt_tabs" << "false", "false\n"); }
    );
    KEYS(clipboardBrowserId);
#endif

    // Verify that password is not needed after disabling encryption
    m_test->setEnv("COPYQ_PASSWORD", "");
    TEST( m_test->stopServer() );
    TEST( m_test->startServer() );
    RUN(args << "size", "3\n");
    RUN(args << "read" << "0" << "1" << "2", "test data 1 test data 2 test data 3");
}

void CoreTests::tabEncryptionPasswordNew()
{
#ifdef WITH_QCA_ENCRYPTION
    m_test->setEnv("COPYQ_PASSWORD", "");
    TEST( m_test->stopServer() );
    TEST( m_test->startServer() );
    RUN("show", "");
    KEYS(clipboardBrowserId);

    RUN_MULTIPLE(
        [&]{
            KEYS(
                // Choose new password
                passwordEntryNewId << ":TEST123" << "ENTER"
                // Retype the password
                << passwordEntryRetypeId << ":TEST123" << "ENTER"
            );
        },
        [&]{ RUN("config" << "encrypt_tabs" << "true", "true\n"); }
    );
    KEYS(clipboardBrowserId);

    const QString tab = testTab(1);
    const Args args = Args("tab") << tab << "separator" << " ";

    // Add test data to the tab
    RUN(args << "size", "0\n");
    RUN(args << "add" << "test data 3" << "test data 2" << "test data 1", "");
    QVERIFY( hasTab(tab) );

    // Verify data was added correctly
    RUN(args << "size", "3\n");
    RUN(args << "read" << "0" << "1" << "2", "test data 1 test data 2 test data 3");

    // Verify tab reloads properly
    RUN("unload" << tab, tab + "\n");
    RUN(args << "size", "3\n");
    RUN(args << "read" << "0" << "1" << "2", "test data 1 test data 2 test data 3");
#else
    SKIP("Encryption support not built-in");
#endif
}

void CoreTests::tabEncryptionPasswordCurrent()
{
#ifdef WITH_QCA_ENCRYPTION
    const QString tab = testTab(1);
    const Args args = Args("tab") << tab << "separator" << " ";
    RUN(args << "add" << "test data 3" << "test data 2" << "test data 1", "");

    RUN("config" << "encrypt_tabs" << "true", "true\n");

    m_test->setEnv("COPYQ_PASSWORD", ":TEST");
    m_test->ignoreErrors(QRegularExpression(
        "Unwrap DEK: authentication failed"
        "|Loaded password does not unlock wrapped key"
    ));
    TEST( m_test->stopServer() );
    TEST( m_test->startServer() );

    KEYS(passwordEntryCurrentId << ":TEST123" << "ENTER");

    WAIT_ON_OUTPUT(args << "size", "3\n");
    RUN(args << "read" << "0" << "1" << "2", "test data 1 test data 2 test data 3");
#else
    SKIP("Encryption support not built-in");
#endif
}

void CoreTests::tabEncryptionPasswordRetry()
{
#ifdef WITH_QCA_ENCRYPTION
    m_test->setEnv("COPYQ_PASSWORD", "");
    TEST( m_test->stopServer() );
    TEST( m_test->startServer() );
    RUN("show", "");
    KEYS(clipboardBrowserId);

    RUN_MULTIPLE(
        [&]{
            KEYS(
                // Choose new password - attempt 1
                passwordEntryNewId << ":TEST123" << "ENTER"
                // Retype the password - attempt 1
                << passwordEntryRetypeId << ":TEST1234" << "ENTER"
                // Choose new password - attempt 2
                << passwordEntryNewId << ":TEST123" << "ENTER"
                // Retype the password - attempt 2
                << passwordEntryRetypeId << ":TEST123" << "ENTER"
            );
        },
        [&]{ RUN("config" << "encrypt_tabs" << "true", "true\n"); }
    );
    KEYS(clipboardBrowserId);
#else
    SKIP("Encryption support not built-in");
#endif
}

void CoreTests::tabEncryptionPasswordRetryFail()
{
#ifdef WITH_QCA_ENCRYPTION
    m_test->setEnv("COPYQ_PASSWORD", "");
    TEST( m_test->stopServer() );
    TEST( m_test->startServer() );
    RUN("show", "");
    KEYS(clipboardBrowserId);

    RUN_MULTIPLE(
        [&]{
            KEYS(
                // Choose new password - attempt 1
                passwordEntryNewId << ":TEST123" << "ENTER"
                // Retype the password - attempt 1
                << passwordEntryRetypeId << ":TEST1234" << "ENTER"

                // Choose new password - attempt 2
                << passwordEntryNewId << "ENTER"
                // Empty password - attempt 2
                << passwordMessageEmptyId << "ENTER"

                // Choose new password - attempt 3
                << passwordEntryNewId << ":TEST123" << "ENTER"
                // Retype the password - attempt 3
                << passwordEntryRetypeId << ":TEST1234" << "ENTER"

                << passwordMessageFailedId << "ENTER"
            );
        },
        [&]{ RUN("config" << "encrypt_tabs" << "true", "true\n"); }
    );

    // If the initial password was not provided, encryption should be disabled.
    RUN("config" << "encrypt_tabs", "false\n");
#else
    SKIP("Encryption support not built-in");
#endif
}

void CoreTests::tabEncryptionPasswordAbortRetry()
{
#ifdef WITH_QCA_ENCRYPTION
    TEST( m_test->stopServer() );
    TEST( m_test->startServer() );
    RUN("show", "");
    KEYS(clipboardBrowserId);

    RUN("config" << "encrypt_tabs" << "true", "true\n");

    TEST( m_test->stopServer() );
    m_test->setEnv("COPYQ_PASSWORD", "");
    TEST( m_test->startServer() );

    m_test->ignoreErrors(QRegularExpression("Tab encryption password required but not provided"));
    KEYS(passwordEntryCurrentId << "ESC");
    KEYS(clipboardBrowserRefreshButtonId);

    RUN_EXPECT_ERROR_WITH_STDERR("add('A')", CommandException, "Invalid tab");

    KEYS(clipboardBrowserRefreshButtonId << "SPACE");
    KEYS(passwordEntryCurrentId << ":TEST123" << "ENTER");
    KEYS(clipboardBrowserId);

    RUN("add('A')", "");
    RUN("read(0)", "A");
#else
    SKIP("Encryption support not built-in");
#endif
}

void CoreTests::tabEncryptionLargeItems()
{
#ifdef WITH_QCA_ENCRYPTION
    RUN("config" << "encrypt_tabs" << "true", "true\n");

    const auto tab = testTab(1);
    const auto args = Args("tab") << tab;

    const auto script = R"(
        write(0, [{
            'text/plain': '1234567890'.repeat(10000),
            'application/x-copyq-test-data': 'abcdefghijklmnopqrstuvwxyz'.repeat(10000),
        }])
        )";
    RUN(args << script, "");

    RUN(args << "read(0).left(20)", "12345678901234567890");
    RUN(args << "read(0).length", "100000\n");
    RUN(args << "ItemSelection().selectAll().itemAtIndex(0)[mimeText].length", "100000\n");

    RUN("unload" << tab, tab + "\n");
    RUN("show" << tab, "");

    // Read data after reloading the tab
    RUN(args << "read(0).left(20)", "12345678901234567890");
    RUN(args << "read(0).length", "100000\n");
    RUN(args << "ItemSelection().selectAll().itemAtIndex(0)[mimeText].length", "100000\n");
#else
    SKIP("Encryption support not built-in");
#endif
}

void CoreTests::tabEncryptionChangePassword()
{
#ifdef WITH_QCA_ENCRYPTION
    RUN("config" << "encrypt_tabs" << "true", "true\n");

    const auto tab = testTab(1);
    const auto args = Args("tab") << tab;
    RUN("show" << tab, "");

    RUN(args << "add" << "3" << "2" << "1", "");
    QVERIFY( hasTab(tab) );
    RUN(args << "size", "3\n");
    RUN(args << "read" << "0" << "1" << "2" << "3", "1\n2\n3\n");

    // Open preferences dialog.
    KEYS("Ctrl+P" << configurationDialogId);

    KEYS("mouse|PRESS|pushButtonChangeEncryptionPassword");
    KEYS("mouse|RELEASE|pushButtonChangeEncryptionPassword");
    KEYS(
        // Current password is always needed when changing
        passwordEntryCurrentId << ":TEST123" << "ENTER"

        << passwordEntryNewId << ":TEST1234" << "ENTER"
        << passwordEntryRetypeId << ":TEST1234" << "ENTER"
        << passwordMessageChangeId << "ENTER"
    );

    RUN(args << "size", "3\n");
    RUN(args << "read" << "0" << "1" << "2" << "3", "1\n2\n3\n");

    TEST( m_test->stopServer() );
    m_test->setEnv("COPYQ_PASSWORD", "TEST1234");
    TEST( m_test->startServer() );

    RUN(args << "size", "3\n");
    RUN(args << "read" << "0" << "1" << "2" << "3", "1\n2\n3\n");
#else
    SKIP("Encryption support not built-in");
#endif
}

void CoreTests::tabEncryptionTemporaryTab()
{
    {
        Settings settings;
        settings.setValue("Options/tabs", QStringList{"temp1", clipboardTabName});
        settings.beginWriteArray("Tabs");
        settings.setArrayIndex(0);
        settings.setValue("name", "temp1");
        settings.setValue("store_items", false);
        settings.endArray();
    }

    // Enabling encryption also reloads the configuration.
    RUN("config" << "encrypt_tabs" << "true", "true\n");
    RUN("tab", "temp1\n" + QString(clipboardTabName) + "\n");

    const Args args = Args("tab") << "temp1" << "separator" << " ";
    RUN(args << "add" << "B" << "A", "");
    RUN(args << "read" << "0" << "1", "A B");

    // Items of a tab which is not stored are kept in memory when the tab is
    // reloaded on configuration change.
    RUN("config('maxitems', 11)", "11\n");
    RUN(args << "size", "2\n");
    RUN(args << "read" << "0" << "1", "A B");
}
