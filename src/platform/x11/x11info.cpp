// SPDX-License-Identifier: GPL-3.0-or-later

#include "x11info.h"

#include <QByteArray>
#include <QGuiApplication>

#ifndef COPYQ_WITH_X11
struct _XDisplay {};
#else
#   include <X11/Xlib.h>
#endif

namespace {

bool isWaylandSession()
{
    return qgetenv("XDG_SESSION_TYPE") == "wayland"
        || !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY");
}

bool isGnomeDesktop()
{
    if (qgetenv("XDG_CURRENT_DESKTOP").toLower().contains("gnome"))
        return true;

    const auto session = qgetenv("XDG_SESSION_DESKTOP").toLower();
    return session == "gnome" || session == "ubuntu" || session == "ubuntu-wayland";
}

bool portalOverrideEnabled()
{
    return qgetenv("COPYQ_USE_PORTAL") == "1";
}

bool portalOverrideDisabled()
{
    return qgetenv("COPYQ_USE_PORTAL") == "0";
}

} // namespace

bool X11Info::isPlatformX11()
{
    return QGuiApplication::platformName() == QStringLiteral("xcb");
}

bool X11Info::usePortalGlobalShortcuts()
{
    if (portalOverrideEnabled())
        return true;
    if (portalOverrideDisabled())
        return false;
    if (!isPlatformX11())
        return true;

    // XWayland on GNOME Wayland: passive XGrabKey only arrives while CopyQ
    // itself is focused, so the show/hide shortcut never fires from elsewhere.
    return isWaylandSession() && isGnomeDesktop();
}

bool X11Info::needsHostPortalAppId()
{
    if (qEnvironmentVariableIsSet("FLATPAK_ID"))
        return false;
    if (portalOverrideDisabled())
        return false;
    if (portalOverrideEnabled())
        return true;
    if (!isWaylandSession())
        return false;

    // Forced XWayland is the GNOME clipboard workaround. Other desktops
    // still receive X11 grabs from XWayland, and their portal backends do
    // not all implement GlobalShortcuts.
    const QByteArray platform = qgetenv("QT_QPA_PLATFORM");
    if (platform == "xcb")
        return isGnomeDesktop();

    return platform.isEmpty() || platform == "wayland";
}

bool X11Info::isGnomeXWayland()
{
    if ( qgetenv("XAUTHORITY").contains("mutter-Xwayland") )
        return true;

    // Flatpak replaces XAUTHORITY with its own path inside the sandbox.
    // DISPLAY is only set if the app has access to the X11 socket.
    return qEnvironmentVariableIsSet("FLATPAK_ID")
        && !qEnvironmentVariableIsEmpty("DISPLAY")
        && isWaylandSession()
        && isGnomeDesktop();
}

Display *X11Info::display()
{
#ifndef COPYQ_WITH_X11
    return nullptr;
#else
    auto *x11App = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    return x11App ? x11App->display() : nullptr;
#endif
}
