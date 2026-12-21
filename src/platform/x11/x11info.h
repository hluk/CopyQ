// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wreserved-identifier"
#endif

typedef struct _XDisplay Display;

#ifdef __clang__
#pragma clang diagnostic pop
#endif

class X11Info {
public:
    static bool isPlatformX11();
    static Display *display();

    // GlobalShortcuts portal instead of an X11 key grab.
    // True for native Wayland, and for an XWayland process on a GNOME
    // Wayland session (mutter does not deliver XGrabKey to an unfocused
    // XWayland client). COPYQ_USE_PORTAL=1 forces it; =0 disables it.
    static bool usePortalGlobalShortcuts();

    // xdg-desktop-portal >= 1.21 rejects GlobalShortcuts.CreateSession
    // unless this process's D-Bus connection was registered with an app id
    // before any other portal call. Call before QApplication is constructed.
    static bool needsHostPortalAppId();

    // True if X11 (XWayland) connection is available on a GNOME Wayland
    // session. GNOME does not support the Wayland clipboard protocols,
    // so clipboard access needs to go through XWayland.
    static bool isGnomeXWayland();
};
