// The parts of Lumen under the window: the OpenRGB protocol and client,
// the connection, the effects, the layout, and the backend, all against a
// fake OpenRGB server, never real hardware.

#include <QFile>
#include <QLocalSocket>
#include <QScopeGuard>
#include <QSettings>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest>
#include <cmath>

#include "screenfeed.h"
#include "fakescreen.h"
#include "fakehttp.h"
#include "backend.h"
#include "devicemodel.h"
#include "connection.h"
#include "effects.h"
#include "fakeopenrgb.h"
#include "instance.h"
#include "layout.h"
#include "openrgbclient.h"
#include "openrgbprotocol.h"
#include "platform.h"
#include "updater.h"

#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <csignal>
#include <unistd.h>
#endif

using namespace OpenRgb;

namespace {

void writeFile(const QString &path, const QByteArray &data) {
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
}

QByteArray readFile(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QByteArray sumsFor(const QString &version, const QByteArray &image) {
    return QCryptographicHash::hash(image, QCryptographicHash::Sha256).toHex() + "  Lumen-" + version.toUtf8()
           + "-x86_64.AppImage\n";
}

Updater::Options updaterOptions(const QString &base, const QString &appImage, const QString &version) {
    Updater::Options options;
    options.releases = QUrl(base + "/r");
    options.target = appImage;
    options.version = version;
    options.firstDelayMs = 60 * 60 * 1000; // never during a test
    return options;
}

void runCheck(Updater &updater) {
    QSignalSpy finished(&updater, &Updater::finished);
    updater.check();
    QVERIFY(finished.wait(10000));
}

// Writes the protocol's little-endian fields by hand, apart from Lumen's own
// encoder, so the decoder is checked against the format and not against
// itself.
struct Bytes {
    QByteArray data;
    Bytes &u16(quint16 v) {
        char b[2];
        qToLittleEndian(v, b);
        data.append(b, 2);
        return *this;
    }
    Bytes &u32(quint32 v) {
        char b[4];
        qToLittleEndian(v, b);
        data.append(b, 4);
        return *this;
    }
    Bytes &str(const char *s) {
        u16(quint16(qstrlen(s) + 1));
        data.append(s, int(qstrlen(s)));
        data.append('\0');
        return *this;
    }
};

quint16 freePort() {
    QTcpServer server;
    server.listen(QHostAddress::LocalHost, 0);
    return server.serverPort();
}

// The fake screen source the last backend made, for tests that drive it.
FakeScreenSource *lastScreen = nullptr;

Backend::Options options(quint16 port, const QString &config = {}) {
    Backend::Options o;
    o.port = port;
    o.configPath = config;
    // Tests never capture the real screen.
    o.screenSource = [] {
        auto source = std::make_unique<FakeScreenSource>();
        lastScreen = source.get();
        return source;
    };
    return o;
}

} // namespace

class CoreTests : public QObject {
    Q_OBJECT

private slots:
    // --- Protocol ------------------------------------------------------

    void decodesAControllerByHand() {
        // One linear zone of two LEDs and one mode, as protocol 4 sends it.
        Bytes body;
        body.u32(Gpu).str("Card").str("Maker").str("A card").str("1.0").str("SN1").str("PCI");
        body.u16(1).u32(0); // one mode, the active one is 0
        body.str("Direct").u32(0x18).u32(0x20).u32(0).u32(0).u32(0).u32(0).u32(0).u32(0).u32(0).u32(0).u32(0).u32(1).u16(0);
        body.u16(1); // one zone
        body.str("Bar").u32(ZoneLinear).u32(2).u32(2).u32(2).u16(0);
        body.u16(1).str("Bar part").u32(ZoneLinear).u32(0).u32(2); // its one segment (protocol 4)
        body.u16(2).str("LED 1").u32(0).str("LED 2").u32(1);
        body.u16(2).u32(0x0000FF).u32(0x00FF00);
        Bytes payload;
        payload.u32(quint32(body.data.size() + 4));
        payload.data += body.data;

        Device device;
        QVERIFY(parseDevice(payload.data, 4, &device));
        QCOMPARE(device.type, qint32(Gpu));
        QCOMPARE(device.name, QString("Card"));
        QCOMPARE(device.serial, QString("SN1"));
        QCOMPARE(device.modes.size(), 1);
        QCOMPARE(device.modes[0].name, QString("Direct"));
        QCOMPARE(device.modes[0].colorMode, 1u);
        QCOMPARE(device.directMode(), 0);
        QCOMPARE(device.zones.size(), 1);
        QCOMPARE(device.zones[0].ledsCount, 2u);
        QCOMPARE(device.zones[0].segments.size(), 1);
        QCOMPARE(device.leds, QStringList({"LED 1", "LED 2"}));
        QCOMPARE(red(device.colors[0]), 255);
        QCOMPARE(green(device.colors[1]), 255);

        // A blob cut short is refused, not read past its end.
        Device cut;
        QVERIFY(!parseDevice(payload.data.left(payload.data.size() - 3), 4, &cut));
    }

    void devicesSurviveARoundTripAtEveryVersion() {
        for (quint32 version = 0; version <= 5; ++version) {
            for (const Device &device : FakeOpenRgbServer::demoDevices()) {
                Device back;
                QVERIFY2(parseDevice(encodeDevice(device, version), version, &back),
                         qPrintable(QString("%1 at version %2").arg(device.name).arg(version)));
                QCOMPARE(back.name, device.name);
                QCOMPARE(back.zones.size(), device.zones.size());
                QCOMPARE(back.leds.size(), device.leds.size());
                QCOMPARE(back.modes.size(), device.modes.size());
                for (int z = 0; z < device.zones.size(); ++z) {
                    QCOMPARE(back.zones[z].matrix, device.zones[z].matrix);
                    QCOMPARE(back.zones[z].ledsMax, device.zones[z].ledsMax);
                }
                if (version >= 1)
                    QCOMPARE(back.vendor, device.vendor);
            }
        }
    }

