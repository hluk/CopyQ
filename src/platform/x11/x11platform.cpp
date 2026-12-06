// SPDX-License-Identifier: GPL-3.0-or-later

#include "x11platform.h"

#include "x11info.h"

#include "app/applicationexceptionhandler.h"
#include "common/log.h"
#include "common/config.h"
#include "common/textdata.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>
#include <QWidget>
#include <QFile>

#include "x11platformclipboard.h"

#ifdef COPYQ_WITH_X11
#   include "x11platformwindow.h"
#   include <X11/Xatom.h>
#   include <X11/Xlib.h>
#endif

#include <memory>
#include <unistd.h>

namespace {

// Must run before QApplication. The xcb plugin and Qt's own portal
// registration both talk to the portal during construction; on
// xdg-desktop-portal >= 1.21 the first call freezes the connection to an
// empty app id and a later Register() fails with "already associated".
void registerHostPortalAppId()
{
    if (!X11Info::needsHostPortalAppId())
        return;
    if (qEnvironmentVariableIsEmpty("DBUS_SESSION_BUS_ADDRESS"))
        return;

    const QString appId = QGuiApplication::desktopFileName();
    if (appId.isEmpty())
        return;

    const auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;

    QDBusMessage message = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.portal.Desktop"),
        QStringLiteral("/org/freedesktop/portal/desktop"),
        QStringLiteral("org.freedesktop.host.portal.Registry"),
        QStringLiteral("Register"));
    message << appId << QVariantMap();

    const QDBusMessage reply = bus.call(message);
    if (reply.type() != QDBusMessage::ErrorMessage) {
        COPYQ_LOG(QStringLiteral("Registered portal app id \"%1\"").arg(appId));
        return;
    }

    const QString errorName = reply.errorName();
    const bool portalMissing =
        errorName == QLatin1String("org.freedesktop.DBus.Error.ServiceUnknown")
        || errorName == QLatin1String("org.freedesktop.DBus.Error.NameHasNoOwner")
        || errorName == QLatin1String("org.freedesktop.DBus.Error.UnknownMethod")
        || errorName == QLatin1String("org.freedesktop.DBus.Error.UnknownInterface");
    log(QStringLiteral("Failed to register portal app id \"%1\": %2")
            .arg(appId, reply.errorMessage()),
        portalMissing ? LogDebug : LogWarning);
}

const char *defaultDesktopFileContent =
R"([Desktop Entry]
Name=CopyQ
Icon=copyq
GenericName=Clipboard Manager
Type=Application
Terminal=false
StartupNotify=false
X-KDE-autostart-after=panel
X-KDE-StartupNotify=false
X-KDE-UniqueApplet=true
)";

#ifdef COPYQ_WITH_X11
int (*old_xio_errhandler)(Display *) = nullptr;

// Try to handle X11 fatal error gracefully.
int copyq_xio_errhandler(Display *display)
{
    // Try to call MainWindow::saveTabs().
    if ( QCoreApplication::instance() ) {
        for ( auto obj : qApp->topLevelWidgets() ) {
            if (obj->objectName() == "MainWindow") {
                QMetaObject::invokeMethod(obj, "saveTabs");
                break;
            }
        }
    }

    // Call the old handler (possibly for Qt).
    if (old_xio_errhandler)
        old_xio_errhandler(display);

    // As documentation for XSetIOErrorHandler states, this function should not return.
    exit(1);
}
#endif

#ifdef COPYQ_DESKTOP_FILE
QString getDesktopFilename()
{
    const QString configDir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    const QString path = QStringLiteral("%1/autostart/%2.desktop")
        .arg( configDir, QCoreApplication::applicationName() );
    if ( QFile::exists(path) )
        return path;

    const QString sessionName = qApp->property("CopyQ_session_name").toString();
    const QString desktopName = sessionName.isEmpty()
        ? QGuiApplication::desktopFileName()
        : QStringLiteral("%1-%2").arg(QGuiApplication::desktopFileName(), sessionName);
    return QStringLiteral("%1/autostart/%2.desktop")
        .arg( configDir, desktopName );
}
#endif

void printFileError(const QFile &file, const char *message, LogLevel logLevel = LogError)
{
    log( QString("%1 \"%2\": %3")
         .arg( QString::fromLatin1(message), file.fileName(), file.errorString()),
         logLevel );
}

void maybePrintFileError(const QFile &file, const char *message)
{
    if (file.error() != QFile::NoError)
        printFileError(file, message);
}

} // namespace

