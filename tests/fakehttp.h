#pragma once

// A tiny HTTP/1.0 server for tests: answers GET for the paths it was given,
// 404 for the rest, and can send a path elsewhere with a redirect. Enough to
// stand in for GitHub's releases in the updater's tests.

#include <QHash>
#include <QTcpServer>
#include <QTcpSocket>

class FakeHttpServer : public QObject {
public:
    struct Answer {
        int status = 200;
        QByteArray body;
        QByteArray location; // for a redirect
    };

    FakeHttpServer() {
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = m_server.nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                    m_buffers[socket] += socket->readAll();
                    if (!m_buffers[socket].contains("\r\n\r\n"))
                        return;
                    const QByteArray path = m_buffers.take(socket).split(' ').value(1);
                    m_requested << QString::fromUtf8(path);
                    const Answer answer = m_answers.value(QString::fromUtf8(path), Answer{404, "not found", {}});
                    QByteArray head = "HTTP/1.0 " + QByteArray::number(answer.status) + " X\r\n";
                    if (!answer.location.isEmpty())
                        head += "Location: " + answer.location + "\r\n";
                    head += "Content-Length: " + QByteArray::number(answer.body.size()) + "\r\n\r\n";
                    socket->write(head + answer.body);
                    socket->disconnectFromHost();
                });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
        m_server.listen(QHostAddress::LocalHost);
    }

    void answer(const QString &path, const Answer &answer) { m_answers.insert(path, answer); }
    QString url() const { return QString("http://127.0.0.1:%1").arg(m_server.serverPort()); }
    QStringList requested() const { return m_requested; }

private:
    QTcpServer m_server;
    QHash<QString, Answer> m_answers;
    QHash<QTcpSocket *, QByteArray> m_buffers;
    QStringList m_requested;
};