    void profilesSwitchTheWholeSetup() {
        FakeOpenRgbServer fake;
        fake.setDevices(FakeOpenRgbServer::demoDevices());
        QVERIFY(fake.listen());
        QTemporaryDir dir;
        const QString config = dir.filePath("lumen.json");
        Backend backend(options(fake.port(), config));
        QTRY_COMPARE(backend.status(), QString("connected"));
        auto header = [&] { return fake.devices()[0].zones[1].ledsCount; };
        const QString board = "ROG Mainboard#1";

        QCOMPARE(backend.profiles(), QStringList{"Default"});
        const QString strip = backend.addComponent(board, "Addressable 1", "strip");
        QTRY_COMPARE(header(), 20u);
        backend.selectEffect("fire");
        backend.setBrightness(40);
        backend.setQuitMode(board, "off");
        const int pieces = backend.pieceCount();

        QVERIFY(backend.saveProfileAs("  Party "));
        QCOMPARE(backend.profile(), QString("Party"));
        QCOMPARE(backend.profiles(), QStringList({"Default", "Party"}));
        backend.removeComponent(strip);
        QTRY_COMPARE(header(), 0u);
        backend.selectEffect("aurora");
        backend.setBrightness(80);
        backend.setDeviceEnabled("Radeon Graphics Card#1", false);

        QVERIFY(backend.switchProfile("Default"));
        QCOMPARE(backend.effect(), QString("fire"));
        QCOMPARE(backend.brightness(), 40);
        QCOMPARE(backend.pieceCount(), pieces);
        QTRY_COMPARE(header(), 20u);
        QVERIFY(!backend.canUndo());
        QVERIFY(backend.selected().isEmpty());

        // Back and forth: the header is resized again each time.
        QVERIFY(backend.switchProfile("Party"));
        QCOMPARE(backend.effect(), QString("aurora"));
        QTRY_COMPARE(header(), 0u);
        // A fresh device list must not give the emptied header a strip.
        fake.setDevices(fake.devices());
        QTest::qWait(300);
        QCOMPARE(backend.pieceCount(), pieces - 1);
        QVERIFY(backend.switchProfile("Default"));
        QTRY_COMPARE(header(), 20u);

        // The quit choice belongs to the device, not to a profile.
        for (const QVariant &device : backend.devices()) {
            const QVariantMap map = device.toMap();
            if (map.value("key") == board)
                QCOMPARE(map.value("quitMode").toString(), QString("off"));
            if (map.value("key") == "Radeon Graphics Card#1")
                QVERIFY(map.value("enabled").toBool());
        }
        QVERIFY(!backend.switchProfile("Nope"));

        Backend again(options(fake.port(), config));
        QTRY_COMPARE(again.status(), QString("connected"));
        QCOMPARE(again.profiles(), QStringList({"Default", "Party"}));
        QCOMPARE(again.profile(), QString("Default"));
        QCOMPARE(again.effect(), QString("fire"));
        QVERIFY(again.switchProfile("Party"));
        QCOMPARE(again.brightness(), 80);
    }

    void profileNamesStayUsable() {
        FakeOpenRgbServer fake;
        fake.setDevices(FakeOpenRgbServer::demoDevices());
        QVERIFY(fake.listen());
        Backend backend(options(fake.port()));
        QTRY_COMPARE(backend.status(), QString("connected"));
        QVERIFY(!backend.saveProfileAs("   "));
        QVERIFY(!backend.saveProfileAs("Default"));
        QVERIFY(!backend.deleteProfile("Default"));
        QVERIFY(backend.saveProfileAs("Movie"));
        backend.selectEffect("screen");
        QVERIFY(backend.renameProfile("Film"));
        QCOMPARE(backend.profiles(), QStringList({"Default", "Film"}));
        QVERIFY(!backend.renameProfile("Default"));
        // Deleting the active profile moves to another one.
        QVERIFY(backend.deleteProfile("Film"));
        QCOMPARE(backend.profile(), QString("Default"));
        QVERIFY(backend.effect() != "screen");
        QCOMPARE(backend.profiles(), QStringList{"Default"});
    }

    void aDeviceFoundTwiceIsListedOnce() {
        auto device = [](const QString &name, const QString &location) {
            OpenRgb::Device d;
            d.name = name;
            d.location = location;
            return d;
        };
        QVector<OpenRgb::Device> devices{
            device("G502", "HID: /dev/hidraw4 (Receiver) \nWireless Index: 255"),
            device("G502", "HID: /dev/hidraw4"),
            device("ENE DRAM", "I2C: /dev/i2c-1, address 0x71"),
            device("ENE DRAM", "I2C: /dev/i2c-1, address 0x73"),
            device("Strip", ""),
            device("Strip", ""),
        };
        OpenRgb::hideDuplicates(devices);
        QStringList names;
        for (const auto &d : devices)
            names << d.name;
        QCOMPARE(names, QStringList({"", "G502", "ENE DRAM", "ENE DRAM", "Strip", "Strip"}));
    }

    void packetsCarryTheirHeader() {
        const QByteArray bytes = packet(3, UpdateLeds, encodeUpdateLeds({color(1, 2, 3), color(4, 5, 6)}));
        Header header;
        QVERIFY(readHeader(bytes, &header));
        QCOMPARE(header.device, 3u);
        QCOMPARE(header.id, quint32(UpdateLeds));
        QCOMPARE(int(header.size), bytes.size() - HeaderSize);
        QVector<quint32> colors;
        QVERIFY(parseUpdateLeds(bytes.mid(HeaderSize), &colors));
        QCOMPARE(colors, QVector<quint32>({color(1, 2, 3), color(4, 5, 6)}));

        QByteArray wrong = bytes;
        wrong[0] = 'X';
        QVERIFY(!readHeader(wrong, &header));
    }

    // --- Client --------------------------------------------------------

    void clientListsTheDevices() {
        FakeOpenRgbServer fake;
        fake.setDevices(FakeOpenRgbServer::demoDevices());
        QVERIFY(fake.listen());
        OpenRgbClient client;
        client.connectToServer("127.0.0.1", fake.port());
        QTRY_COMPARE(client.state(), OpenRgbClient::Connected);
        QCOMPARE(client.protocol(), ClientProtocol);
        QCOMPARE(fake.clientName(), QString("Lumen"));
        QCOMPARE(client.devices().size(), fake.devices().size());
        for (int i = 0; i < client.devices().size(); ++i) {
            QCOMPARE(client.devices()[i].name, fake.devices()[i].name);
            QCOMPARE(client.devices()[i].ledCount(), fake.devices()[i].ledCount());
        }

        // A rescan on the server reaches the client.
        fake.setDevices(FakeOpenRgbServer::demoDevices().mid(0, 2));
        QTRY_COMPARE(client.devices().size(), 2);
    }

    void clientResizesAZoneAndSendsColors() {
        FakeOpenRgbServer fake;
        fake.setDevices(FakeOpenRgbServer::demoDevices());
        QVERIFY(fake.listen());
        OpenRgbClient client;
        client.connectToServer("127.0.0.1", fake.port());
        QTRY_COMPARE(client.state(), OpenRgbClient::Connected);

        // The mainboard's first addressable header takes 16 LEDs, and the
        // client lists the device again to see it.
        QSignalSpy resized(&fake, &FakeOpenRgbServer::zoneResized);
        client.resizeZone(0, 1, 16);
        QTRY_COMPARE(resized.count(), 1);
        QTRY_COMPARE(client.devices()[0].zones[1].ledsCount, 16u);
        QCOMPARE(client.devices()[0].ledCount(), fake.devices()[0].ledCount());

        QSignalSpy updated(&fake, &FakeOpenRgbServer::ledsUpdated);
        client.setCustomMode(1);
        client.updateLeds(1, QVector<quint32>(client.devices()[1].ledCount(), color(9, 8, 7)));
        QTRY_COMPARE(updated.count(), 1);
        QCOMPARE(fake.devices()[1].activeMode, fake.devices()[1].directMode());
        QCOMPARE(fake.devices()[1].colors.constFirst(), color(9, 8, 7));

        // The wrong number of colors is never sent.
        client.updateLeds(1, {color(1, 1, 1)});
        client.flush(200);
        QTest::qWait(50);
        QCOMPARE(updated.count(), 1);
    }

