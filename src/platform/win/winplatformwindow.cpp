// SPDX-License-Identifier: GPL-3.0-or-later

#include "platform/platformcommon.h"
#include "winplatformwindow.h"

#include "common/appconfig.h"
#include "common/log.h"
#include "common/sleeptimer.h"

#include <QApplication>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QString>
#include <QVector>
#include <QWidget>

namespace {

QString windowTitle(HWND window)
{
    WCHAR buf[1024];
    GetWindowTextW(window, buf, 1024);
    return QString::fromUtf16(reinterpret_cast<ushort *>(buf));
}

INPUT createInput(WORD key, DWORD flags = 0)
{
    INPUT input;

    input.type = INPUT_KEYBOARD;
    input.ki.wVk = key;
    input.ki.wScan = 0;
    input.ki.dwFlags = KEYEVENTF_UNICODE | flags;
    input.ki.time = 0;
    input.ki.dwExtraInfo = GetMessageExtraInfo();

    return input;
}

QString windowLogText(QString text, HWND window)
{
    const QString windowInfo =
            QString("%1").arg(reinterpret_cast<quintptr>(window))
            + " \"" + windowTitle(window) + "\"";

    text.prepend("Window " + windowInfo + ": ");

    const DWORD lastError = GetLastError();
    if (lastError != 0)
        text.append( QString(" (last error is %1)").arg(GetLastError()) );

    return text;
}

void logWindowWarning(const char *text, HWND window)
{
    log( windowLogText(text, window), LogWarning );
}

void logWindowDebug(const char *text, HWND window)
{
    COPYQ_LOG( windowLogText(text, window) );
}

bool raiseWindowHelper(HWND window)
{
    if (!SetForegroundWindow(window)) {
        logWindowWarning("Failed to raise: SetForegroundWindow() == false", window);
        return false;
    }

    SetWindowPos(window, HWND_TOP, 0, 0, 0, 0,
                 SWP_DRAWFRAME | SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);

    logWindowDebug("Raised", window);

    return true;
}

bool raiseWindow(HWND window)
{
    if (!IsWindowVisible(window)) {
        logWindowWarning("Failed to raise: IsWindowVisible() == false", window);
        return false;
    }

    // WORKAROUND: Set foreground window if even this process is not in foreground.
    const auto thisThreadId = GetCurrentThreadId();
    const auto foregroundThreadId = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
    if (thisThreadId != foregroundThreadId) {
        if ( AttachThreadInput(thisThreadId, foregroundThreadId, true) ) {
            logWindowDebug("Attached foreground thread", window);
            const bool result = raiseWindowHelper(window);
            AttachThreadInput(thisThreadId, foregroundThreadId, false);
            return result;
        }

        logWindowDebug("Failed to attach foreground thread", window);
    }

    return raiseWindowHelper(window);
}

HWND foregroundFocus(HWND window)
{
    if (!window || window != GetForegroundWindow() || !IsWindowVisible(window))
        return nullptr;

    DWORD pid = 0;
    const DWORD thread = GetWindowThreadProcessId(window, &pid);
    if (!thread || pid == GetCurrentProcessId())
        return nullptr;

    GUITHREADINFO info{};
    info.cbSize = sizeof(info);
    constexpr DWORD transient =
        GUI_INMENUMODE | GUI_INMOVESIZE | GUI_POPUPMENUMODE | GUI_SYSTEMMENUMODE;
    if (!GetGUIThreadInfo(thread, &info) || info.hwndActive != window
            || !info.hwndFocus || (info.flags & transient))
        return nullptr;
    if (info.hwndFocus != window && !IsChild(window, info.hwndFocus))
        return nullptr;

    return info.hwndFocus;
}

bool isModifierPressed(bool async = false)
{
    const auto isKeyPressed = [async](int key) {
        return (async ? GetAsyncKeyState(key) : GetKeyState(key)) < 0;
    };
    return isKeyPressed(VK_LWIN)
        || isKeyPressed(VK_RWIN)
        || isKeyPressed(VK_LCONTROL)
        || isKeyPressed(VK_RCONTROL)
        || isKeyPressed(VK_LSHIFT)
        || isKeyPressed(VK_RSHIFT)
        || isKeyPressed(VK_LMENU)
        || isKeyPressed(VK_RMENU)
        || isKeyPressed(VK_MENU);
}

bool waitForModifiersReleased(const AppConfig &config)
{
    const int maxWaitForModsReleaseMs = config.option<Config::window_wait_for_modifier_released_ms>();
    if (maxWaitForModsReleaseMs >= 0) {
        SleepTimer t(maxWaitForModsReleaseMs);
        while (t.sleep()) {
            if (!isModifierPressed())
                return true;
        }
    }

    return !isModifierPressed();
}

bool sendInputs(QVector<INPUT> input, HWND wnd)
{
    const UINT numberOfAddedEvents = SendInput( input.size(), input.data(), sizeof(INPUT) );
    if (numberOfAddedEvents == 0u) {
        logWindowWarning("Failed to simulate key events", wnd);
        return false;
    }
    return true;
}

bool sendChord(WORD modifier, WORD key, HWND window)
{
    return sendInputs({
        createInput(modifier),
        createInput(key),
        createInput(key, KEYEVENTF_KEYUP),
        createInput(modifier, KEYEVENTF_KEYUP)
    }, window);
}

bool pasteWhileFocused(HWND window, HWND focus, WORD modifier, WORD key, int timeoutMs)
{
    // With no focus change, key releases go to the other application's
    // input queue. Recheck the target whenever we process events.
    const QDeadlineTimer deadline(timeoutMs, Qt::PreciseTimer);
    for (;;) {
        const bool pressed = isModifierPressed(true);
        if (foregroundFocus(window) != focus)
            return false;
        if (!pressed)
            return sendChord(modifier, key, window);

        const auto remaining = deadline.remainingTime();
        if (remaining <= 0) {
            logWindowWarning("Failed to simulate key presses while modifiers are pressed", window);
            return false;
        }
        waitMs(int(qMin<qint64>(remaining, 8)));
    }
}

} // namespace

