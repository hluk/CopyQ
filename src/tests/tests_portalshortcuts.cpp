// SPDX-License-Identifier: GPL-3.0-or-later

#include "tests_portalshortcuts.h"

#include "test_utils.h"

#include "common/sleeptimer.h"

#ifdef COPYQ_WITH_X11
#   include <QDBusConnection>
#   include <QDBusMessage>
#   include <QDBusMetaType>
#   include <QDBusObjectPath>
#   include <QDBusVirtualObject>
#   include <QTimer>
#   include <QVariantMap>
#endif

#ifdef COPYQ_WITH_X11
using TestPortalShortcut = QPair<QString, QVariantMap>;
using TestPortalShortcuts = QList<TestPortalShortcut>;

Q_DECLARE_METATYPE(TestPortalShortcut)
Q_DECLARE_METATYPE(TestPortalShortcuts)

namespace {

struct FakePortalState {
    int createSessionCalls = 0;
    int listShortcutsCalls = 0;
    int bindShortcutsCalls = 0;
};

class FakePortalObject final : public QDBusVirtualObject
{
public:
    explicit FakePortalObject(FakePortalState *state, QObject *parent = nullptr)
        : QDBusVirtualObject(parent)
        , m_state(state)
    {
    }

    QString introspect(const QString &) const override
    {
        return QStringLiteral(R"xml(<node>
  <interface name="org.freedesktop.portal.GlobalShortcuts">
    <method name="CreateSession">
      <arg type="a{sv}" name="options" direction="in"/>
      <arg type="o" name="request_handle" direction="out"/>
    </method>
    <method name="ListShortcuts">
      <arg type="o" name="session_handle" direction="in"/>
      <arg type="a{sv}" name="options" direction="in"/>
      <arg type="o" name="request_handle" direction="out"/>
    </method>
    <method name="BindShortcuts">
      <arg type="o" name="session_handle" direction="in"/>
      <arg type="a(sa{sv})" name="shortcuts" direction="in"/>
      <arg type="s" name="parent_window" direction="in"/>
      <arg type="a{sv}" name="options" direction="in"/>
      <arg type="o" name="request_handle" direction="out"/>
    </method>
    <signal name="Activated">
      <arg type="o" name="session_handle"/>
      <arg type="s" name="shortcut_id"/>
      <arg type="t" name="timestamp"/>
      <arg type="a{sv}" name="options"/>
    </signal>
  </interface>
</node>)xml");
    }

    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
    {
        if (message.type() != QDBusMessage::MethodCallMessage
            || message.interface() != QStringLiteral("org.freedesktop.portal.GlobalShortcuts"))
        {
            return false;
        }

        const QString member = message.member();
        if (member == QStringLiteral("CreateSession")) {
            ++m_state->createSessionCalls;
            const QString requestPath = QStringLiteral("/org/freedesktop/portal/request/test/%1")
                .arg(m_state->createSessionCalls);

            if (m_state->createSessionCalls == 1) {
                QDBusConnection bus = connection;
                bus.unregisterService(FakePortalObject::serviceName());
                bus.registerService(FakePortalObject::serviceName());

                // Never emit the response for this request. This simulates
                // losing the response when the portal owner changes mid-request.
                connection.send(message.createReply(QVariant::fromValue(QDBusObjectPath(requestPath))));
                return true;
            }

            const QString sessionPath = QStringLiteral("/org/freedesktop/portal/session/test/%1")
                .arg(m_state->createSessionCalls);
            QVariantMap results;
            results.insert(QStringLiteral("session_handle"), sessionPath);
            respondLater(connection, requestPath, results);
            connection.send(message.createReply(QVariant::fromValue(QDBusObjectPath(requestPath))));
            return true;
        }

        if (member == QStringLiteral("ListShortcuts")) {
            ++m_state->listShortcutsCalls;
            const QString requestPath = QStringLiteral("/org/freedesktop/portal/request/test/list%1")
                .arg(m_state->listShortcutsCalls);
            QVariantMap results;
            results.insert(QStringLiteral("shortcuts"), QVariant::fromValue(TestPortalShortcuts{}));
            respondLater(connection, requestPath, results);
            connection.send(message.createReply(QVariant::fromValue(QDBusObjectPath(requestPath))));
            return true;
        }

        if (member == QStringLiteral("BindShortcuts")) {
            ++m_state->bindShortcutsCalls;
            const QString requestPath = QStringLiteral("/org/freedesktop/portal/request/test/bind%1")
                .arg(m_state->bindShortcutsCalls);
            connection.send(message.createReply(QVariant::fromValue(QDBusObjectPath(requestPath))));
            return true;
        }

        return false;
    }

