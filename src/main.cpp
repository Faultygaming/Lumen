// lumen — arrange your PC's RGB lights on a canvas and play effects across
// them, through OpenRGB.

#include <QCoreApplication>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeySequence>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTimer>
#include <cstdio>
#include <utility>

#include "backend.h"
#include "effects.h"
#include "fakeopenrgb.h"
#include "instance.h"
#include "paintitems.h"
#include "platform.h"
#include "theme.h"
#include "translator.h"
#include "updater.h"
#include "windowhost.h"

namespace {

const char *Version = LUMEN_VERSION;

const char *Usage = "Usage: lumen [--background] [--demo]\n"
                    "       lumen <command>\n"
                    "\n"
                    "With no command, opens the window, or brings it forward when Lumen is\n"
                    "already running. Closing the window leaves the lights running.\n"
                    "\n"
                    "  --background        start without a window (for starting with the desktop)\n"
                    "  --demo              show made-up devices instead of the real ones\n"
                    "\n"
                    "Commands, for a running Lumen:\n"
                    "  status [--json]     the connection, the devices and the effect\n"
                    "  effects             list the effects\n"
                    "  effect <name>       play an effect\n"
                    "  brightness <0-100>  set the brightness\n"
                    "  profiles            list the saved profiles\n"
                    "  profile <name>      switch to a saved profile\n"
                    "  on | off | toggle   turn the lights on or off\n"
                    "  quit                hand the lights back to the devices and stop\n"
                    "\n"
                    "  update              check for a new release now, and install it (the AppImage)\n";

void print(const QString &text, FILE *stream = stdout) {
    std::fputs(qPrintable(text), stream);
    std::fflush(stream);
}

// The AppImage being run, which an update replaces; empty for any other build.
QString appImagePath() { return qEnvironmentVariable("APPIMAGE"); }

Updater::Options updaterOptions(const Platform::UpdateTarget &target) {
    Updater::Options options;
    options.assetSuffix = target.assetSuffix;
    options.target = target.replace;
    options.version = Version;
    // Another releases page, to try an update against a local server.
    if (const QString url = qEnvironmentVariable("LUMEN_UPDATE_URL"); !url.isEmpty())
        options.releases = QUrl(url);
    return options;
}

// `lumen update`: one check and install, without the window or OpenRGB.
int runUpdate() {
    const std::optional<Platform::UpdateTarget> target = Platform::updateTarget();
    if (!target) {
        print("lumen update: this Lumen doesn't update itself. Update it the way you installed it.\n", stderr);
        return 1;
    }
    Updater updater(updaterOptions(*target));
    QObject::connect(&updater, &Updater::finished, QCoreApplication::instance(), &QCoreApplication::quit);
    QTimer::singleShot(0, &updater, &Updater::check);
    QCoreApplication::exec();
    switch (updater.state()) {
    case Updater::State::Ready:
        print(QString("Lumen %1 is installed. Lumen runs it from its next start.\n").arg(updater.newVersion()));
        return 0;
    case Updater::State::UpToDate:
        print(QString("Lumen %1 is the newest release.\n").arg(Version));
        return 0;
    case Updater::State::Available:
        if (!updater.installs()) {
            print(QString("Lumen %1 is out. Download it from %2\n")
                      .arg(updater.newVersion(), updater.releasePage().toString()));
            return 0;
        }
        print(QString("Lumen %1 is out, but %2 can't be replaced%3. Download it from %4\n")
                  .arg(updater.newVersion(), updater.target(),
                       updater.error().isEmpty() ? QString() : " (" + updater.error() + ")",
                       updater.releasePage().toString()),
              stderr);
        return 1;
    default:
        print(QString("lumen update: %1\n").arg(updater.error()), stderr);
        return 1;
    }
}

// The command line talks to the running Lumen; it needs no display.
int runCommand(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    const QString command = args.value(1);
    if (command == "--help" || command == "-h" || command == "help") {
        print(Usage);
        return 0;
    }
    if (command == "--version") {
        print(QString("lumen %1\n").arg(Version));
        return 0;
    }
    if (command == "update")
        return runUpdate();
    if (command == "effects") {
        for (const QString &id : Effects::ids())
            print(id + "\n");
        return 0;
    }

    QJsonObject request{{"cmd", command}};
    if (command == "effect" || command == "brightness" || command == "profile") {
        if (args.size() < 3) {
            print(QString("lumen %1: needs a value. See lumen --help.\n").arg(command), stderr);
            return 1;
        }
        // A profile name may have spaces, quoted or not.
        request.insert("value", command == "profile" ? args.mid(2).join(' ') : args[2]);
    }
    if (command == "profiles")
        request.insert("cmd", "status");
    QJsonObject reply;
    if (!Instance::send(request, &reply)) {
        print("Lumen isn't running. Start it with: lumen --background\n", stderr);
        return 1;
    }
    if (!reply.value("ok").toBool()) {
        print(reply.value("error").toString("lumen: that didn't work") + "\n", stderr);
        return 1;
    }
    if (command == "profiles") {
        const QJsonObject status = reply.value("status").toObject();
        for (const QJsonValue &name : status.value("profiles").toArray())
            print(name.toString() + (name.toString() == status.value("profile").toString() ? "  (active)\n" : "\n"));
        return 0;
    }
    if (command == "status") {
        if (args.contains("--json")) {
            print(QJsonDocument(reply.value("status").toObject()).toJson(QJsonDocument::Indented));
            return 0;
        }
        const QJsonObject status = reply.value("status").toObject();
        print(QString("OpenRGB: %1\nProfile: %5\nEffect: %2, brightness %3%, lights %4\n")
                  .arg(status.value("status").toString(), status.value("effect").toString())
                  .arg(status.value("brightness").toInt())
                  .arg(status.value("lightsOn").toBool() ? "on" : "off", status.value("profile").toString()));
        for (const QJsonValue &device : status.value("devices").toArray()) {
            const QJsonObject d = device.toObject();
            print(QString("  %1 (%2, %3 LEDs)%4\n")
                      .arg(d.value("name").toString(), d.value("type").toString())
                      .arg(d.value("leds").toInt())
                      .arg(d.value("enabled").toBool() ? "" : ", left alone"));
        }
    }
    return 0;
}

QVector<QColor> palette(const Theme &theme) {
    QVector<QColor> colors;
    const QVariantMap all = theme.colors();
    for (const char *key : {"accent", "magenta", "cyan", "blue"}) {
        const QColor c = all.value(key).value<QColor>();
        if (c.isValid() && !colors.contains(c))
            colors << c;
    }
    return colors;
}

int runApp(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("lumen");
    app.setApplicationVersion(Version);
    // Matches the window to lumen.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("lumen");
    app.setWindowIcon(QIcon::fromTheme("lumen", QIcon(":/lumen.svg")));
    // The lights keep running with the window closed.
    app.setQuitOnLastWindowClosed(false);
    QQuickStyle::setStyle("Material");
    registerQmlTypes();

    const QStringList args = app.arguments();
    const bool look = qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT");
    const bool demo = args.contains("--demo");
    const bool background = args.contains("--background");

    // A look run or a demo is its own throwaway Lumen: it never finds the
    // real one, saves nothing, and never reaches the real hardware.
    const bool isolated = look || demo;
    if (!isolated && Instance::send({{"cmd", background ? "ping" : "show"}}, nullptr))
        return 0;

    Translator translator;
    app.installTranslator(&translator);
    Theme theme;
    // A look run can stand in for the desktop's light or dark and accent,
    // to see the window both ways without changing the desktop.
    if (look && qEnvironmentVariableIsSet("LUMEN_LOOK_SCHEME")) {
        Theme::SystemLook system = theme.systemLook();
        system.light = qEnvironmentVariable("LUMEN_LOOK_SCHEME") == "light";
        system.accent = QColor(qEnvironmentVariable("LUMEN_LOOK_ACCENT"));
        system.radius = 4;
        theme.setSystemLook(system);
    }

    FakeOpenRgbServer fake;
    if (demo) {
        fake.setDevices(FakeOpenRgbServer::demoDevices());
        fake.listen();
    }

    Backend::Options options;
    options.demo = demo;
    if (demo) {
        options.port = fake.port();
    } else if (look) {
        // Nothing listens on port 1, so a look run shows the window as it is
        // when OpenRGB isn't running.
        options.port = 1;
    } else {
        options.configPath =
            QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/lumen.json";
        // In an AppImage, the program runs from a folder mounted for this
        // run only; starting with the desktop needs the AppImage itself.
        const QString appImage = appImagePath();
        options.autostart = Platform::autostart(appImage.isEmpty() ? QCoreApplication::applicationFilePath() : appImage);
        // An entry whose program is gone (an AppImage's mount folder from an
        // earlier version, or a moved file) gets this program's path. One
        // that still works is left alone: it may be another install's.
        if (options.autostart->enabled() && options.autostart->stale())
            options.autostart->setEnabled(true);
        options.openrgb = Platform::openRgbProgram();
        if (const std::optional<Platform::UpdateTarget> target = Platform::updateTarget())
            options.updater = std::make_shared<Updater>(updaterOptions(*target));
    }
    Backend backend(options);
    backend.setPalette(palette(theme));
    QObject::connect(&theme, &Theme::changed, &backend, [&] { backend.setPalette(palette(theme)); });
    QObject::connect(&translator, &Translator::changed, &backend, &Backend::retranslate);

    WindowHost host(&backend, &theme, &translator);
    QObject::connect(&backend, &Backend::quitRequested, &app, &QCoreApplication::quit, Qt::QueuedConnection);
    bool restart = false;
    QObject::connect(&backend, &Backend::restartRequested, &app, [&] {
        restart = true;
        QCoreApplication::quit();
    }, Qt::QueuedConnection);
    // Quitting, and the session ending, hand the devices back and save the
    // layout, once. The session's end can come before or instead of a quit:
    // Windows stops the process right after telling it.
    bool shutDown = false;
    const auto shutdownOnce = [&] {
        if (!std::exchange(shutDown, true))
            backend.shutdown();
    };
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &backend, shutdownOnce);
    Platform::watchSessionEnd(&app, [&] {
        shutdownOnce();
        QCoreApplication::quit();
    });