    void clientNoticesTheServerGoing() {
        FakeOpenRgbServer fake;
        fake.setDevices(FakeOpenRgbServer::demoDevices());
        QVERIFY(fake.listen());
        OpenRgbClient client;
        client.connectToServer("127.0.0.1", fake.port());
        QTRY_COMPARE(client.state(), OpenRgbClient::Connected);
        fake.dropClients();
        QTRY_COMPARE(client.state(), OpenRgbClient::Disconnected);
    }

    // --- Connection ----------------------------------------------------

    void connectionConnects() {
        FakeOpenRgbServer fake;
        fake.setDevices(FakeOpenRgbServer::demoDevices());
        QVERIFY(fake.listen());
        OpenRgbClient client;
        Connection connection(&client, "127.0.0.1", fake.port(), {});
        connection.start();
        QTRY_COMPARE(connection.status(), Connection::Connected);
    }

    void connectionWaitsWhenItMayNotStartOpenRgb() {
        OpenRgbClient client;
        Connection connection(&client, "127.0.0.1", freePort(), {});
        connection.start();
        QTRY_COMPARE(connection.status(), Connection::Offline);
    }

    void connectionSaysOpenRgbIsMissing() {
        OpenRgbClient client;
        Connection connection(&client, "127.0.0.1", freePort(), "/nonexistent/openrgb");
        connection.start();
        QTRY_COMPARE(connection.status(), Connection::Missing);
    }

    void connectionSaysWhyOpenRgbStopped() {
        // An "openrgb" that complains and exits without ever listening.
        qputenv("FAKE_TOOL_OUTPUT", "Could not open i2c bus");
        qputenv("FAKE_TOOL_EXIT", "3");
        const auto unset = qScopeGuard([] {
            qunsetenv("FAKE_TOOL_OUTPUT");
            qunsetenv("FAKE_TOOL_EXIT");
        });

        OpenRgbClient client;
        Connection connection(&client, "127.0.0.1", freePort(), FAKE_TOOL);
        connection.start();
        QTRY_COMPARE(connection.status(), Connection::Failed);
        QVERIFY2(connection.detail().contains("Could not open i2c bus"), qPrintable(connection.detail()));
    }

    // --- The platform seam ---------------------------------------------

    void xdgAutostartWritesAndRemovesItsEntry() {
        QTemporaryDir dir;
        XdgAutostart autostart(dir.filePath("autostart"), "/opt/lumen/lumen");
        QVERIFY(!autostart.enabled());
        QVERIFY(autostart.setEnabled(true));
        QVERIFY(autostart.enabled());
        QFile file(autostart.path());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(file.readAll().contains("Exec=/opt/lumen/lumen --background\n"));
        file.close();
        QVERIFY(autostart.setEnabled(false));
        QVERIFY(!autostart.enabled());
        // Turning off what is already off is fine.
        QVERIFY(autostart.setEnabled(false));
    }

    void runKeyAutostartWritesAndRemovesItsValue() {
        QTemporaryDir dir;
        const QString ini = dir.filePath("run.ini");
        RunKeyAutostart autostart(ini, QSettings::IniFormat, "C:/Program Files/Lumen/lumen.exe");
        QVERIFY(!autostart.enabled());
        QVERIFY(autostart.setEnabled(true));
        QVERIFY(autostart.enabled());
        // Quoted, since the path may hold spaces.
        QVERIFY2(autostart.command().startsWith('"') && autostart.command().endsWith("lumen.exe\" --background"),
                 qPrintable(autostart.command()));
        QCOMPARE(QSettings(ini, QSettings::IniFormat).value("Lumen").toString(), autostart.command());
        QVERIFY(autostart.setEnabled(false));
        QVERIFY(!autostart.enabled());
        QVERIFY(!QSettings(ini, QSettings::IniFormat).contains("Lumen"));
    }

    void backendStartsAtLoginThroughItsAutostart() {
        QTemporaryDir dir;
        Backend::Options o = options(freePort());
        o.connectNow = false;
        auto autostart = std::make_shared<XdgAutostart>(dir.path(), "lumen");
        o.autostart = autostart;
        Backend backend(o);
        QSignalSpy changed(&backend, &Backend::startAtLoginChanged);
        QVERIFY(!backend.startAtLogin());
        backend.setStartAtLogin(true);
        QVERIFY(backend.startAtLogin());
        QVERIFY(autostart->enabled());
        backend.setStartAtLogin(false);
        QVERIFY(!autostart->enabled());
        QCOMPARE(changed.count(), 2);
    }

    void backendWithoutAutostartNeverStartsAtLogin() {
        Backend::Options o = options(freePort());
        o.connectNow = false;
        Backend backend(o);
        backend.setStartAtLogin(true);
        QVERIFY(!backend.startAtLogin());
    }

    void deviceModelUpdatesRowsInPlace() {
        DeviceModel model;
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        const auto device = [](const QString &key, int leds) { return QVariantMap{{"key", key}, {"ledCount", leds}}; };
        model.refresh({device("a", 1), device("b", 2)});
        QCOMPARE(reset.count(), 1);
        QCOMPARE(model.rowCount(), 2);
        const int role = model.roleNames().key("modelData");
        QCOMPARE(model.data(model.index(1), role).toMap().value("ledCount").toInt(), 2);

        // The same devices: only the changed row, no reset.
        model.refresh({device("a", 1), device("b", 7)});
        QCOMPARE(reset.count(), 1);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(changed.first().at(0).toModelIndex().row(), 1);
        QCOMPARE(model.data(model.index(1), role).toMap().value("ledCount").toInt(), 7);
        model.refresh({device("a", 1), device("b", 7)});
        QCOMPARE(changed.count(), 1);

        // A device that comes or goes resets the list.
        model.refresh({device("a", 1)});
        QCOMPARE(reset.count(), 2);
        QCOMPARE(model.rowCount(), 1);
    }

    void instanceNameIsPerUser() {
        const QString name = Platform::instanceName();
        QCOMPARE(Platform::instanceName(), name);
#ifdef Q_OS_WIN
        // A pipe name, carrying the user's SID.
        QVERIFY2(name.startsWith("lumen-S-1-5-") && !name.contains('\\'), qPrintable(name));
#else
        QVERIFY2(name.endsWith(QString("/lumen-%1.sock").arg(getuid())), qPrintable(name));
#endif
    }

    void instanceAnswersOnItsName() {
        // Beside the real name, so a Lumen running on this machine is left alone.
        const QString name = Platform::instanceName() + QString("-test-%1").arg(QCoreApplication::applicationPid());
        Instance instance([](const QJsonObject &request) {
            return QJsonObject{{"ok", true}, {"cmd", request.value("cmd")}};
        });
        QVERIFY(instance.listen(name));
        QLocalSocket socket;
        socket.connectToServer(name);
        QTRY_COMPARE(socket.state(), QLocalSocket::ConnectedState);
        socket.write("{\"cmd\":\"ping\"}\n");
        QTRY_VERIFY(socket.canReadLine());
        const QJsonObject reply = QJsonDocument::fromJson(socket.readLine()).object();
        QVERIFY(reply.value("ok").toBool());
        QCOMPARE(reply.value("cmd").toString(), QString("ping"));
    }

