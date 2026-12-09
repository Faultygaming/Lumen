#pragma once

#include <QJsonObject>
#include <QLocalServer>
#include <QObject>
#include <functional>

// One Lumen per user. The first one listens on a socket in the runtime
// directory; a second launch hands it its request (show the window, or a
// command-line request such as `lumen effect fire`) and exits.
class Instance : public QObject {
    Q_OBJECT

public:
    using Handler = std::function<QJsonObject(const QJsonObject &request)>;

    explicit Instance(Handler handler, QObject *parent = nullptr);

    static QString socketPath();
    // Sends one request to the running Lumen and waits briefly for its
    // answer. False when no Lumen answers.
    static bool send(const QJsonObject &request, QJsonObject *reply, const QString &path = socketPath());

    bool listen(const QString &path = socketPath());

private:
    QLocalServer m_server;
    Handler m_handler;
};