    static QString serviceName()
    {
        return QStringLiteral("org.freedesktop.portal.Desktop");
    }

private:
    void respondLater(
        const QDBusConnection &connection,
        const QString &requestPath,
        const QVariantMap &results)
    {
        QTimer::singleShot(100, this, [connection, requestPath, results]() mutable {
            QDBusMessage signal = QDBusMessage::createSignal(
                requestPath,
                QStringLiteral("org.freedesktop.portal.Request"),
                QStringLiteral("Response"));
            signal.setArguments({QVariant::fromValue<uint>(0), results});
            connection.send(signal);
        });
    }

    FakePortalState *m_state;
};

class FakePortal final
{
public:
    FakePortal()
        : m_object(&m_state)
    {
        qDBusRegisterMetaType<TestPortalShortcut>();
        qDBusRegisterMetaType<TestPortalShortcuts>();
    }

    ~FakePortal()
    {
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (m_serviceRegistered)
            bus.unregisterService(FakePortalObject::serviceName());
        if (m_objectRegistered)
            bus.unregisterObject(objectPath());
    }

    bool registerOnBus()
    {
        QDBusConnection bus = QDBusConnection::sessionBus();
        m_objectRegistered = bus.registerVirtualObject(objectPath(), &m_object);
        if (!m_objectRegistered)
            return false;

        m_serviceRegistered = bus.registerService(FakePortalObject::serviceName());
        return m_serviceRegistered;
    }

    int createSessionCalls() const { return m_state.createSessionCalls; }
    int bindShortcutsCalls() const { return m_state.bindShortcutsCalls; }

    static QString objectPath()
    {
        return QStringLiteral("/org/freedesktop/portal/desktop");
    }

private:
    FakePortalState m_state;
    FakePortalObject m_object;
    bool m_objectRegistered = false;
    bool m_serviceRegistered = false;
};

} // namespace
#endif

PortalShortcutsTests::PortalShortcutsTests(const TestInterfacePtr &test, QObject *parent)
    : QObject(parent)
    , m_test(test)
{
    setProperty("CopyQ_test_id", QStringLiteral("PORTAL"));
    setProperty("CopyQ_allow_plugins", QStringLiteral("*itemtext*,*itemnotes*"));
}

void PortalShortcutsTests::initTestCase()
{
    TEST(m_test->initTestCase());
}

void PortalShortcutsTests::cleanupTestCase()
{
    TEST(m_test->cleanupTestCase());
}

void PortalShortcutsTests::init()
{
    TEST(m_test->init());
}

void PortalShortcutsTests::cleanup()
{
    TEST(m_test->cleanup());
}

void PortalShortcutsTests::serviceOwnerChangeDuringCreateSession()
{
#ifdef COPYQ_WITH_X11
    if (!QDBusConnection::sessionBus().isConnected())
        SKIP("Portal shortcut test requires a session bus");

    FakePortal portal;
    if (!portal.registerOnBus()) {
        QVERIFY2(
            qgetenv("COPYQ_TESTS_REQUIRE_FAKE_PORTAL") != "1",
            "Failed to register the fake portal service");
        SKIP("Portal service is already owned or cannot be registered");
    }

    m_test->setEnv(QStringLiteral("COPYQ_USE_PORTAL"), QStringLiteral("1"));
    TEST(m_test->stopServer());
    TEST(m_test->startServer());

    RUN("setCommands([{name: 'test', cmd: 'copyq add test', isGlobalShortcut: true, globalShortcuts: ['Ctrl+F2']}])", "");

    SleepTimer timer(10000);
    while (portal.bindShortcutsCalls() == 0 && timer.sleep()) {}

    QCOMPARE(portal.bindShortcutsCalls(), 1);
    QCOMPARE(portal.createSessionCalls(), 2);
#else
    SKIP("Portal shortcut test requires X11 support");
#endif
}
