#include "qxtglobalshortcut_p.h"
/****************************************************************************
** Copyright (c) 2006 - 2011, the LibQxt project.
** See the Qxt AUTHORS file for a list of authors and copyright holders.
** All rights reserved.
**
** Redistribution and use in source and binary forms, with or without
** modification, are permitted provided that the following conditions are met:
**     * Redistributions of source code must retain the above copyright
**       notice, this list of conditions and the following disclaimer.
**     * Redistributions in binary form must reproduce the above copyright
**       notice, this list of conditions and the following disclaimer in the
**       documentation and/or other materials provided with the distribution.
**     * Neither the name of the LibQxt project nor the
**       names of its contributors may be used to endorse or promote products
**       derived from this software without specific prior written permission.
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
** ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
** WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
** DISCLAIMED. IN NO EVENT SHALL <COPYRIGHT HOLDER> BE LIABLE FOR ANY
** DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
** (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
** LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
** ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
** (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
** SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
**
** <http://libqxt.org>  <foundation@libqxt.org>
*****************************************************************************/

#include "qxtglobalshortcut.h"

#include "platform/x11/x11info.h"

#include <QApplication>
#include <QDBusInterface>
#include <QDBusServiceWatcher>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QLoggingCategory>
#include <QPointer>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTimer>
#include <QVector>
#include <QWidget>
#include <X11/keysym.h>
#include <X11/Xlib.h>

#include <xcb/xcb.h>

#include <memory>

#include "xcbkeyboard.h"

namespace {

Q_DECLARE_LOGGING_CATEGORY(qxtCategory)
Q_LOGGING_CATEGORY(qxtCategory, "copyq.globalshortcut")

bool usePortal()
{
    return X11Info::usePortalGlobalShortcuts();
}

QString sessionName()
{
    return qApp->property("CopyQ_session_name").toString();
}

QString toPortalShortcut(const QKeySequence &sequence)
{
    if (sequence.isEmpty())
        return {};

    const QKeyCombination combination = sequence[0];
    const Qt::KeyboardModifiers modifiers = combination.keyboardModifiers();
    const Qt::Key key = combination.key();

    QStringList parts;

    if (modifiers.testFlag(Qt::ControlModifier))
        parts << "CTRL";

    if (modifiers.testFlag(Qt::AltModifier))
        parts << "ALT";

    if (modifiers.testFlag(Qt::ShiftModifier))
        parts << "SHIFT";

    if (modifiers.testFlag(Qt::MetaModifier))
        parts << "LOGO";

    QString keyName;

    switch (key)
    {
        case Qt::Key_Backslash:
            keyName = QStringLiteral("backslash");
            break;
        case Qt::Key_BracketLeft:
            keyName = QStringLiteral("bracketleft");
            break;
        case Qt::Key_BracketRight:
            keyName = QStringLiteral("bracketright");
            break;
        case Qt::Key_BraceLeft:
            keyName = QStringLiteral("braceleft");
            break;
        case Qt::Key_BraceRight:
            keyName = QStringLiteral("braceright");
            break;
        case Qt::Key_Greater:
            keyName = QStringLiteral("greater");
            break;
        case Qt::Key_Less:
            keyName = QStringLiteral("less");
            break;
        case Qt::Key_ParenLeft:
            keyName = QStringLiteral("parenleft");
            break;
        case Qt::Key_ParenRight:
            keyName = QStringLiteral("parenright");
            break;
        default:
            keyName = QKeySequence(key).toString(
                QKeySequence::PortableText
            ).toLower();
            break;
    }

    parts << keyName;
    return parts.join('+');
}

} // namespace

class GlobalShortcutsPortal : public QObject
{
    Q_OBJECT
public:
    using PortalShortcut = QPair<QString, QVariantMap>;
    using PortalShortcuts = QList<PortalShortcut>;

    virtual ~GlobalShortcutsPortal()
    {
        disconnectPortal();
    }

    static GlobalShortcutsPortal *instance()
    {
        static GlobalShortcutsPortal portal;
        return &portal;
    }

