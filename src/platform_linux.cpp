// Linux's half of the platform seam (platform.h).

#include "platform.h"

#include <QCoreApplication>
#include <QDir>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <csignal>
#include <sys/socket.h>
#include <unistd.h>

#include "screencast.h"

namespace {

// The signal handler may only write to a file descriptor; the event loop
// reads it and calls the callback.
int signalPipe[2] = {-1, -1};

} // namespace

QString Platform::instanceName() {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty())
        dir = QDir::tempPath();
    return dir + QString("/lumen-%1.sock").arg(getuid());
}

QString Platform::openRgbProgram() {
    // A bare name that isn't executable reads as "not installed".
    const QString openrgb = QStandardPaths::findExecutable("openrgb");
    return openrgb.isEmpty() ? QString("openrgb") : openrgb;
}

std::unique_ptr<Autostart> Platform::autostart(const QString &executable) {
    return std::make_unique<XdgAutostart>(
        QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/autostart", executable);
}

// The settings portal's accent (GNOME 47+, KDE) is plan step L3's later part.
QColor Platform::systemAccent() { return {}; }

// Only the AppImage updates itself: it is one file, and the AppImage runtime
// names it in $APPIMAGE.
std::optional<Platform::UpdateTarget> Platform::updateTarget() {
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    if (appImage.isEmpty())
        return std::nullopt;
    return UpdateTarget{"-x86_64.AppImage", appImage};
}

std::unique_ptr<ScreenSource> Platform::screenSource() { return std::make_unique<ScreenCast>(); }

void Platform::watchSessionEnd(QObject *parent, std::function<void()> ended) {
    if (signalPipe[0] < 0 && ::socketpair(AF_UNIX, SOCK_STREAM, 0, signalPipe) != 0)
        return;
    auto *notifier = new QSocketNotifier(signalPipe[1], QSocketNotifier::Read, parent);
    QObject::connect(notifier, &QSocketNotifier::activated, parent, [ended = std::move(ended), done = false]() mutable {
        char byte;
        if (::read(signalPipe[1], &byte, 1) > 0 && !done) {
            done = true;
            ended();
        }
    });
    struct sigaction action {};
    action.sa_handler = [](int) {
        const char byte = 1;
        [[maybe_unused]] const ssize_t written = ::write(signalPipe[0], &byte, 1);
    };
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART;
    sigaction(SIGTERM, &action, nullptr);
    sigaction(SIGINT, &action, nullptr);
}
