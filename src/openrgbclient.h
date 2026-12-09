#pragma once

#include <QObject>
#include <QSet>
#include <QTcpSocket>
#include <QVector>

#include "openrgbprotocol.h"

// One connection to an OpenRGB SDK server. It names itself, settles on a
// protocol version, reads the whole device list, and reads it again whenever
// the server says it changed. devicesChanged fires once a complete list is in.
class OpenRgbClient : public QObject {
    Q_OBJECT

public:
    enum State { Disconnected, Connecting, Connected };
    Q_ENUM(State)

    explicit OpenRgbClient(QObject *parent = nullptr);
    ~OpenRgbClient() override;

    void connectToServer(const QString &host, quint16 port);
    void disconnectFromServer();

    State state() const { return m_state; }
    quint32 protocol() const { return m_protocol; }
    const QVector<OpenRgb::Device> &devices() const { return m_devices; }
    QString errorString() const { return m_socket.errorString(); }

    void setCustomMode(int device);
    void updateLeds(int device, const QVector<quint32> &colors);
    // Puts a device back in one of its own modes, as the device reported it.
    void restoreMode(int device, int mode);
    void resizeZone(int device, int zone, int size);
    // True while the server is behind on what was sent: a frame can be
    // skipped then rather than queued.
    bool congested() const { return m_socket.bytesToWrite() > 64 * 1024; }
    // Waits briefly for everything queued to reach the server, for shutdown.
    void flush(int milliseconds);

signals:
    void stateChanged();
    void devicesChanged();
    void failed(QAbstractSocket::SocketError error);

private:
    void send(quint32 device, quint32 id, const QByteArray &payload = {});
    void readPackets();
    void handle(const OpenRgb::Header &header, const QByteArray &payload);
    void requestDevices();
    void setState(State state);

    QTcpSocket m_socket;
    QByteArray m_buffer;
    State m_state = Disconnected;
    quint32 m_protocol = 0;
    QVector<OpenRgb::Device> m_devices;
    // The list being read: the count, then one reply per device.
    QVector<OpenRgb::Device> m_incoming;
    QSet<int> m_waiting;
    bool m_listing = false;
    bool m_listAgain = false;
};