    void addShortcut(QxtGlobalShortcut *shortcut)
    {
        m_shortcuts.removeAll(nullptr);
        if ( !m_shortcuts.contains(shortcut) ) {
            m_shortcuts.append(shortcut);
            m_timerBind.start();
        }
    }

    void removeShortcut(QxtGlobalShortcut *shortcut)
    {
        m_shortcuts.removeAll(nullptr);
        if ( m_shortcuts.contains(shortcut) ) {
            m_shortcuts.removeAll(shortcut);
            m_timerBind.start();
        }
    }

private:
    static QString normalizeShortcutString(const QString &shortcut)
    {
        return shortcut.toUpper().replace("SUPER", "LOGO").replace("META", "LOGO");
    }

    QString handleToken()
    {
        return QStringLiteral("%1_%2")
            .arg(m_portalToken)
            .arg(QRandomGenerator::global()->generate());
    }

    QDBusObjectPath initPortalGlobalShortcuts()
    {
        qDBusRegisterMetaType<PortalShortcut>();
        qDBusRegisterMetaType<PortalShortcuts>();

        QDBusMessage message = m_globalShortcutInterface->call(
            QStringLiteral("CreateSession"),
            QMap<QString, QVariant>{
                {QStringLiteral("handle_token"), handleToken()},
                {QStringLiteral("session_handle_token"), m_portalToken}
            }
        );

        if (message.type() == QDBusMessage::ErrorMessage) {
            qCWarning(qxtCategory)
                << "Failed to create portal global shortcuts session:"
                << message.errorMessage();
            return {};
        }

        return message.arguments().first().value<QDBusObjectPath>();
    }

    void connectPortal()
    {
        m_objPathCreateSession = initPortalGlobalShortcuts();
        m_sessionRequestPending = !m_objPathCreateSession.path().isEmpty();
        if (m_sessionRequestPending) {
            QDBusConnection::sessionBus().connect(
                QStringLiteral("org.freedesktop.portal.Desktop"),
                m_objPathCreateSession.path(),
                QStringLiteral("org.freedesktop.portal.Request"),
                QStringLiteral("Response"),
                this,
                SLOT(onPortalSessionCreated(uint,QVariantMap))
            );
        }
    }

    void disconnectPortal()
    {
        if (!m_objPathCreateSession.path().isEmpty()) {
            QDBusConnection::sessionBus().disconnect(
                QStringLiteral("org.freedesktop.portal.Desktop"),
                m_objPathCreateSession.path(),
                QStringLiteral("org.freedesktop.portal.Request"),
                QStringLiteral("Response"),
                this,
                SLOT(onPortalSessionCreated(uint,QVariantMap))
            );
        }

        if (!m_objPathListShortcuts.path().isEmpty()) {
            QDBusConnection::sessionBus().disconnect(
                QStringLiteral("org.freedesktop.portal.Desktop"),
                m_objPathListShortcuts.path(),
                QStringLiteral("org.freedesktop.portal.Request"),
                QStringLiteral("Response"),
                this,
                SLOT(onListShortcuts(uint,QVariantMap))
            );
        }

        if (!m_objPathGlobalShortcuts.path().isEmpty()) {
            QDBusConnection::sessionBus().disconnect(
                QStringLiteral("org.freedesktop.portal.Desktop"),
                m_objPathGlobalShortcuts.path(),
                QStringLiteral("org.freedesktop.portal.Session"),
                QStringLiteral("Closed"),
                this,
                SLOT(onPortalSessionClosed(QVariantMap))
            );
            QDBusConnection::sessionBus().disconnect(
                QStringLiteral("org.freedesktop.portal.Desktop"),
                QStringLiteral("/org/freedesktop/portal/desktop"),
                QStringLiteral("org.freedesktop.portal.GlobalShortcuts"),
                QStringLiteral("Activated"),
                this,
                SLOT(onPortalGlobalShortcutActivated(QDBusObjectPath,QString,qulonglong,QVariantMap))
            );
        }
    }

