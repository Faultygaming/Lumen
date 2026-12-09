#pragma once

#include <QHash>
#include <QObject>
#include <QTcpServer>
#include <QVector>

#include "openrgbprotocol.h"

class QTcpSocket;

// A small OpenRGB SDK server on the loopback interface, holding made-up
// devices. The tests drive the real client against it, and `lumen --demo`
// shows the app with a full set of hardware without touching any.
class FakeOpenRgbServer : public QObject {
    Q_OBJECT

public:
    explicit FakeOpenRgbServer(QObject *parent = nullptr);
    ~FakeOpenRgbServer() override;

    bool listen(quint16 port = 0);
    quint16 port() const { return m_server.serverPort(); }

    const QVector<OpenRgb::Device> &devices() const { return m_devices; }
    // Replaces the list and tells every client, as OpenRGB does after a rescan.
    void setDevices(const QVector<OpenRgb::Device> &devices);
    QString clientName() const { return m_clientName; }
    int updates() const { return m_updates; }
    // Closes every connection, as a server that stops would.
    void dropClients();

    // A mainboard with two addressable headers, a graphics card, two memory
    // sticks, a keyboard with a key matrix, and a mouse.
    static QVector<OpenRgb::Device> demoDevices();

signals:
    void ledsUpdated(int device);
    void zoneResized(int device, int zone, int size);
    void modeChanged(int device, int mode);

private:
    void readFrom(QTcpSocket *socket);
    void handle(QTcpSocket *socket, const OpenRgb::Header &header, const QByteArray &payload);

    QTcpServer m_server;
    QVector<OpenRgb::Device> m_devices;
    QHash<QTcpSocket *, QByteArray> m_buffers;
    QHash<QTcpSocket *, quint32> m_versions;
    QString m_clientName;
    int m_updates = 0;
};
