// Windows' half of the platform seam (platform.h).

#include "platform.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QGuiApplication>
#include <QObject>
#include <QPalette>
#include <vector>

#include "screensource.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <sddl.h>

namespace {

// The user's SID as text, such as S-1-5-21-…; empty if Windows won't say.
QString userSid() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return {};
    QString sid;
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    std::vector<BYTE> buffer(size);
    if (size > 0 && GetTokenInformation(token, TokenUser, buffer.data(), size, &size)) {
        LPWSTR text = nullptr;
        if (ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER *>(buffer.data())->User.Sid, &text)) {
            sid = QString::fromWCharArray(text);
            LocalFree(text);
        }
    }
    CloseHandle(token);
    return sid;
}

// Windows sends WM_QUERYENDSESSION and WM_ENDSESSION to every top-level
// window at logoff and shutdown, and stops the process soon after
// WM_ENDSESSION returns. Lumen may have no window of its own (it runs in the
// background), so it keeps a hidden one just for these. A message-only window
// wouldn't do: it gets no broadcasts.
class SessionWatcher : public QObject {
public:
    SessionWatcher(QObject *parent, std::function<void()> ended) : QObject(parent), m_ended(std::move(ended)) {
        WNDCLASSW windowClass{};
        windowClass.lpfnWndProc = &SessionWatcher::windowProc;
        windowClass.hInstance = GetModuleHandleW(nullptr);
        windowClass.lpszClassName = ClassName;
        // Fails harmlessly when a second watcher registers it again.
        RegisterClassW(&windowClass);
        m_window = CreateWindowExW(0, ClassName, L"Lumen", WS_OVERLAPPED, 0, 0, 0, 0, nullptr, nullptr,
                                   windowClass.hInstance, nullptr);
        if (m_window)
            SetWindowLongPtrW(m_window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    }

    ~SessionWatcher() override {
        if (m_window)
            DestroyWindow(m_window);
    }

    static constexpr const wchar_t *ClassName = L"LumenSessionEnd";

private:
    static LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_QUERYENDSESSION)
            return TRUE;
        if (message == WM_ENDSESSION) {
            auto *self = reinterpret_cast<SessionWatcher *>(GetWindowLongPtrW(window, GWLP_USERDATA));
            // wParam is false when the session isn't ending after all.
            if (wParam && self && !self->m_done) {
                self->m_done = true;
                self->m_ended();
            }
            return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    HWND m_window = nullptr;
    std::function<void()> m_ended;
    bool m_done = false;
};

} // namespace

QString Platform::instanceName() {
    // Named pipes share one namespace for the whole machine, so the name
    // carries the user: with fast user switching, a second user's Lumen must
    // not reach the first one's. QLocalServer::UserAccessOption also keeps
    // other users out of the pipe itself.
    QString user = userSid();
    if (user.isEmpty())
        user = qEnvironmentVariable("USERNAME");
    return "lumen-" + user;
}

QString Platform::openRgbProgram() { return {}; }

std::unique_ptr<Autostart> Platform::autostart(const QString &executable) {
    return std::make_unique<RunKeyAutostart>(RunKeyAutostart::RunKey, QSettings::NativeFormat, executable);
}

QColor Platform::systemAccent() {
    // Qt's Windows palette carries the accent the user picked, already in the
    // shade Windows itself uses on a light or a dark background. Other
    // platforms (the tests' offscreen one) only have a default there.
    if (!qGuiApp || QGuiApplication::platformName() != "windows")
        return {};
    return QGuiApplication::palette().color(QPalette::Accent);
}

// Capturing the screen on Windows (Windows.Graphics.Capture or DXGI desktop
// duplication) isn't built yet.
// A Lumen the installer put in place (its uninstaller sits beside it) says
// when a new installer is out, and leaves running it to the user: an
// installer Lumen downloaded itself would skip SmartScreen, so that waits for
// signed builds. A zip or a build from source says nothing.
std::optional<Platform::UpdateTarget> Platform::updateTarget() {
    if (!QFileInfo::exists(QCoreApplication::applicationDirPath() + "/unins000.exe"))
        return std::nullopt;
    return UpdateTarget{"-windows-x86_64-setup.exe", {}};
}

std::unique_ptr<ScreenSource> Platform::screenSource() { return nullptr; }

void Platform::watchSessionEnd(QObject *parent, std::function<void()> ended) {
    new SessionWatcher(parent, std::move(ended));
}