    void resetSession()
    {
        disconnectPortal();
        m_sessionRequestPending = false;
        m_bound = false;
        m_notifyRestart = true;
        m_boundShortcuts.clear();
        m_objPathCreateSession = QDBusObjectPath();
        m_objPathListShortcuts = QDBusObjectPath();
        m_objPathGlobalShortcuts = QDBusObjectPath();
    }

    void bindPortalGlobalShortcuts()
    {
        PortalShortcuts shortcuts;
        m_shortcuts.removeAll(nullptr);
        const QString session = sessionName();
        for (const auto &shortcut : m_shortcuts) {
            if (!shortcut->isEnabled())
                continue;
            const QString name = shortcut->name();
            const QString description = m_descriptionPrefix + name;
            const QString preferredTrigger = toPortalShortcut(shortcut->shortcut());
            const QString shortcutId = QStringLiteral("||%1||%2").arg(name, session);
            shortcuts.append({shortcutId, {
                {QStringLiteral("description"), description},
                {QStringLiteral("preferred_trigger"), preferredTrigger},
            }});
        }

        std::sort(shortcuts.begin(), shortcuts.end(), [](const auto &a, const auto &b) {
            return a.first < b.first;
        });

        if (shortcuts.isEmpty())
            return;

        // Bind the shortcuts even if ListShortcuts() already reports the same
        // set. That call is a read-only query returning "the shortcuts that
        // were successfully bound in a previous session by this application" -
        // it does not re-establish the key grab. The grab is released together
        // with the portal session of the previous app instance, while the
        // approval is persisted by the backend, so the shortcuts have to be
        // bound again on each start.
        //
        // Rebinding an unchanged, already approved set is silent in
        // xdg-desktop-portal-kde since "Improve the global shortcuts workflow"
        // (merge request !368). This was verified only with that backend; a
        // backend asking for confirmation on each start would still be better
        // than not binding at all, which leaves the shortcuts listed as
        // registered but inactive.

        // Shortcuts can be bound only once per session.
        if (m_bound) {
            if (shortcuts == m_boundShortcuts)
                return;
            qCDebug(qxtCategory) << "Can bind portal global shortcuts only once per session";
            if (m_notifyRestart) {
                m_notifyRestart = false;
                QxtGlobalShortcut::notifyRestartNeeded();
            }
            return;
        }

        qCDebug(qxtCategory) << "Binding portal global shortcuts:" << shortcuts;

        const QDBusMessage message = m_globalShortcutInterface->call(
            QStringLiteral("BindShortcuts"),
            m_objPathGlobalShortcuts,
            QVariant::fromValue(shortcuts),
            QString(),
            QMap<QString, QVariant>{
                {QStringLiteral("handle_token"), handleToken()},
            }
        );

        if (message.type() == QDBusMessage::ErrorMessage) {
            qCWarning(qxtCategory) << "Failed to bind portal global shortcuts:"
                << message.errorMessage();
        }

        m_boundShortcuts = shortcuts;
        m_bound = true;
    }

    GlobalShortcutsPortal()
        : m_globalShortcutInterface(std::make_unique<QDBusInterface>(
            QStringLiteral("org.freedesktop.portal.Desktop"),
            QStringLiteral("/org/freedesktop/portal/desktop"),
            QStringLiteral("org.freedesktop.portal.GlobalShortcuts")
        ))
        , m_portalToken(
            // Use only valid token name characters.
            QCoreApplication::applicationName().replace(
                QRegularExpression(QStringLiteral("[^A-Za-z0-9_]+")), QStringLiteral("_"))
        )
        , m_descriptionPrefix(
            QCoreApplication::applicationName().replace(
                QStringLiteral("copyq"), QStringLiteral("CopyQ"))
            + QStringLiteral(" - ")
        )
    {

        m_timerBind.setSingleShot(true);
        m_timerBind.setInterval(0);

        // The blocking CreateSession call below can activate the portal service.
        // Watch it before the call and queue the slots so owner changes during
        // the call are handled only after it returns.
        m_serviceWatcher.setConnection(QDBusConnection::sessionBus());
        m_serviceWatcher.setWatchMode(
            QDBusServiceWatcher::WatchForRegistration
            | QDBusServiceWatcher::WatchForUnregistration);
        connect(&m_serviceWatcher, &QDBusServiceWatcher::serviceRegistered,
                this, &GlobalShortcutsPortal::onPortalServiceRegistered,
                Qt::QueuedConnection);
        connect(&m_serviceWatcher, &QDBusServiceWatcher::serviceUnregistered,
                this, &GlobalShortcutsPortal::onPortalServiceUnregistered,
                Qt::QueuedConnection);
        m_serviceWatcher.addWatchedService(
            QStringLiteral("org.freedesktop.portal.Desktop"));

        connectPortal();

        if (!m_globalShortcutInterface->isValid()) {
            qCDebug(qxtCategory) << "Portal service not available, watching for registration";
        }
    }

