#pragma once

#include <QColor>
#include <QSettings>
#include <QString>
#include <functional>
#include <memory>
#include <optional>

class QObject;
class ScreenSource;

// "Start with the desktop": an entry the desktop reads at login, which runs
// `<executable> --background`.
class Autostart {
public:
    virtual ~Autostart() = default;
    virtual bool enabled() const = 0;
    // False when the entry couldn't be written or removed.
    virtual bool setEnabled(bool on) = 0;
    // True when the entry runs a program that no longer exists (an AppImage's
    // mount folder from an earlier version, or a file since moved).
    virtual bool stale() const { return false; }
};

// The XDG autostart file in a directory (normally ~/.config/autostart),
// which GNOME, KDE, XFCE and Omarchy (through uwsm) read.
class XdgAutostart : public Autostart {
public:
    XdgAutostart(const QString &directory, const QString &executable);
    bool enabled() const override;
    bool setEnabled(bool on) override;
    bool stale() const override;
    QString path() const { return m_directory + "/lumen.desktop"; }

private:
    QString m_directory;
    QString m_executable;
};

// The value "Lumen" under Windows' per-user Run key. Tests point it at an
// INI file instead of the registry.
class RunKeyAutostart : public Autostart {
public:
    static constexpr const char *RunKey = "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run";

    RunKeyAutostart(const QString &settingsPath, QSettings::Format format, const QString &executable);
    bool enabled() const override;
    bool setEnabled(bool on) override;
    // What the value holds: the quoted executable and --background.
    QString command() const;

private:
    QString m_settingsPath;
    QSettings::Format m_format;
    QString m_executable;
};

// The pieces of Lumen that differ between operating systems. Each OS has its
// own platform_<os>.cpp, so the rest of the code has no #ifdefs.
namespace Platform {

// Where the running Lumen listens for a second launch and the command line:
// a socket in the runtime directory on Linux, a per-user named pipe on Windows.
QString instanceName();

// The OpenRGB to start when nothing listens on its port, or empty to only
// ever connect. Windows never starts it: RAM and mainboard lighting need it
// running as administrator, which would mean a UAC prompt on every start.
QString openRgbProgram();

// This desktop's start-at-login entry for the given executable.
std::unique_ptr<Autostart> autostart(const QString &executable);

// The desktop's accent color, or an invalid color where it has none (Lumen
// then keeps its yellow).
QColor systemAccent();

// Where Screen glow's pictures come from, or null where Lumen can't capture
// the screen.
std::unique_ptr<ScreenSource> screenSource();

// How this build of Lumen hears of new versions: the end of its release
// file's name (after "Lumen-<version>"), and the file an update replaces, or
// none where Lumen only says a new version is out. Nothing where Lumen
// doesn't update itself (a distro package, a build from source): the way it
// was installed updates it.
struct UpdateTarget {
    QString assetSuffix;
    QString replace;
};
std::optional<UpdateTarget> updateTarget();

// Calls ended once when the session ends: SIGTERM or SIGINT on Linux,
// logoff or shutdown on Windows. On Windows the process is stopped as soon as
// ended returns, so it must finish its work before returning. Watching stops
// when parent is destroyed.
void watchSessionEnd(QObject *parent, std::function<void()> ended);

} // namespace Platform
