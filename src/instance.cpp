#include "instance.h"

#include <QDir>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QStandardPaths>
#include <unistd.h>

Instance::Instance(Handler handler, QObject *parent) : QObject(parent), m_handler(std::move(handler)) {
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *socket = m_server.nextPendingConnection()) {
            connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QLocalSocket::readyRead, socket, [this, socket] {
                if (!socket->canReadLine())
                    return;
                const QJsonObject request = QJsonDocument::fromJson(socket->readLine()).object();
                const QJsonObject reply = m_handler ? m_handler(request) : QJsonObject{{"ok", false}};
                socket->write(QJsonDocument(reply).toJson(QJsonDocument::Compact) + '\n');
                socket->flush();
                socket->disconnectFromServer();
            });
        }
    });
}

QString Instance::socketPath() {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty())
        dir = QDir::tempPath();
    return dir + QString("/lumen-%1.sock").arg(getuid());
}

bool Instance::send(const QJsonObject &request, QJsonObject *reply, const QString &path) {
    QLocalSocket socket;
    socket.connectToServer(path);
    if (!socket.waitForConnected(500))
        return false;
    socket.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
    if (!socket.waitForBytesWritten(1000))
        return false;
    while (!socket.canReadLine()) {
        if (!socket.waitForReadyRead(3000))
            return false;
    }
    if (reply)
        *reply = QJsonDocument::fromJson(socket.readLine()).object();
    return true;
}

bool Instance::listen(const QString &path) {
    // Nothing answered on the socket, so a file left there is from a Lumen
    // that didn't exit cleanly.
    QLocalServer::removeServer(path);
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    return m_server.listen(path);
}