    Instance instance([&](const QJsonObject &request) -> QJsonObject {
        const QString cmd = request.value("cmd").toString();
        const QString value = request.value("value").toString();
        if (cmd == "ping")
            return {{"ok", true}};
        if (cmd == "show") {
            host.show();
            return {{"ok", true}};
        }
        if (cmd == "quit") {
            QTimer::singleShot(0, &app, &QCoreApplication::quit);
            return {{"ok", true}};
        }
        if (cmd == "status")
            return {{"ok", true}, {"status", backend.statusJson()}};
        if (cmd == "effect") {
            if (!Effects::exists(value))
                return {{"ok", false}, {"error", QString("lumen: no effect called %1. See lumen effects.").arg(value)}};
            backend.selectEffect(value);
            return {{"ok", true}};
        }
        if (cmd == "profile") {
            if (!backend.switchProfile(value))
                return {{"ok", false}, {"error", QString("lumen: no profile called %1. See lumen profiles.").arg(value)}};
            return {{"ok", true}};
        }
        if (cmd == "brightness") {
            bool ok = false;
            const int percent = value.toInt(&ok);
            if (!ok || percent < 0 || percent > 100)
                return {{"ok", false}, {"error", "lumen: brightness is a number from 0 to 100"}};
            backend.setBrightness(percent);
            return {{"ok", true}};
        }
        if (cmd == "on" || cmd == "off" || cmd == "toggle") {
            backend.setLightsOn(cmd == "toggle" ? !backend.lightsOn() : cmd == "on");
            return {{"ok", true}};
        }
        return {{"ok", false}, {"error", QString("lumen: unknown command %1. See lumen --help.").arg(cmd)}};
    });
    if (!isolated)
        instance.listen();