PlatformNativeInterface *platformNativeInterface()
{
    static X11Platform platform;
    return &platform;
}

X11Platform::~X11Platform() = default;

PlatformWindowPtr X11Platform::getWindow(WId winId)
{
#ifdef COPYQ_WITH_X11
    if (!X11Info::isPlatformX11())
        return PlatformWindowPtr();

    std::unique_ptr<X11PlatformWindow> window(new X11PlatformWindow(winId));
    return PlatformWindowPtr(window->isValid() ? window.release() : nullptr);
#else
    Q_UNUSED(winId)
    return PlatformWindowPtr();
#endif
}

PlatformWindowPtr X11Platform::getCurrentWindow()
{
#ifdef COPYQ_WITH_X11
    if (!X11Info::isPlatformX11())
        return PlatformWindowPtr();

    std::unique_ptr<X11PlatformWindow> window(new X11PlatformWindow());
    return PlatformWindowPtr(window->isValid() ? window.release() : nullptr);
#else
    return PlatformWindowPtr();
#endif
}

bool X11Platform::canAutostart()
{
#if defined(COPYQ_AUTOSTART) && defined(COPYQ_DESKTOP_FILE)
    return true;
#else
    return false;
#endif
}

bool X11Platform::isAutostartEnabled()
{
#if defined(COPYQ_AUTOSTART) && defined(COPYQ_DESKTOP_FILE)
    const QString filename = getDesktopFilename();

    QFile desktopFile(filename);

    if ( !desktopFile.exists() )
        return false;

    if ( !desktopFile.open(QIODevice::ReadOnly | QIODevice::Text) )
        return false;

    const QRegularExpression re("^Hidden\\s*=\\s*([a-zA-Z01]+)");

    while ( !desktopFile.atEnd() ) {
        const QString line = getTextData(desktopFile.readLine());
        const auto m = re.match(line);
        if (m.hasMatch()) {
            const QString value = m.captured(1);
            return !(value.startsWith("True") || value.startsWith("true") || value.startsWith("0"));
        }
    }

    return true;
#else
    return false;
#endif
}

void X11Platform::setAutostartEnabled(bool enable)
{
#if defined(COPYQ_AUTOSTART) && defined(COPYQ_DESKTOP_FILE)
    if ( isAutostartEnabled() == enable )
        return;

    const QString filename = getDesktopFilename();

    const auto autostartPath = QDir::cleanPath(filename + "/..");
    QDir autostartDir(autostartPath);
    if ( !autostartDir.mkpath(".") ) {
        log( QString("Failed to create autostart path \"%1\"").arg(autostartPath) );
        return;
    }

    QFile desktopFile2(filename + ".new");
    if ( !desktopFile2.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text) ) {
        printFileError(desktopFile2, "Failed to create new desktop file");
        return;
    }

    const QRegularExpression re("^(Hidden|X-GNOME-Autostart-enabled|Exec)\\s*=\\s*");

    QFile desktopFile(filename);
    bool createUserDesktopFile = !desktopFile.exists();
    if (createUserDesktopFile)
        desktopFile.setFileName(COPYQ_DESKTOP_FILE);

    if ( desktopFile.open(QIODevice::ReadOnly | QIODevice::Text) ) {
        while ( !desktopFile.atEnd() ) {
            const QString line = getTextData(desktopFile.readLine());
            if ( !line.contains(re) )
                desktopFile2.write(line.toUtf8());
        }
        desktopFile.close();
        maybePrintFileError(desktopFile, "Failed to read desktop file");
    } else {
        // Installed desktop file not found (can happen when running tests).
        printFileError(desktopFile, "Failed to open desktop file", LogNote);
        desktopFile2.write(defaultDesktopFileContent);
    }

#ifdef COPYQ_AUTOSTART_COMMAND
    QString cmd = COPYQ_AUTOSTART_COMMAND;
#else
    QString cmd = "\"" + applicationLaunchPath() + "\"";
#endif
    const QString sessionName = qApp->property("CopyQ_session_name").toString();
    if ( !sessionName.isEmpty() )
        cmd.append(" -s " + sessionName);
    desktopFile2.write("Exec=" + cmd.toUtf8() + "\n");

    desktopFile2.write("Hidden=");
    desktopFile2.write(enable ? "false" : "true");
    desktopFile2.write("\n");

    desktopFile2.write("X-GNOME-Autostart-enabled=");
    desktopFile2.write(enable ? "true" : "false");
    desktopFile2.write("\n");

    QFile::remove(filename);
    desktopFile2.rename(filename);

    maybePrintFileError(desktopFile2, "Failed to write desktop file");