    void listShortcuts()
    {
        const QDBusMessage message = m_globalShortcutInterface->call(
            QStringLiteral("ListShortcuts"),
            m_objPathGlobalShortcuts,
            QMap<QString, QVariant>{
                {QStringLiteral("handle_token"), handleToken()},
            }
        );

        if (message.type() == QDBusMessage::ErrorMessage) {
            qCWarning(qxtCategory) << "Failed to list portal global shortcuts:"
                << message.errorMessage();
            return;
        }

        m_objPathListShortcuts = message.arguments().first().value<QDBusObjectPath>();

        QDBusConnection::sessionBus().connect(
            QStringLiteral("org.freedesktop.portal.Desktop"),
            m_objPathListShortcuts.path(),
            QStringLiteral("org.freedesktop.portal.Request"),
            QStringLiteral("Response"),
            this,
            SLOT(onListShortcuts(uint,QVariantMap))
        );
    }

private slots:
    void onListShortcuts(uint responseCode, const QVariantMap& results)
    {
        if (responseCode != 0) {
            qCWarning(qxtCategory) << "Failed to list portal global shortcuts:"
                << responseCode << results;
            return;
        }

        const auto arg = results.value(QStringLiteral("shortcuts")).value<QDBusArgument>();
        arg >> m_boundShortcuts;
        const auto it = std::remove_if(m_boundShortcuts.begin(), m_boundShortcuts.end(),
            [this](const auto &shortcut) {
                return !shortcut.second.value(QStringLiteral("description")).toString().startsWith(m_descriptionPrefix);
            });
        m_boundShortcuts.erase(it, m_boundShortcuts.end());
        for (auto &shortcut : m_boundShortcuts) {
            const auto trigger = shortcut.second.take(QStringLiteral("trigger_description")).toString();
            shortcut.second[QStringLiteral("preferred_trigger")] = normalizeShortcutString(trigger);
        }
        std::sort(m_boundShortcuts.begin(), m_boundShortcuts.end(), [](const auto &a, const auto &b) {
            return a.first < b.first;
        });
        qCDebug(qxtCategory) << "Previously registered shortcuts:" << m_boundShortcuts;

        connect(
            &m_timerBind, &QTimer::timeout,
            this, &GlobalShortcutsPortal::bindPortalGlobalShortcuts,
            Qt::UniqueConnection);

        QDBusConnection::sessionBus().connect(
            QStringLiteral("org.freedesktop.portal.Desktop"),
            QStringLiteral("/org/freedesktop/portal/desktop"),
            QStringLiteral("org.freedesktop.portal.GlobalShortcuts"),
            QStringLiteral("Activated"),
            this,
            SLOT(onPortalGlobalShortcutActivated(QDBusObjectPath,QString,qulonglong,QVariantMap))
        );

        m_timerBind.start();
    }

