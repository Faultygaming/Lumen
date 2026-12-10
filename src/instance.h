#pragma once

#include <QJsonObject>
#include <QLocalServer>
#include <QObject>
#include <functional>

// One Lumen per user. The first one listens on a local socket (a named pipe
// on Windows; Platform::instanceName()); a second launch hands it its request
// (show the window, or a command-line request such as `lumen effect fire`)
// and exits.
class Instance : public QObject {
    Q_OBJECT

public:
    using Handler = std::function<QJsonObject(const QJsonObject &request)>;

    explicit Instance(Handler handler, QObject *parent = nullptr);

    static QString defaultName();
    // Sends one request to the running Lumen and waits briefly for its
    // answer. False when no Lumen answers.
    static bool send(const QJsonObject &request, QJsonObject *reply, const QString &name = defaultName());

    bool listen(const QString &name = defaultName());
    // Stops answering, so a Lumen started next becomes the one.
    void close() { m_server.close(); }

private:
    QLocalServer m_server;
    Handler m_handler;
};