#else
    Q_UNUSED(enable)
#endif
}

QCoreApplication *X11Platform::createConsoleApplication(int &argc, char **argv)
{
    return new ApplicationExceptionHandler<QCoreApplication>(argc, argv);
}

QApplication *X11Platform::createServerApplication(int &argc, char **argv)
{
    registerHostPortalAppId();
#ifdef COPYQ_WITH_X11
    if (X11Info::isPlatformX11())
        old_xio_errhandler = XSetIOErrorHandler(copyq_xio_errhandler);
#endif
    return new ApplicationExceptionHandler<QApplication>(argc, argv);
}

QGuiApplication *X11Platform::createClipboardProviderApplication(int &argc, char **argv)
{
    // WORKAROUND: On GNOME Wayland session, run clipboard monitor/provider
    // processes in XWayland mode, because GNOME does not support the
    // wlr-data-control protocol required for clipboard access.
    if ( qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")
         && qgetenv("XAUTHORITY").contains("mutter-Xwayland") )
    {
        qputenv("QT_QPA_PLATFORM", "xcb");
    }

    return new ApplicationExceptionHandler<QGuiApplication>(argc, argv);
}

QCoreApplication *X11Platform::createClientApplication(int &argc, char **argv)
{
    return new ApplicationExceptionHandler<QCoreApplication>(argc, argv);
}

QGuiApplication *X11Platform::createTestApplication(int &argc, char **argv)
{
    return new ApplicationExceptionHandler<QGuiApplication>(argc, argv);
}

PlatformClipboardPtr X11Platform::clipboard()
{
    return PlatformClipboardPtr(new X11PlatformClipboard());
}

QStringList X11Platform::getCommandLineArguments(int argc, char **argv)
{
    if (argc == 0)
        return QStringList();

    QStringList arguments;
    arguments.reserve(argc - 1);

    for (int i = 1; i < argc; ++i)
        arguments.append( QString::fromUtf8(argv[i]) );

    return arguments;
}

bool X11Platform::findPluginDir(QDir *pluginsDir)
{
    pluginsDir->setPath( qApp->applicationDirPath() );

    if ( pluginsDir->dirName() == QLatin1String("bin")
         && pluginsDir->cdUp()
         && (pluginsDir->cd(QLatin1String("lib64")) || pluginsDir->cd(QLatin1String("lib")))
         && pluginsDir->cd(QLatin1String("copyq")) )
    {
        // OK, installed in /usr/local/bin or /usr/bin.
        return true;
    }

    pluginsDir->setPath( qApp->applicationDirPath() );

    if ( pluginsDir->cd(QLatin1String("plugins")) ) {
        // OK, plugins in same directory as executable.
        pluginsDir->cd(QLatin1String("copyq"));
        return true;
    }

    return false;
}

QString X11Platform::defaultEditorCommand()
{
    // gedit is not necessarily installed: use the first available editor
    // which does not return until the file is closed.
    static const struct {
        const char *executable;
        const char *command;
    } editors[] = {
        {"gedit", "gedit --standalone -- %1"},
        {"gnome-text-editor", "gnome-text-editor --standalone -- %1"},
        {"kate", "kate --block %1"},
        {"kwrite", "kwrite --block %1"},
        {"mousepad", "mousepad --disable-server %1"},
        {"pluma", "pluma --standalone -- %1"},
        {"xed", "xed --standalone -- %1"},
    };
    for (const auto &editor : editors) {
        if ( !QStandardPaths::findExecutable(QLatin1String(editor.executable)).isEmpty() )
            return QLatin1String(editor.command);
    }

    return QLatin1String("gedit --standalone -- %1");
}

QString X11Platform::translationPrefix()
{
    return QString();
}

qint64 X11Platform::processResidentMemoryBytes(qint64 pid)
{
    QFile statm(QStringLiteral("/proc/%1/statm").arg(pid));
    if (!statm.open(QIODevice::ReadOnly))
        return -1;
    const QList<QByteArray> fields = statm.readAll().split(' ');
    if (fields.size() < 2)
        return -1;
    return fields.at(1).toLongLong() * sysconf(_SC_PAGESIZE);
}