    void onPortalSessionCreated(uint responseCode, const QVariantMap& results)
    {
        m_sessionRequestPending = false;

        if (responseCode != 0) {
            qCWarning(qxtCategory) << "Failed to create portal global shortcuts session:"
                << responseCode << results;
            return;
        }

        m_objPathGlobalShortcuts = QDBusObjectPath(
            results.value(QStringLiteral("session_handle")).value<QString>());
        if (m_objPathGlobalShortcuts.path().isEmpty()) {
            qCWarning(qxtCategory) << "Failed to get portal global shortcuts session path:" << results;
            return;
        }

        qCDebug(qxtCategory) << "Portal global shortcut session:"
            << m_objPathGlobalShortcuts.path();

        disconnectPortal();

        listShortcuts();

        QDBusConnection::sessionBus().connect(
            QStringLiteral("org.freedesktop.portal.Desktop"),
            m_objPathGlobalShortcuts.path(),
            QStringLiteral("org.freedesktop.portal.Session"),
            QStringLiteral("Closed"),
            this,
            SLOT(onPortalSessionClosed(QVariantMap))
        );
    }

    void onPortalGlobalShortcutActivated(
        const QDBusObjectPath &,
        const QString &shortcutId,
        qulonglong ,
        const QVariantMap &)
    {
        const QString session = shortcutId.section("||", 2, 2);
        if (session != sessionName())
            return;

        const QString shortcutName = shortcutId.section("||", 1, 1);
        for (const auto &shortcut : m_shortcuts) {
            if (shortcut && shortcut->name() == shortcutName) {
                qCDebug(qxtCategory) << "Portal global shortcut activated:" << shortcutId;
                shortcut->activate();
                return;
            }
        }
        qCWarning(qxtCategory) << "Portal global shortcut failed to activate:" << shortcutName;
    }

    void onPortalServiceRegistered()
    {
        qCDebug(qxtCategory) << "Portal service registered";
        m_globalShortcutInterface = std::make_unique<QDBusInterface>(
            QStringLiteral("org.freedesktop.portal.Desktop"),
            QStringLiteral("/org/freedesktop/portal/desktop"),
            QStringLiteral("org.freedesktop.portal.GlobalShortcuts")
        );
        // Registration can be the activation of the service already handling
        // the session request. Retrying here would create a second session.
        if (m_sessionRequestPending || !m_objPathGlobalShortcuts.path().isEmpty()) {
            qCDebug(qxtCategory) << "Portal global shortcuts session is already connecting or connected";
            return;
        }

        qCDebug(qxtCategory) << "Retrying portal connection";
        resetSession();
        connectPortal();
    }

    void onPortalServiceUnregistered()
    {
        qCDebug(qxtCategory) << "Portal service unregistered, clearing session";
        resetSession();
    }

    void onPortalSessionClosed(const QVariantMap &)
    {
        qCWarning(qxtCategory) << "Portal global shortcuts session closed, reconnecting";
        resetSession();
        connectPortal();
    }

private:
    bool m_bound = false;
    bool m_sessionRequestPending = false;
    PortalShortcuts m_boundShortcuts;
    bool m_notifyRestart = true;
    std::unique_ptr<QDBusInterface> m_globalShortcutInterface;
    QString m_portalToken;
    QString m_descriptionPrefix;
    QDBusObjectPath m_objPathCreateSession;
    QDBusObjectPath m_objPathListShortcuts;
    QDBusObjectPath m_objPathGlobalShortcuts;
    QTimer m_timerBind;
    QDBusServiceWatcher m_serviceWatcher;
    QList<QPointer<QxtGlobalShortcut>> m_shortcuts;
};

namespace {

/**
 * Creates first invisible application window
 * so X11 key press events can be received.
 *
 * This is used for Cinnamon and KDE.
 */
void createFirstWindow()
{
    static QWidget *w = nullptr;
    if (!w) {
        // Try hard so the window is not visible.

        // Tool tips won't show in taskbar.
        w = new QWidget(nullptr, Qt::ToolTip);
        w->setWindowTitle(QStringLiteral("Dummy"));
        w->setWindowRole(QStringLiteral("dummy"));

        // Move out of screen (if it's not possible to show the window minimized).
        w->resize(1, 1);
        w->move(-100000, -100000);

        // Show and hide quickly.
        w->showMinimized();
        w->hide();
    }
}

QVector<quint32> maskModifiers()
{
    return QVector<quint32>() << 0 << Mod2Mask << LockMask << (Mod2Mask | LockMask);
}

using X11ErrorHandler = int (*)(Display* display, XErrorEvent* event);

class QxtX11ErrorHandler final {
public:
    static bool error;

