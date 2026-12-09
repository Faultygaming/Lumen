// The parts of Lumen under the window: the OpenRGB protocol and client,
// the connection, the effects, the layout, and the backend, all against a
// fake OpenRGB server, never real hardware.

#include <QFile>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest>
#include <cmath>

#include "backend.h"
#include "connection.h"
#include "effects.h"
#include "fakeopenrgb.h"
#include "layout.h"
#include "openrgbclient.h"
#include "openrgbprotocol.h"

using namespace OpenRgb;

namespace {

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

Backend::Options options(quint16 port, const QString &config = {}) {
    Backend::Options o;
    o.port = port;
    o.configPath = config;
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
        QTemporaryDir dir;
        const QString program = dir.filePath("openrgb");
        QFile script(program);
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write("#!/bin/sh\necho 'Could not open i2c bus'\nexit 3\n");
        script.close();
        script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

        OpenRgbClient client;
        Connection connection(&client, "127.0.0.1", freePort(), program);
        connection.start();
        QTRY_COMPARE(connection.status(), Connection::Failed);
        QVERIFY2(connection.detail().contains("Could not open i2c bus"), qPrintable(connection.detail()));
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
};

QTEST_MAIN(CoreTests)
#include "core_tests.moc"