    void sessionEndCallsBackOnce() {
        QObject owner;
        int calls = 0;
        Platform::watchSessionEnd(&owner, [&] { ++calls; });
#ifdef Q_OS_WIN
        // What Windows sends every top-level window at logoff and shutdown.
        HWND window = nullptr;
        EnumThreadWindows(
            GetCurrentThreadId(),
            [](HWND w, LPARAM found) -> BOOL {
                wchar_t name[64];
                if (GetClassNameW(w, name, 64) > 0 && wcscmp(name, L"LumenSessionEnd") == 0) {
                    *reinterpret_cast<HWND *>(found) = w;
                    return FALSE;
                }
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&window));
        QVERIFY(window);
        QCOMPARE(SendMessageW(window, WM_QUERYENDSESSION, 0, 0), LRESULT(TRUE));
        // The session goes on after all: nothing to do.
        SendMessageW(window, WM_ENDSESSION, FALSE, 0);
        QCOMPARE(calls, 0);
        // The callback runs before the message returns; Windows may stop the
        // process right after.
        SendMessageW(window, WM_ENDSESSION, TRUE, 0);
        QCOMPARE(calls, 1);
        SendMessageW(window, WM_ENDSESSION, TRUE, 0);
        QCOMPARE(calls, 1);
#else
        ::raise(SIGTERM);
        QTRY_COMPARE(calls, 1);
        ::raise(SIGINT);
        QTest::qWait(100);
        QCOMPARE(calls, 1);
#endif
    }

    // --- Effects -------------------------------------------------------

    void effectsStayInRange() {
        const QVector<QColor> palette{QColor("#7aa2f7"), QColor("#bb9af7")};
        for (const QString &id : Effects::ids()) {
            auto effect = Effects::make(id);
            QVERIFY(effect);
            effect->configure(Effects::defaults(id), palette);
            for (float t : {0.f, 1.7f, 63.f}) {
                for (int y = 0; y <= 6; ++y) {
                    for (int x = 0; x <= 9; ++x) {
                        const Rgb c = effect->sample(x / 9.f * Effects::Aspect, y / 6.f, t, quint32(x * 31 + y));
                        for (float v : {c.r, c.g, c.b})
                            QVERIFY2(std::isfinite(v) && v >= 0.f && v <= 1.f, qPrintable(id));
                    }
                }
            }
        }
    }

    void effectSettingsAreCleaned() {
        QVariantMap values = Effects::sanitize("rainbow", {{"speed", 5000}, {"bogus", 1}});
        QCOMPARE(values.value("speed").toInt(), 100);
        QVERIFY(!values.contains("bogus"));
        values = Effects::sanitize("solid", {{"color", "not a color"}});
        QCOMPARE(values.value("color"), Effects::defaults("solid").value("color"));
        values = Effects::sanitize("solid", {{"color", "#FF0000"}});
        QCOMPARE(values.value("color").toString(), QString("#ff0000"));

        auto solid = Effects::make("solid");
        solid->configure(Effects::defaults("solid"), {});
        QVERIFY(!solid->animated());
        QVERIFY(!Effects::exists("nope"));
    }

    // --- Layout --------------------------------------------------------

    // --- Screen glow ---------------------------------------------------