    static int qxtX11ErrorHandler(Display* display, XErrorEvent *event)
    {
        Q_UNUSED(display)
        switch (event->error_code)
        {
            case BadAccess:
            case BadValue:
            case BadWindow:
                if (event->request_code == 33 /* X_GrabKey */ ||
                        event->request_code == 34 /* X_UngrabKey */)
                {
                    error = true;
                    //TODO:
                    //char errstr[256];
                    //XGetErrorText(dpy, err->error_code, errstr, 256);
                }
        }
        return 0;
    }

    QxtX11ErrorHandler()
        : m_previousErrorHandler(nullptr)
    {
        error = false;
        m_previousErrorHandler = XSetErrorHandler(qxtX11ErrorHandler);
    }

    ~QxtX11ErrorHandler()
    {
        XSetErrorHandler(m_previousErrorHandler);
    }
    QxtX11ErrorHandler(const QxtX11ErrorHandler &) = delete;
    QxtX11ErrorHandler &operator=(const QxtX11ErrorHandler &) = delete;
    QxtX11ErrorHandler(QxtX11ErrorHandler &&) = delete;
    QxtX11ErrorHandler &operator=(QxtX11ErrorHandler &&) = delete;


private:
    X11ErrorHandler m_previousErrorHandler;
};

bool QxtX11ErrorHandler::error = false;

class QxtX11Data final {
public:
    QxtX11Data()
        : m_display(nullptr)
    {
        if ( !usePortal() ) {
            createFirstWindow();
            m_display = X11Info::display();
        }
    }

    bool isValid()
    {
        return X11Info::isPlatformX11() && m_display != nullptr;
    }

    Display *display()
    {
        Q_ASSERT(isValid());
        return m_display;
    }

    Window rootWindow()
    {
        return DefaultRootWindow(display());
    }

    bool grabKey(quint32 keycode, quint32 modifiers, Window window)
    {
        QxtX11ErrorHandler errorHandler;

        for (const auto maskMods : maskModifiers()) {
            XGrabKey(display(), static_cast<int>(keycode), modifiers | maskMods, window, True,
                     GrabModeAsync, GrabModeAsync);
            if (errorHandler.error)
                break;
        }

        if (errorHandler.error) {
            ungrabKey(keycode, modifiers, window);
            return false;
        }

        return true;
    }

    bool ungrabKey(quint32 keycode, quint32 modifiers, Window window)
    {
        QxtX11ErrorHandler errorHandler;

        for (const auto maskMods : maskModifiers()) {
            XUngrabKey(display(), static_cast<int>(keycode), modifiers | maskMods, window);
        }

        return !errorHandler.error;
    }

private:
    Display *m_display;
};

KeySym qtKeyToXKeySym(Qt::Key key, Qt::KeyboardModifiers mods)
{
    int i = 0;

    if ( mods.testFlag(Qt::KeypadModifier) ) {
        switch (key) {
        case Qt::Key_0: return XK_KP_Insert;
        case Qt::Key_1: return XK_KP_End;
        case Qt::Key_2: return XK_KP_Down;
        case Qt::Key_3: return XK_KP_Page_Down;
        case Qt::Key_4: return XK_KP_Left;
        case Qt::Key_5: return XK_KP_Begin;
        case Qt::Key_6: return XK_KP_Right;
        case Qt::Key_7: return XK_KP_Home;
        case Qt::Key_8: return XK_KP_Up;
        case Qt::Key_9: return XK_KP_Page_Up;
        default: break;
        }

        for (; KeyTbl[i] != 0; i += 2) {
            if (KeyTbl[i] == XK_Num_Lock)
                break;
        }
    } else {
        const auto keySym = XStringToKeysym(QKeySequence(key).toString().toLatin1().data());
        if (keySym != NoSymbol)
            return keySym;
    }

    for (; KeyTbl[i] != 0; i += 2) {
        if (KeyTbl[i + 1] == key)
            return KeyTbl[i];
    }

    return static_cast<ushort>(key);
}

} // namespace

