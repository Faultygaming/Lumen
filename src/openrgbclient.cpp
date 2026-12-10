#include "openrgbclient.h"

#include <QtEndian>

using namespace OpenRgb;

OpenRgbClient::~OpenRgbClient() {
    // The socket would report closing to a client half destroyed.
    m_socket.disconnect(this);
    m_socket.abort();
}

OpenRgbClient::OpenRgbClient(QObject *parent) : QObject(parent) {
    m_socket.setSocketOption(QAbstractSocket::LowDelayOption, 1);
    connect(&m_socket, &QTcpSocket::connected, this, [this] {
        send(0, SetClientName, QByteArrayLiteral("Lumen") + '\0');
        send(0, RequestProtocolVersion, u32(ClientProtocol));
    });
    connect(&m_socket, &QTcpSocket::readyRead, this, &OpenRgbClient::readPackets);
    connect(&m_socket, &QTcpSocket::disconnected, this, [this] { setState(Disconnected); });
    connect(&m_socket, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError error) {
        // A server that closes the connection also reports an error; the
        // disconnect covers that one.
        if (error == QAbstractSocket::RemoteHostClosedError)
            return;
        m_socket.abort();
        setState(Disconnected);
        emit failed(error);
    });
}

void OpenRgbClient::connectToServer(const QString &host, quint16 port) {
    m_socket.abort();
    m_buffer.clear();
    m_protocol = 0;
    m_listing = m_listAgain = false;
    m_waiting.clear();
    setState(Connecting);
    m_socket.connectToHost(host, port);
}

void OpenRgbClient::disconnectFromServer() {
    m_socket.disconnectFromHost();
    if (m_socket.state() != QAbstractSocket::UnconnectedState)
        m_socket.abort();
    setState(Disconnected);
}

void OpenRgbClient::setState(State state) {
    if (state == Disconnected && !m_devices.isEmpty()) {
        m_devices.clear();
        emit devicesChanged();
    }
    if (m_state == state)
        return;
    m_state = state;
    emit stateChanged();
}

void OpenRgbClient::send(quint32 device, quint32 id, const QByteArray &payload) {
    if (m_socket.state() == QAbstractSocket::ConnectedState)
        m_socket.write(packet(device, id, payload));
}

void OpenRgbClient::flush(int milliseconds) {
    if (m_socket.state() == QAbstractSocket::ConnectedState && m_socket.bytesToWrite() > 0)
        m_socket.waitForBytesWritten(milliseconds);
}

void OpenRgbClient::setCustomMode(int device) {
    if (device < 0 || device >= m_devices.size())
        return;
    send(quint32(device), SetCustomMode);
    // The server picks the same mode; keep the copy in step without asking.
    if (const int direct = m_devices[device].directMode(); direct >= 0)
        m_devices[device].activeMode = direct;
}

void OpenRgbClient::updateLeds(int device, const QVector<quint32> &colors) {
    if (device >= 0 && device < m_devices.size() && colors.size() == m_devices[device].ledCount())
        send(quint32(device), UpdateLeds, encodeUpdateLeds(colors));
}

void OpenRgbClient::restoreMode(int device, int mode) {
    if (device < 0 || device >= m_devices.size() || mode < 0 || mode >= m_devices[device].modes.size())
        return;
    send(quint32(device), UpdateMode, encodeUpdateMode(mode, m_devices[device].modes[mode], m_protocol));
    m_devices[device].activeMode = mode;
}

void OpenRgbClient::resizeZone(int device, int zone, int size) {
    if (device < 0 || device >= m_devices.size())
        return;
    send(quint32(device), ResizeZone, encodeResizeZone(zone, size));
    // The server sends no notice after a resize, so read the whole list
    // again: the device's LEDs changed.
    if (m_listing)
        m_listAgain = true;
    else
        requestDevices();
}

void OpenRgbClient::requestDevices() {
    m_listing = true;
    m_listAgain = false;
    m_incoming.clear();
    m_waiting.clear();
    send(0, RequestControllerCount);
}

void OpenRgbClient::readPackets() {
    m_buffer.append(m_socket.readAll());
    Header header;
    while (m_buffer.size() >= HeaderSize) {
        if (!readHeader(m_buffer, &header) || header.size > MaxPayload) {
            // Not an OpenRGB server, or one out of step: nothing after this
            // point can be read reliably.
            m_socket.abort();
            setState(Disconnected);
            emit failed(QAbstractSocket::UnknownSocketError);
            return;
        }
        if (m_buffer.size() < HeaderSize + qsizetype(header.size))
            return;
        const QByteArray payload = m_buffer.mid(HeaderSize, header.size);
        m_buffer.remove(0, HeaderSize + header.size);
        handle(header, payload);
    }
}

void OpenRgbClient::handle(const Header &header, const QByteArray &payload) {
    switch (header.id) {
    case RequestProtocolVersion: {
        const quint32 server = payload.size() >= 4 ? qFromLittleEndian<quint32>(payload.constData()) : 0;
        m_protocol = qMin(server, ClientProtocol);
        requestDevices();
        break;
    }
    case RequestControllerCount: {
        const quint32 count = payload.size() >= 4 ? qFromLittleEndian<quint32>(payload.constData()) : 0;
        m_incoming = QVector<Device>(int(qMin<quint32>(count, 4096)));
        for (int i = 0; i < m_incoming.size(); ++i) {
            m_waiting.insert(i);
            send(quint32(i), RequestControllerData, u32(m_protocol));
        }
        if (m_incoming.isEmpty())
            handle({0, RequestControllerData, 0}, {});
        break;
    }
    case RequestControllerData: {
        const int index = int(header.device);
        if (!m_listing)
            break;
        if (m_waiting.remove(index)) {
            Device device;
            if (parseDevice(payload, m_protocol, &device))
                m_incoming[index] = device;
            else
                m_incoming[index].name.clear();
        }
        if (!m_waiting.isEmpty())
            break;
        m_listing = false;
        if (m_listAgain) {
            requestDevices();
            break;
        }
        // A device the client couldn't read keeps its place, so the indexes
        // still match the server's, but has no name and no LEDs: nothing
        // uses it.
        hideDuplicates(m_incoming);
        m_devices = m_incoming;
        setState(Connected);
        emit devicesChanged();
        break;
    }
    case DeviceListUpdated:
        if (m_listing)
            m_listAgain = true;
        else
            requestDevices();
        break;
    default:
        break;
    }
}