    void screenFramesShrinkToAGrid() {
        // 128 x 72, left half red and right half blue, in both byte orders.
        const int w = 128, h = 72, stride = w * 4 + 16;
        QByteArray bgrx(stride * h, 0), rgbx(stride * h, 0);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const bool left = x < w / 2;
                uchar *b = reinterpret_cast<uchar *>(bgrx.data()) + y * stride + x * 4;
                uchar *r = reinterpret_cast<uchar *>(rgbx.data()) + y * stride + x * 4;
                b[0] = left ? 0 : 255; b[2] = left ? 255 : 0;
                r[0] = left ? 255 : 0; r[2] = left ? 0 : 255;
            }
        }
        for (const auto &[data, order] : {std::pair{bgrx, ScreenGrid::Bgrx}, std::pair{rgbx, ScreenGrid::Rgbx}}) {
            const ScreenGrid grid = ScreenGrid::shrink(reinterpret_cast<const uchar *>(data.constData()), w, h, stride, order);
            QCOMPARE(grid.width, ScreenGrid::Width);
            QCOMPARE(grid.height, ScreenGrid::Height);
            const Rgb left = grid.colors[5 * grid.width + 3], right = grid.colors[5 * grid.width + grid.width - 4];
            QCOMPARE(left.r, 1.f);
            QCOMPARE(left.b, 0.f);
            QCOMPARE(right.r, 0.f);
            QCOMPARE(right.b, 1.f);
        }
        QVERIFY(ScreenGrid::shrink(nullptr, w, h, stride, ScreenGrid::Bgrx).isEmpty());
        QVERIFY(ScreenGrid::shrink(reinterpret_cast<const uchar *>(bgrx.constData()), w, h, w, ScreenGrid::Bgrx).isEmpty());
    }

    void screenGlowCarriesTheScreenOutward() {
        // A 2 x 2 screen: red and green on top, blue and white below.
        ScreenGrid grid;
        grid.width = 2;
        grid.height = 2;
        grid.colors = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 1, 1}};
        ScreenFeed &feed = ScreenFeed::instance();
        feed.clear();
        feed.setSmoothing(0);
        feed.push(grid);
        feed.setFrame(QRectF(0.6, 0.3, 0.4, 0.4)); // x 0.6-1.0, y 0.3-0.7
        auto effect = Effects::make("screen");
        effect->configure(Effects::sanitize("screen", {{"saturation", 0}, {"floor", 0}, {"reach", 10}}), {});
        const auto about = [](const Rgb &c, float r, float g, float b) {
            return std::abs(c.r - r) < 0.05f && std::abs(c.g - g) < 0.05f && std::abs(c.b - b) < 0.05f;
        };
        // Beside the top half of the left edge, far or near: red. Above the
        // right half: green. A corner takes the corner. Inside, the spot.
        QVERIFY(about(effect->sample(0.1f, 0.35f, 0, 0), 1, 0, 0));
        QVERIFY(about(effect->sample(0.55f, 0.35f, 0, 0), 1, 0, 0));
        QVERIFY(about(effect->sample(0.95f, 0.05f, 0, 0), 0, 1, 0));
        QVERIFY(about(effect->sample(1.5f, 0.95f, 0, 0), 1, 1, 1));
        QVERIFY(about(effect->sample(0.62f, 0.68f, 0, 0), 0, 0, 1));
        // The floor lifts black.
        grid.colors = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
        feed.push(grid);
        effect->configure(Effects::sanitize("screen", {{"saturation", 0}, {"floor", 20}}), {});
        QVERIFY(about(effect->sample(0.1f, 0.5f, 0, 0), 0.2f, 0.2f, 0.2f));
        // Nothing captured: the stand-in picture, never black.
        feed.clear();
        QVERIFY(!feed.live());
        const Rgb standIn = effect->sample(0.8f, 0.4f, 0, 0);
        QVERIFY(standIn.r + standIn.g + standIn.b > 0.6f);
    }

    void screenGlowEasesIntoChanges() {
        ScreenGrid black, white;
        black.width = white.width = 1;
        black.height = white.height = 1;
        black.colors = {{0, 0, 0}};
        white.colors = {{1, 1, 1}};
        ScreenFeed &feed = ScreenFeed::instance();
        feed.clear();
        feed.setSmoothing(10000);
        feed.push(black);
        feed.push(white);
        QVERIFY(feed.live()->colors[0].r < 0.1f);
        feed.setSmoothing(0);
        feed.push(white);
        QCOMPARE(feed.live()->colors[0].r, 1.f);
        feed.clear();
    }

    void screenIsCapturedOnlyWhileScreenGlowPlays() {
        QTemporaryDir dir;
        const QString config = dir.filePath("lumen.json");
        {
            Backend backend(options(freePort(), config));
            FakeScreenSource *screen = lastScreen;
            QVERIFY(screen);
            QCOMPARE(backend.screenState(), QString("off"));
            backend.selectEffect("screen");
            QCOMPARE(screen->starts, 1);
            QCOMPARE(screen->lastToken, QString());
            QCOMPARE(backend.screenState(), QString("asking"));

            // A token for next time is kept; frames reach the effect.
            screen->handOutToken("token-1");
            ScreenGrid grid;
            grid.width = grid.height = 1;
            grid.colors = {{0, 1, 0}};
            screen->goLive(grid);
            QCOMPARE(backend.screenState(), QString("live"));
            QVERIFY(ScreenFeed::instance().live());

            // Lights off, or another effect, stops capturing and drops the picture.
            backend.setLightsOn(false);
            QCOMPARE(backend.screenState(), QString("off"));
            QVERIFY(!ScreenFeed::instance().live());
            backend.setLightsOn(true);
            QCOMPARE(screen->starts, 2);
            QCOMPARE(screen->lastToken, QString("token-1"));
            backend.selectEffect("fire");
            QCOMPARE(backend.screenState(), QString("off"));

            // A refusal is reported; choosing again forgets the token.
            backend.selectEffect("screen");
            screen->refuse();
            QCOMPARE(backend.screenState(), QString("refused"));
            QVERIFY(!backend.screenDetail().isEmpty());
            backend.chooseScreen();
            QCOMPARE(screen->lastToken, QString());
            screen->handOutToken("token-2");

            // The frame moves and sizes like a piece, one step to undo.
            const QVariantMap before = backend.screenFrame();
            backend.moveScreen(40, 30);
            backend.resizeScreen(80, 45);
            QCOMPARE(backend.screenFrame().value("x").toDouble(), 40.0);
            QCOMPARE(backend.screenFrame().value("w").toDouble(), 80.0);
            const QRectF frame = ScreenFeed::instance().frame();
            QVERIFY(std::abs(frame.x() - 0.0) < 1e-6 && std::abs(frame.width() - 0.4) < 1e-6);
            backend.undo();
            backend.undo();
            QCOMPARE(backend.screenFrame(), before);
            backend.redo();
            QCOMPARE(backend.screenFrame().value("x").toDouble(), 40.0);
            backend.shutdown();
        }
        // The frame and the token are saved; the next run starts with the token.
        Backend again(options(freePort(), config));
        QCOMPARE(again.screenFrame().value("x").toDouble(), 40.0);
        QCOMPARE(lastScreen->starts, 1);
        QCOMPARE(lastScreen->lastToken, QString("token-2"));
    }

    void piecesLayOutEveryLed() {
        for (const auto shape : {Piece::Strip, Piece::Ring, Piece::Grid, Piece::Dot}) {
            Piece piece;
            piece.leds = 12;
            piece.shape = shape;
            piece.w = 40;
            piece.h = 30;
            const QVector<Layout::LocalLed> leds = Layout::localLeds(piece, nullptr);
            QCOMPARE(leds.size(), 12);
            for (const Layout::LocalLed &led : leds) {
                QVERIFY(std::abs(led.pos.x()) <= piece.w / 2 + 0.01);
                QVERIFY(std::abs(led.pos.y()) <= piece.h / 2 + 0.01);
            }
        }

        // A reversed strip runs the other way.
        Piece strip;
        strip.leds = 3;
        strip.w = 30;
        strip.h = 6;
        const auto forward = Layout::localLeds(strip, nullptr);
        strip.reverse = true;
        const auto backward = Layout::localLeds(strip, nullptr);
        // Where the piece's LED number `index` sits.
        auto where = [](const QVector<Layout::LocalLed> &leds, int index) {
            for (const auto &led : leds) {
                if (led.index == index)
                    return led.pos.x();
            }
            return qQNaN();
        };
        QVERIFY(where(forward, 0) < where(forward, 2));
        QVERIFY(where(backward, 0) > where(backward, 2));
    }

    void turnedPiecesTurnTheirBounds() {
        Piece strip;
        strip.x = 100;
        strip.y = 50;
        strip.w = 60;
        strip.h = 6;
        strip.rotation = 90;
        const QRectF box = Layout::bounds(strip);
        QVERIFY(std::abs(box.width() - 6) < 0.01);
        QVERIFY(std::abs(box.height() - 60) < 0.01);
        QVERIFY(std::abs(box.center().x() - 100) < 0.01);
    }

    void arrangingKeepsPiecesApartAndOnTheCanvas() {
        QVector<Piece> pieces;
        for (int i = 0; i < 9; ++i) {
            Piece p;
            p.w = 20 + i * 12;
            p.h = i % 3 == 0 ? 30 : 6;
            p.rotation = i % 4 == 1 ? 90 : 0;
            pieces << p;
        }
        QVector<Piece *> refs;
        for (Piece &p : pieces)
            refs << &p;
        Layout::arrange(refs);
        for (int i = 0; i < pieces.size(); ++i) {
            const QRectF a = Layout::bounds(pieces[i]);
            QVERIFY(a.left() >= 0 && a.right() <= Layout::CanvasWidth);
            QVERIFY(a.top() >= 0 && a.bottom() <= Layout::CanvasHeight);
            for (int j = i + 1; j < pieces.size(); ++j)
                QVERIFY2(!a.intersects(Layout::bounds(pieces[j])), qPrintable(QString("%1 and %2").arg(i).arg(j)));
        }
    }

    void devicesKeepTheirKeys() {
        QVector<Device> devices(3);
        devices[0].name = "RGB Memory";
        devices[1].name = "RGB Memory";
        devices[2].name = "Card";
        devices[2].serial = " 42 ";
        QCOMPARE(Layout::deviceKeys(devices), QStringList({"RGB Memory#1", "RGB Memory#2", "Card|42"}));
    }

    // --- Backend -------------------------------------------------------

    void backendPutsEveryDeviceOnTheCanvas() {
        FakeOpenRgbServer fake;
        fake.setDevices(FakeOpenRgbServer::demoDevices());
        QVERIFY(fake.listen());
        Backend backend(options(fake.port()));
        QTRY_COMPARE(backend.status(), QString("connected"));
        QCOMPARE(backend.deviceCount(), 6);
        // The fixed zones, one piece each; the empty headers wait for the
        // user to say what's on them.
        QCOMPARE(backend.pieceCount(), 7);
        QCOMPARE(backend.placedCount(), 7);
        // The device list ticks them from the start, not only after an edit.
        QCOMPARE(backend.placedIds().size(), 7);
        QCOMPARE(backend.ledCount(), 6 + 22 + 10 + 10 + 107 + 4);
    }

    void componentsSizeTheirHeader() {
        FakeOpenRgbServer fake;
        fake.setDevices(FakeOpenRgbServer::demoDevices());
        QVERIFY(fake.listen());
        Backend backend(options(fake.port()));
        QTRY_COMPARE(backend.status(), QString("connected"));
        auto header = [&] { return fake.devices()[0].zones[1].ledsCount; };

        const QString fan = backend.addComponent("ROG Mainboard#1", "Addressable 1", "fan");
        QVERIFY(!fan.isEmpty());
        QCOMPARE(backend.selected(), fan);
        QTRY_COMPARE(header(), 8u);
        const QString strip = backend.addComponent("ROG Mainboard#1", "Addressable 1", "strip");
        QTRY_COMPARE(header(), 28u);
        backend.setComponentLeds(fan, 12);
        QTRY_COMPARE(header(), 32u);
        // Never past what the header takes.
        backend.setComponentLeds(strip, 500);
        QTRY_COMPARE(header(), 120u);
        backend.removeComponent(fan);
        QTRY_COMPARE(header(), 108u);
        QCOMPARE(backend.pieceCount(), 8);
    }

    void anEmptiedHeaderStaysEmpty() {
        FakeOpenRgbServer fake;
        fake.setDevices(FakeOpenRgbServer::demoDevices());
        QVERIFY(fake.listen());
        Backend backend(options(fake.port()));
        QTRY_COMPARE(backend.status(), QString("connected"));
        auto header = [&] { return fake.devices()[0].zones[1].ledsCount; };
        const int pieces = backend.pieceCount();

        const QString strip = backend.addComponent("ROG Mainboard#1", "Addressable 1", "strip");
        QTRY_COMPARE(header(), 20u);
        backend.removeComponent(strip);
        QTRY_COMPARE(header(), 0u);
        // A fresh device list must not bring the strip back.
        fake.setDevices(fake.devices());
        QTest::qWait(300);
        QCOMPARE(backend.pieceCount(), pieces);
        QCOMPARE(header(), 0u);
    }

    void aHeaderKeepsUpWithQuickEdits() {
        // An edit before OpenRGB's device list has caught up with the last
        // resize: the list in hand still shows the old size.
        FakeOpenRgbServer fake;
        fake.setDevices(FakeOpenRgbServer::demoDevices());
        QVERIFY(fake.listen());
        Backend backend(options(fake.port()));
        QTRY_COMPARE(backend.status(), QString("connected"));
        auto header = [&] { return fake.devices()[0].zones[1].ledsCount; };
        const int pieces = backend.pieceCount();

        const QString strip = backend.addComponent("ROG Mainboard#1", "Addressable 1", "strip");
        backend.removeComponent(strip);
        // The list that answers the first resize, showing 20 LEDs, must not
        // read as a header set up in OpenRGB and bring a strip back.
        QTest::qWait(300);
        QCOMPARE(backend.pieceCount(), pieces);
        QCOMPARE(header(), 0u);
    }

    void aHeaderGoesBackToAnEarlierSize() {
        FakeOpenRgbServer fake;
        fake.setDevices(FakeOpenRgbServer::demoDevices());
        QVERIFY(fake.listen());
        Backend backend(options(fake.port()));
        QTRY_COMPARE(backend.status(), QString("connected"));
        auto header = [&] { return fake.devices()[0].zones[1].ledsCount; };

        const QString strip = backend.addComponent("ROG Mainboard#1", "Addressable 1", "strip");
        QTRY_COMPARE(header(), 20u);
        QTest::qWait(300);
        backend.removeComponent(strip);
        QTRY_COMPARE(header(), 0u);
        QTest::qWait(300);
        // Undo brings the strip back, so the header is asked for 20 again.
        backend.undo();
        QCOMPARE(backend.piece(strip) != nullptr, true);
        QTRY_COMPARE(header(), 20u);
    }

    void layoutChangesUndo() {
        FakeOpenRgbServer fake;
        fake.setDevices(FakeOpenRgbServer::demoDevices());
        QVERIFY(fake.listen());
        Backend backend(options(fake.port()));
        QTRY_COMPARE(backend.status(), QString("connected"));
        QVERIFY(!backend.canUndo());

        backend.selectNext(1);
        const QString id = backend.selected();
        const QPointF start(backend.piece(id)->x, backend.piece(id)->y);
        // A drag is many moves and one step to undo.
        backend.beginGesture();
        for (int i = 1; i <= 5; ++i)
            backend.movePiece(id, start.x() + i * 4, start.y());
        backend.endGesture();
        QCOMPARE(backend.piece(id)->x, start.x() + 20);
        QVERIFY(backend.canUndo());
        backend.undo();
        QCOMPARE(backend.piece(id)->x, start.x());
        QVERIFY(!backend.canUndo());
        backend.redo();
        QCOMPARE(backend.piece(id)->x, start.x() + 20);

        // Nothing leaves the canvas.
        backend.movePiece(id, -50, 9999);
        QCOMPARE(backend.piece(id)->x, 0.0);
        QCOMPARE(backend.piece(id)->y, Layout::CanvasHeight);
    }

    void theLayoutIsSavedAndRead() {
        QTemporaryDir dir;
        const QString config = dir.filePath("lumen/lumen.json");
        FakeOpenRgbServer fake;
        fake.setDevices(FakeOpenRgbServer::demoDevices());
        QVERIFY(fake.listen());
        QString id;
        {
            Backend backend(options(fake.port(), config));
            QTRY_COMPARE(backend.status(), QString("connected"));
            backend.selectNext(1);
            id = backend.selected();
            backend.movePiece(id, 42, 24);
            backend.setRotation(id, 30);
            backend.selectEffect("fire");
            backend.setParam("speed", 77);
            backend.setBrightness(40);
            backend.shutdown();
        }
        QVERIFY(QFile::exists(config));
        Backend again(options(fake.port(), config));
        QTRY_COMPARE(again.status(), QString("connected"));
        QVERIFY(again.piece(id));
        QCOMPARE(again.piece(id)->x, 42.0);
        QCOMPARE(again.piece(id)->rotation, 30.0);
        QCOMPARE(again.effect(), QString("fire"));
        QCOMPARE(again.effectValues().value("speed").toInt(), 77);
        QCOMPARE(again.brightness(), 40);
        QCOMPARE(again.pieceCount(), 7);
    }

    void lumenTakesTheLightsAndHandsThemBack() {
        FakeOpenRgbServer fake;
        fake.setDevices(FakeOpenRgbServer::demoDevices());
        QVERIFY(fake.listen());
        const int own = fake.devices()[1].activeMode;
        QVERIFY(own != fake.devices()[1].directMode());
        Backend backend(options(fake.port()));
        QTRY_COMPARE(backend.status(), QString("connected"));
        QTRY_COMPARE(fake.devices()[1].activeMode, fake.devices()[1].directMode());

        // The effect plays: the card's LEDs get colors.
        QSignalSpy updated(&fake, &FakeOpenRgbServer::ledsUpdated);
        QTRY_VERIFY(updated.count() > 3);

        // Lights off is black, not the device's own mode.
        backend.setLightsOn(false);
        QTRY_VERIFY(std::all_of(fake.devices()[1].colors.begin(), fake.devices()[1].colors.end(),
                                [](quint32 c) { return c == 0; }));

        // A device Lumen leaves alone gets its own mode back.
        backend.setDeviceEnabled(Layout::deviceKeys(fake.devices())[1], false);
        QTRY_COMPARE(fake.devices()[1].activeMode, own);

        // Quitting hands back the rest.
        const int keyboardOwn = FakeOpenRgbServer::demoDevices()[4].activeMode;
        backend.shutdown();
        QTRY_COMPARE(fake.devices()[4].activeMode, keyboardOwn);
    }

    void quitSettingDecidesWhatEachDeviceShows() {
        FakeOpenRgbServer fake;
        QVector<OpenRgb::Device> devices = FakeOpenRgbServer::demoDevices();
        // Devices 1 and 2 can't say what they showed before: OpenRGB reports Direct.
        devices[1].activeMode = devices[1].directMode();
        devices[2].activeMode = devices[2].directMode();
        fake.setDevices(devices);
        QVERIFY(fake.listen());
        const QStringList keys = Layout::deviceKeys(fake.devices());
        QTemporaryDir dir;
        const QString config = dir.filePath("lumen.json");
        auto modeIndex = [&](int d, const QString &name) {
            for (int m = 0; m < fake.devices()[d].modes.size(); ++m) {
                if (fake.devices()[d].modes[m].name == name)
                    return m;
            }
            return -1;
        };
        {
            Backend backend(options(fake.port(), config));
            QTRY_COMPARE(backend.status(), QString("connected"));
            QSignalSpy updated(&fake, &FakeOpenRgbServer::ledsUpdated);
            QTRY_VERIFY(updated.count() > 3);

            // Each device offers its own modes, without Direct.
            const QVariantMap first = backend.devices().value(1).toMap();
            QVERIFY(first.value("modes").toStringList().contains("Static"));
            QVERIFY(!first.value("modes").toStringList().contains("Direct"));
            QCOMPARE(first.value("restoreMode").toString(), QString());

            backend.setQuitMode(keys[1], "mode:Static");
            backend.setQuitMode(keys[2], "off");
            backend.setQuitMode(keys[3], "keep");
            backend.setQuitMode(keys[4], "nonsense");
            QCOMPARE(backend.devices().value(4).toMap().value("quitMode").toString(), QString());
            backend.shutdown();
        }
        // Picked mode, off (no Off mode here, so black), kept colors, and
        // the remembered mode for the device left on its default.
        QTRY_COMPARE(fake.devices()[1].activeMode, modeIndex(1, "Static"));
        QTRY_VERIFY(std::all_of(fake.devices()[2].colors.begin(), fake.devices()[2].colors.end(),
                                [](quint32 c) { return c == 0; }));
        QCOMPARE(fake.devices()[3].activeMode, fake.devices()[3].directMode());
        QTRY_COMPARE(fake.devices()[4].activeMode, FakeOpenRgbServer::demoDevices()[4].activeMode);

        // The setting is saved with the layout.
        QFile file(config);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QJsonObject saved = QJsonDocument::fromJson(file.readAll()).object().value("devices").toObject();
        QCOMPARE(saved.value(keys[1]).toObject().value("quitMode").toString(), QString("mode:Static"));
        QCOMPARE(saved.value(keys[3]).toObject().value("quitMode").toString(), QString("keep"));
    }
    // --- Updates (the AppImage) ---

    void updaterReadsTheSums() {
        const QByteArray hash(64, 'a');
        const QByteArray sums = hash + "  Lumen-0.4.1-x86_64.AppImage\n" + QByteArray(64, 'b')
                                + "  Lumen-0.4.1-windows-x86_64-setup.exe\n" + QByteArray(64, 'c')
                                + " *Lumen-0.10.0-x86_64.AppImage\n" + "nonsense\n" + QByteArray(63, 'd')
                                + "  Lumen-9.0.0-x86_64.AppImage\n";
        const std::optional<Updater::Release> release = Updater::pick(sums);
        QVERIFY(release);
        QCOMPARE(release->version, QString("0.10.0"));
        QCOMPARE(release->file, QString("Lumen-0.10.0-x86_64.AppImage"));
        QCOMPARE(release->sha256, QByteArray(64, 'c'));
        QVERIFY(!Updater::pick("nothing here\n"));
        // The Windows installer's line, for the Windows build.
        const std::optional<Updater::Release> setup = Updater::pick(sums, "-windows-x86_64-setup.exe");
        QVERIFY(setup);
        QCOMPARE(setup->file, QString("Lumen-0.4.1-windows-x86_64-setup.exe"));
        QCOMPARE(setup->sha256, QByteArray(64, 'b'));
        QVERIFY(Updater::compare("0.10.0", "0.9.9") > 0);
        QVERIFY(Updater::compare("0.4", "0.4.0") == 0);
        QVERIFY(Updater::compare("0.4.0", "0.4.1") < 0);
    }

    void updaterInstallsANewerAppImage() {
        QTemporaryDir dir;
        const QString path = dir.filePath("Lumen-0.4.0-x86_64.AppImage");
        writeFile(path, "old");
        QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadUser
                                        | QFile::WriteUser | QFile::ExeUser);
        const QByteArray image(300 * 1024, 'x');
        FakeHttpServer http;
        // GitHub sends latest/download/... on to the release's own copy.
        http.answer("/r/latest/download/SHA256SUMS", {302, {}, (http.url() + "/r/download/v0.4.1/SHA256SUMS").toUtf8()});
        http.answer("/r/download/v0.4.1/SHA256SUMS", {200, sumsFor("0.4.1", image), {}});
        http.answer("/r/download/v0.4.1/Lumen-0.4.1-x86_64.AppImage", {200, image, {}});

        Updater updater(updaterOptions(http.url(), path, "0.4.0"));
        runCheck(updater);
        QCOMPARE(updater.state(), Updater::State::Ready);
        QCOMPARE(updater.newVersion(), QString("0.4.1"));
        QCOMPARE(readFile(path), image);
