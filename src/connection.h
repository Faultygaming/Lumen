#pragma once

#include <QObject>
#include <QProcess>
#include <QTimer>

class OpenRgbClient;

// Keeps Lumen connected to OpenRGB. When nothing answers on the port it
// starts OpenRGB's server itself (and stops it again on the way out), waits
// for it to listen, and after a lost connection tries again with a growing
// pause. What it is doing is one status the window shows.
class Connection : public QObject {
    Q_OBJECT

public:
    enum Status {
        Connecting,  // trying the port
        Starting,    // OpenRGB was started and is finding devices
        Connected,
        Offline,     // nothing listens, and Lumen won't start OpenRGB
        Missing,     // OpenRGB isn't installed
        Failed,      // OpenRGB stopped by itself; detail() says why
    };
    Q_ENUM(Status)

    // program is the openrgb binary to start, or empty to never start one.
    Connection(OpenRgbClient *client, const QString &host, quint16 port, const QString &program,
               QObject *parent = nullptr);
    ~Connection() override;

    Status status() const { return m_status; }
    // The last lines OpenRGB printed before it stopped.
    QString detail() const { return m_detail; }
    bool startedServer() const { return m_process.state() != QProcess::NotRunning; }

    void start();
    // Gives up any wait and tries again at once, starting OpenRGB if needed.
    void retry();
    // Stops the server Lumen started, if it did.
    void stopServer();

signals:
    void statusChanged();

private:
    void attempt();
    void refused();
    void setStatus(Status status);
    void startServer();

    OpenRgbClient *m_client;
    QString m_host;
    quint16 m_port;
    QString m_program;
    Status m_status = Connecting;
    QString m_detail;
    QProcess m_process;
    QByteArray m_output;
    QTimer m_retry;
    QTimer m_startDeadline;
    int m_backoff = 0;
    bool m_wasConnected = false;
    bool m_stopping = false;
};