    if (!background || look)
        host.show();
    if ((!background || look) && !host.window())
        return 1;

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        QQuickWindow *window = host.window();
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&host, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : host.window()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&host, shot] {
            if (QQuickWindow *window = host.window())
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    const int code = app.exec();
    // The devices are handed back by now; the new Lumen takes them again.
    if (restart && !appImagePath().isEmpty()) {
        instance.close();
        // Nothing may point into this run's mounted folder, which goes away
        // as this process ends; the new AppImage sets its own.
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        const QString mount = env.value("APPDIR");
        for (const QString &key : env.keys()) {
            if (key == "APPDIR" || key == "APPIMAGE" || key == "ARGV0" || key == "OWD") {
                env.remove(key);
            } else if (!mount.isEmpty() && env.value(key).contains(mount)) {
                // A list such as PATH keeps its other entries.
                QStringList parts = env.value(key).split(':');
                parts.removeIf([&](const QString &part) { return part.contains(mount); });
                if (parts.isEmpty())
                    env.remove(key);
                else
                    env.insert(key, parts.join(':'));
            }
        }
        QProcess next;
        next.setProgram(appImagePath());
        next.setProcessEnvironment(env);
        if (!next.startDetached())
            qWarning("lumen: couldn't start the updated Lumen");
    }
    return code;
}

} // namespace

int main(int argc, char *argv[]) {
    static const QStringList commands = {"status", "effects", "effect", "brightness", "profiles", "profile", "on", "off",
                                         "toggle", "quit",    "update", "help",       "--help", "-h",      "--version"};
    if (argc > 1 && commands.contains(QString::fromLocal8Bit(argv[1])))
        return runCommand(argc, argv);
    return runApp(argc, argv);
}
