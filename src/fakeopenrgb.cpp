#include "fakeopenrgb.h"

#include <QTcpSocket>
#include <QtEndian>

using namespace OpenRgb;

namespace {

Mode mode(const QString &name, quint32 colorMode, quint32 flags = 0) {
    Mode m;
    m.name = name;
    m.colorMode = colorMode;
    m.flags = flags;
    return m;
}

// The usual set: a Direct mode a client can drive, and the device's own.
QVector<Mode> standardModes() {
    return {mode("Direct", 1), mode("Static", 2), mode("Breathing", 2), mode("Spectrum Cycle", 0),
            mode("Rainbow Wave", 0)};
}

Zone zone(const QString &name, qint32 type, quint32 count, quint32 max = 0) {
    Zone z;
    z.name = name;
    z.type = type;
    z.ledsMin = max ? 0 : count;
    z.ledsMax = max ? max : count;
    z.ledsCount = count;
    return z;
}

Device device(qint32 type, const QString &name, const QString &vendor, const QVector<Zone> &zones) {
    Device d;
    d.type = type;
    d.name = name;
    d.vendor = vendor;
    d.description = name;
    d.version = "1.0";
    d.location = "demo";
    d.modes = standardModes();
    d.activeMode = int(d.modes.size()) - 1;
    d.zones = zones;
    d.resizeZone(0, int(zones.value(0).ledsCount));
    return d;
}

Zone keyMatrix() {
    // Six rows of a full-size keyboard, with gaps where the rows are short.
    const QVector<int> rowLengths = {17, 21, 21, 17, 17, 14};
    Zone z = zone("Keyboard", ZoneMatrix, 0);
    z.matrixHeight = 6;
    z.matrixWidth = 21;
    quint32 next = 0;
    for (int row = 0; row < 6; ++row) {
        for (int column = 0; column < 21; ++column) {
            const bool gap = (row == 0 && (column == 1 || column == 14 || column == 18 || column == 19))
                             || column >= rowLengths[row] + (row == 0 ? 4 : 0);
            z.matrix << (gap ? NoLed : next++);
        }
    }
    z.ledsMin = z.ledsMax = z.ledsCount = next;
    return z;
}

} // namespace

FakeOpenRgbServer::FakeOpenRgbServer(QObject *parent) : QObject(parent) {
    connect(&m_server, &QTcpServer::newConnection, this, [this] {
        while (QTcpSocket *socket = m_server.nextPendingConnection()) {
            m_buffers.insert(socket, {});
            m_versions.insert(socket, 0);
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] { readFrom(socket); });
            connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
                m_buffers.remove(socket);
                m_versions.remove(socket);
                socket->deleteLater();
            });
        }
    });
}

FakeOpenRgbServer::~FakeOpenRgbServer() {
    // A socket closing tells this server; it must not hear that while it is
    // half destroyed.
    const QList<QTcpSocket *> sockets = m_buffers.keys();
    for (QTcpSocket *socket : sockets) {
        disconnect(socket, nullptr, this, nullptr);
        delete socket;
    }
}

bool FakeOpenRgbServer::listen(quint16 port) { return m_server.listen(QHostAddress::LocalHost, port); }

void FakeOpenRgbServer::setDevices(const QVector<Device> &devices) {
    m_devices = devices;
    for (QTcpSocket *socket : m_buffers.keys())
        socket->write(packet(0, DeviceListUpdated));
}

void FakeOpenRgbServer::dropClients() {
    for (QTcpSocket *socket : m_buffers.keys())
        socket->abort();
}

void FakeOpenRgbServer::readFrom(QTcpSocket *socket) {
    QByteArray &buffer = m_buffers[socket];
    buffer.append(socket->readAll());
    Header header;
    while (buffer.size() >= HeaderSize) {
        if (!readHeader(buffer, &header)) {
            socket->abort();
            return;
        }
        if (buffer.size() < HeaderSize + qsizetype(header.size))
            return;
        const QByteArray payload = buffer.mid(HeaderSize, header.size);
        buffer.remove(0, HeaderSize + header.size);
        handle(socket, header, payload);
        if (!m_buffers.contains(socket))
            return;
    }
}