#ifndef Q_OS_WIN
        // (Windows judges that by the name's extension.)
        QVERIFY(QFileInfo(path).isExecutable());
#endif
        // Nothing is left beside it.
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden), QStringList{QFileInfo(path).fileName()});

        // A later check finds nothing newer than what's installed, and still
        // asks for the restart.
        const int requests = http.requested().size();
        runCheck(updater);
        QCOMPARE(updater.state(), Updater::State::Ready);
        QCOMPARE(http.requested().size(), requests + 2);
    }

    void updaterKeepsTheAppImageWhenTheDownloadIsWrong() {
        QTemporaryDir dir;
        const QString path = dir.filePath("Lumen.AppImage");
        writeFile(path, "old");
        FakeHttpServer http;
        http.answer("/r/latest/download/SHA256SUMS", {200, sumsFor("0.5.0", "the real one"), {}});
        http.answer("/r/download/v0.5.0/Lumen-0.5.0-x86_64.AppImage", {200, "something else", {}});
        Updater updater(updaterOptions(http.url(), path, "0.4.0"));
        runCheck(updater);
        QCOMPARE(updater.state(), Updater::State::Failed);
        QVERIFY(updater.error().contains("SHA256SUMS"));
        QCOMPARE(readFile(path), QByteArray("old"));
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden).size(), 1);
    }

    void updaterLeavesTheNewestAlone() {
        QTemporaryDir dir;
        const QString path = dir.filePath("Lumen.AppImage");
        writeFile(path, "old");
        FakeHttpServer http;
        Updater updater(updaterOptions(http.url(), path, "0.4.0"));
        // No release at all.
        runCheck(updater);
        QCOMPARE(updater.state(), Updater::State::UpToDate);
        // The same version, and an older one.
        for (const char *version : {"0.4.0", "0.3.9"}) {
            http.answer("/r/latest/download/SHA256SUMS", {200, sumsFor(version, "x"), {}});
            runCheck(updater);
            QCOMPARE(updater.state(), Updater::State::UpToDate);
        }
        QCOMPARE(readFile(path), QByteArray("old"));
        QVERIFY(!http.requested().join(' ').contains(".AppImage"));
    }

    void updaterOnlyTellsWhereItDoesntInstall() {
        FakeHttpServer http;
        http.answer("/r/latest/download/SHA256SUMS",
                    {200, sumsFor("0.5.0", "appimage") + QByteArray(64, 'e') + "  Lumen-0.5.0-windows-x86_64-setup.exe\n", {}});
        Updater::Options options = updaterOptions(http.url(), QString(), "0.4.0");
        options.assetSuffix = "-windows-x86_64-setup.exe";
        Updater updater(options);
        QVERIFY(!updater.installs());
        runCheck(updater);
        QCOMPARE(updater.state(), Updater::State::Available);
        QVERIFY(updater.available());
        QCOMPARE(updater.newVersion(), QString("0.5.0"));
        QCOMPARE(updater.releasePage().path(), QString("/r/tag/v0.5.0"));
        // Nothing but the sums was fetched.
        QCOMPARE(http.requested(), QStringList{"/r/latest/download/SHA256SUMS"});
        // A Backend shows it as a download to open.
        Backend::Options backendOptions;
        backendOptions.connectNow = false;
        backendOptions.screenSource = [] { return std::unique_ptr<ScreenSource>(); };
        backendOptions.updater = std::make_shared<Updater>(options);
        Backend backend(backendOptions);
        QVERIFY(backend.canUpdate());
        QVERIFY(!backend.updateInstalls());
        runCheck(*backendOptions.updater);
        QCOMPARE(backend.updateState(), QString("available"));
    }

    void updaterOnlyTellsWhenItCantReplace() {
        QTemporaryDir dir;
        const QString path = dir.filePath("Lumen.AppImage");
        writeFile(path, "old");
        QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::ExeOwner | QFile::ReadUser | QFile::ExeUser);
        const auto restore = qScopeGuard([&] {
            QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner
                                                  | QFile::ReadUser | QFile::WriteUser | QFile::ExeUser);
        });
        if (QFileInfo(dir.path()).isWritable())
            QSKIP("this user can write to any folder (root, or Windows)");
        FakeHttpServer http;
        http.answer("/r/latest/download/SHA256SUMS", {200, sumsFor("0.5.0", "new"), {}});
        Updater updater(updaterOptions(http.url(), path, "0.4.0"));
        runCheck(updater);
        QCOMPARE(updater.state(), Updater::State::Available);
        QCOMPARE(updater.releasePage().path(), QString("/r/tag/v0.5.0"));
        QCOMPARE(readFile(path), QByteArray("old"));
    }

    void backendKeepsTheUpdateSetting() {
        QTemporaryDir dir;
        const QString config = dir.filePath("lumen.json");
        const QString path = dir.filePath("Lumen.AppImage");
        writeFile(path, "old");
        const QByteArray image = "new";
        FakeHttpServer http;
        http.answer("/r/latest/download/SHA256SUMS", {200, sumsFor("9.0.0", image), {}});
        http.answer("/r/download/v9.0.0/Lumen-9.0.0-x86_64.AppImage", {200, image, {}});
        {
            Backend::Options options;
            options.configPath = config;
            options.connectNow = false;
            options.screenSource = [] { return std::unique_ptr<ScreenSource>(); };
            options.updater = std::make_shared<Updater>(updaterOptions(http.url(), path, "0.4.0"));
            Backend backend(options);
            QVERIFY(backend.canUpdate());
            QVERIFY(backend.autoUpdate());
            QVERIFY(options.updater->automatic());
            QCOMPARE(backend.updateState(), QString());
            QSignalSpy changed(&backend, &Backend::updateChanged);
            runCheck(*options.updater);
            QCOMPARE(backend.updateState(), QString("ready"));
            QCOMPARE(backend.updateVersion(), QString("9.0.0"));
            QVERIFY(changed.size() > 0);
            // A later check that fails (offline, say) keeps the restart.
            http.answer("/r/latest/download/SHA256SUMS", {500, "down", {}});
            runCheck(*options.updater);
            QCOMPARE(options.updater->state(), Updater::State::Failed);
            QCOMPARE(backend.updateState(), QString("ready"));
            backend.setAutoUpdate(false);
            QVERIFY(!options.updater->automatic());
            backend.shutdown();
        }
        QFile file(config);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(QJsonDocument::fromJson(file.readAll()).object().value("autoUpdate").toBool(true), false);
        // Without an updater (not an AppImage) there is nothing to show.
        Backend::Options plain;
        plain.connectNow = false;
        plain.screenSource = [] { return std::unique_ptr<ScreenSource>(); };
        Backend backend(plain);
        QVERIFY(!backend.canUpdate());
        QCOMPARE(backend.updateState(), QString());
    }

    void autostartQuotesAPathWithASpace() {
        QTemporaryDir dir;
        XdgAutostart autostart(dir.path(), "/home/me/My Apps/Lumen.AppImage");
        QVERIFY(autostart.setEnabled(true));
        QVERIFY(readFile(dir.filePath("lumen.desktop")).contains("Exec=\"/home/me/My Apps/Lumen.AppImage\" --background\n"));
        XdgAutostart plain(dir.path(), "/opt/lumen/lumen");
        QVERIFY(plain.setEnabled(true));
        QVERIFY(readFile(dir.filePath("lumen.desktop")).contains("Exec=/opt/lumen/lumen --background\n"));
    }

    void autostartKnowsAnEntryThatNoLongerRuns() {
        QTemporaryDir dir;
        const QString program = dir.filePath("my lumen");
        writeFile(program, "");
        XdgAutostart works(dir.path(), program);
        QVERIFY(works.setEnabled(true));
        QVERIFY(!works.stale());
        // An AppImage's mount folder from an earlier run.
        XdgAutostart gone(dir.path(), "/tmp/.mount_LumenXYZ/usr/bin/lumen");
        QVERIFY(gone.setEnabled(true));
        QVERIFY(gone.stale());
        QVERIFY(QFile::remove(dir.filePath("lumen.desktop")));
        QVERIFY(!gone.stale());
    }
};

QTEST_MAIN(CoreTests)
#include "core_tests.moc"