bool QxtGlobalShortcutPrivate::nativeEventFilter(
    const QByteArray &eventType, void *message, NativeEventResult *result)
{
    Q_UNUSED(result)

    xcb_key_press_event_t *kev = nullptr;
    if (eventType == "xcb_generic_event_t") {
        xcb_generic_event_t* ev = static_cast<xcb_generic_event_t *>(message);
        if ((ev->response_type & 127) == XCB_KEY_PRESS)
            kev = static_cast<xcb_key_press_event_t *>(message);
    }

    if (kev != nullptr) {
        unsigned int keycode = kev->detail;
        unsigned int keystate = 0;
        if(kev->state & XCB_MOD_MASK_1)
            keystate |= Mod1Mask;
        if(kev->state & XCB_MOD_MASK_CONTROL)
            keystate |= ControlMask;
        if(kev->state & XCB_MOD_MASK_4)
            keystate |= Mod4Mask;
        if(kev->state & XCB_MOD_MASK_SHIFT)
            keystate |= ShiftMask;
        activateShortcut(keycode,
            // Mod1Mask == Alt, Mod4Mask == Meta
            keystate & (ShiftMask | ControlMask | Mod1Mask | Mod4Mask));
    }
    return false;
}

void QxtGlobalShortcutPrivate::init()
{
    if ( !usePortal() )
        initFallback();
}

void QxtGlobalShortcutPrivate::destroy()
{
    if ( !usePortal() )
        destroyFallback();
}

bool QxtGlobalShortcutPrivate::setShortcut(const QKeySequence& shortcut)
{
    if ( !usePortal() )
        return setShortcutFallback(shortcut);

    auto portal = GlobalShortcutsPortal::instance();

    setKeySequence(shortcut);
    portal->addShortcut(q_ptr);
    registered = true;
    return true;
}

bool QxtGlobalShortcutPrivate::unsetShortcut()
{
    if ( !usePortal() )
        return unsetShortcutFallback();

    auto portal = GlobalShortcutsPortal::instance();
    portal->removeShortcut(q_ptr);
    registered = false;
    return true;
}

quint32 QxtGlobalShortcutPrivate::nativeModifiers(Qt::KeyboardModifiers modifiers)
{
    if ( usePortal() )
        return 0;

    // ShiftMask, LockMask, ControlMask, Mod1Mask, Mod2Mask, Mod3Mask, Mod4Mask, and Mod5Mask
    quint32 native = 0;
    if (modifiers & Qt::ShiftModifier)
        native |= ShiftMask;
    if (modifiers & Qt::ControlModifier)
        native |= ControlMask;
    if (modifiers & Qt::AltModifier)
        native |= Mod1Mask;
    if (modifiers & Qt::MetaModifier)
        native |= Mod4Mask;

    // TODO: resolve these?
    //if (modifiers & Qt::MetaModifier)
    //if (modifiers & Qt::KeypadModifier)
    //if (modifiers & Qt::GroupSwitchModifier)
    return native;
}

quint32 QxtGlobalShortcutPrivate::nativeKeycode(Qt::Key key, Qt::KeyboardModifiers mods)
{
    QxtX11Data x11;
    if (!x11.isValid())
        return 0;

    const KeySym keysym = qtKeyToXKeySym(key, mods);
    return XKeysymToKeycode(x11.display(), keysym);
}

bool QxtGlobalShortcutPrivate::registerShortcut(quint32 nativeKey, quint32 nativeMods)
{
    QxtX11Data x11;
    return x11.isValid() && x11.grabKey(nativeKey, nativeMods, x11.rootWindow());
}

bool QxtGlobalShortcutPrivate::unregisterShortcut(quint32 nativeKey, quint32 nativeMods)
{
    QxtX11Data x11;
    return x11.isValid() && x11.ungrabKey(nativeKey, nativeMods, x11.rootWindow());
}

#include "qxtglobalshortcut_x11.moc"