void FakeOpenRgbServer::handle(QTcpSocket *socket, const Header &header, const QByteArray &payload) {
    const int index = int(header.device);
    const bool known = index >= 0 && index < m_devices.size();
    const quint32 version = m_versions.value(socket);
    switch (header.id) {
    case RequestProtocolVersion: {
        // Like OpenRGB 1.x: it answers with its own version, and the client
        // speaks the lower of the two.
        const quint32 asked = payload.size() == 4 ? qFromLittleEndian<quint32>(payload.constData()) : 0;
        m_versions[socket] = qMin<quint32>(asked, 6);
        socket->write(packet(0, RequestProtocolVersion, u32(6)));
        break;
    }
    case SetClientName:
        m_clientName = QString::fromUtf8(payload).remove(QChar('\0'));
        break;
    case RequestControllerCount:
        socket->write(packet(0, RequestControllerCount, u32(quint32(m_devices.size()))));
        break;
    case RequestControllerData:
        if (known)
            socket->write(packet(header.device, RequestControllerData, encodeDevice(m_devices[index], version)));
        break;
    case ResizeZone:
        if (known && payload.size() == 8) {
            const int zone = qFromLittleEndian<qint32>(payload.constData());
            const int size = qFromLittleEndian<qint32>(payload.constData() + 4);
            Device &d = m_devices[index];
            if (zone >= 0 && zone < d.zones.size() && d.zones[zone].resizable() && size >= int(d.zones[zone].ledsMin)
                && size <= int(d.zones[zone].ledsMax)) {
                d.resizeZone(zone, size);
                emit zoneResized(index, zone, size);
            }
        }
        break;
    case UpdateLeds: {
        QVector<quint32> colors;
        if (known && parseUpdateLeds(payload, &colors) && colors.size() == m_devices[index].ledCount()) {
            m_devices[index].colors = colors;
            ++m_updates;
            emit ledsUpdated(index);
        }
        break;
    }
    case SetCustomMode:
        if (known && m_devices[index].directMode() >= 0) {
            m_devices[index].activeMode = m_devices[index].directMode();
            emit modeChanged(index, m_devices[index].activeMode);
        }
        break;
    case UpdateMode: {
        int mode = -1;
        Mode data;
        if (known && parseUpdateMode(payload, version, &mode, &data) && mode >= 0
            && mode < m_devices[index].modes.size()) {
            m_devices[index].modes[mode] = data;
            m_devices[index].activeMode = mode;
            emit modeChanged(index, mode);
        }
        break;
    }
    default:
        break;
    }
}

QVector<Device> FakeOpenRgbServer::demoDevices() {
    Device board = device(Motherboard, "ROG Mainboard", "ASUS",
                          {zone("Mainboard", ZoneLinear, 6), zone("Addressable 1", ZoneLinear, 0, 120),
                           zone("Addressable 2", ZoneLinear, 0, 120)});
    board.resizeZone(0, 6);
    Device gpu = device(Gpu, "Radeon Graphics Card", "Sapphire", {zone("Glow Bar", ZoneLinear, 22)});
    Device ramA = device(Dram, "RGB Memory", "ENE", {zone("DRAM", ZoneLinear, 10)});
    ramA.location = "demo slot 1";
    Device ramB = ramA;
    ramB.location = "demo slot 2";
    Device keyboard = device(Keyboard, "Mechanical Keyboard", "Demo", {keyMatrix()});
    Device mouse = device(Mouse, "Gaming Mouse", "Logitech",
                          {zone("Logo", ZoneSingle, 1), zone("Accent", ZoneLinear, 3)});
    mouse.resizeZone(0, 1);
    return {board, gpu, ramA, ramB, keyboard, mouse};
}