WinPlatformWindow::WinPlatformWindow(HWND window)
    : m_window(window)
{
}

bool WinPlatformWindow::matchesWidget(const QWidget *widget) const
{
    return widget
        && widget->windowHandle()
        && reinterpret_cast<HWND>(widget->winId()) == m_window;
}


QString WinPlatformWindow::getTitle()
{
    return windowTitle(m_window);
}

void WinPlatformWindow::raise()
{
    m_raised = true;
    raiseWindow(m_window);
}

bool WinPlatformWindow::pasteFromClipboard()
{
    const AppConfig config;

    const bool ctrlV = pasteWithCtrlV(*this, config);
    const WORD modifier = ctrlV ? VK_LCONTROL : VK_LSHIFT;
    const WORD key = ctrlV ? 'V' : VK_INSERT;

    // A window raised by the main window or tray may still be gaining focus.
    // Keep custom timings intact, including short modifier release timeouts.
    const int afterRaise = config.option<Config::window_wait_after_raised_ms>();
    const int timeout = config.option<Config::window_wait_for_modifier_released_ms>();
    if (!m_raised && config.option<Config::window_wait_before_raise_ms>() == 0
            && afterRaise == Config::window_wait_after_raised_ms::defaultValue()
            && timeout == Config::window_wait_for_modifier_released_ms::defaultValue()
            && config.option<Config::window_key_press_time_ms>() == 0) {
        if (const HWND focus = foregroundFocus(m_window)) {
            // Allow the same total time to release a held shortcut as before.
            return pasteWhileFocused(m_window, focus, modifier, key, afterRaise + timeout);
        }
    }

    return sendKeyPress(modifier, key, config);
}

bool WinPlatformWindow::copyToClipboard()
{
    const AppConfig config;

    const DWORD clipboardSequenceNumber = GetClipboardSequenceNumber();
    if ( !sendKeyPress(VK_LCONTROL, 'C', config) )
        return false;

    // Wait for clipboard to change.
    QElapsedTimer t;
    t.start();
    while ( clipboardSequenceNumber == GetClipboardSequenceNumber() && t.elapsed() < 2000 )
        QApplication::processEvents(QEventLoop::AllEvents, 100);

    return clipboardSequenceNumber != GetClipboardSequenceNumber();
}

bool WinPlatformWindow::sendKeyPress(WORD modifier, WORD key, const AppConfig &config)
{
    waitMs(config.option<Config::window_wait_before_raise_ms>());

    if (!raiseWindow(m_window))
        return false;

    waitMs(config.option<Config::window_wait_after_raised_ms>());

    // Wait for user to release modifiers.
    if (!waitForModifiersReleased(config)) {
        logWindowWarning("Failed to simulate key presses while modifiers are pressed", m_window);
        return false;
    }

    const int keyPressTimeMs = config.option<Config::window_key_press_time_ms>();
    if (keyPressTimeMs <= 0)
        return sendChord(modifier, key, m_window);

    const bool sent = sendInputs({
        createInput(modifier),
        createInput(key)
    }, m_window);
    if (!sent)
        return false;

    waitMs(keyPressTimeMs);

    return sendInputs({
       createInput(key, KEYEVENTF_KEYUP),
       createInput(modifier, KEYEVENTF_KEYUP)
    }, m_window);
}
