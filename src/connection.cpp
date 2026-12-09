#include "connection.h"

#include <QFileInfo>

#include "openrgbclient.h"

namespace {
// Seconds between tries after a lost connection, growing to the last one.
constexpr int Backoff[] = {1, 2, 5, 10, 30};
// OpenRGB's first detection can take a while on a machine with many I2C
// buses; past this it is stuck.
constexpr int StartTimeoutMs = 180 * 1000;
} // namespace

Connection::Connection(OpenRgbClient *client, const QString &host, quint16 port, const QString &program,
                       QObject *parent)
    : QObject(parent), m_client(client), m_host(host), m_port(port), m_program(program) {
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &Connection::attempt);
    m_startDeadline.setSingleShot(true);
    m_startDeadline.setInterval(StartTimeoutMs);
    connect(&m_startDeadline, &QTimer::timeout, this, [this] {
        if (m_status != Starting)
            return;
        m_retry.stop();
        m_detail = tr("OpenRGB started but never opened its server.");
        setStatus(Failed);
    });

    connect(m_client, &OpenRgbClient::stateChanged, this, [this] {
        switch (m_client->state()) {
        case OpenRgbClient::Connected:
            m_backoff = 0;
            m_wasConnected = true;
            m_startDeadline.stop();
            setStatus(Connected);
            break;
        case OpenRgbClient::Disconnected:
            // A connection that was up and dropped: OpenRGB restarted or
            // stopped. Try again shortly; a refusal then decides what's next.
            if (m_status == Connected && !m_stopping) {
                setStatus(Connecting);
                m_retry.start(1000);
            }
            break;
        case OpenRgbClient::Connecting:
            break;
        }
    });
    connect(m_client, &OpenRgbClient::failed, this, [this](QAbstractSocket::SocketError error) {
        if (m_stopping)
            return;
        if (error == QAbstractSocket::ConnectionRefusedError)
            refused();
        else
            m_retry.start(1000 * Backoff[qMin(m_backoff++, int(std::size(Backoff)) - 1)]);
    });

    m_process.setProcessChannelMode(QProcess::MergedChannels);
    connect(&m_process, &QProcess::readyRead, this, [this] {
        m_output.append(m_process.readAll());
        if (m_output.size() > 4096)
            m_output = m_output.right(4096);
    });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        m_retry.stop();
        m_startDeadline.stop();
        m_detail = m_process.errorString();
        setStatus(Failed);
    });
    connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        if (m_stopping)
            return;
        m_retry.stop();
        m_startDeadline.stop();
        QStringList lines = QString::fromUtf8(m_output).split('\n', Qt::SkipEmptyParts);
        while (lines.size() > 6)
            lines.removeFirst();
        m_detail = lines.isEmpty() ? tr("OpenRGB stopped with code %1.").arg(code) : lines.join('\n');
        m_client->disconnectFromServer();
        setStatus(Failed);
    });
}

Connection::~Connection() { stopServer(); }

void Connection::setStatus(Status status) {
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged();
}

void Connection::start() {
    m_stopping = false;
    if (m_status != Starting)
        setStatus(Connecting);
    attempt();
}

void Connection::retry() {
    m_retry.stop();
    m_backoff = 0;
    m_detail.clear();
    start();
}

void Connection::attempt() { m_client->connectToServer(m_host, m_port); }

void Connection::refused() {
    // Nothing listens. If Lumen started OpenRGB, it is still finding
    // devices: knock again soon.
    if (startedServer()) {
        setStatus(Starting);
        m_retry.start(500);
        return;
    }
    if (m_program.isEmpty()) {
        setStatus(Offline);
        m_retry.start(1000 * Backoff[qMin(m_backoff++, int(std::size(Backoff)) - 1)]);
        return;
    }
    if (!QFileInfo(m_program).isExecutable()) {
        setStatus(Missing);
        return;
    }
    startServer();
}

void Connection::startServer() {
    m_output.clear();
    m_detail.clear();
    // Bound to the loopback address only: other machines on the network have
    // no business changing these lights.
    setStatus(Starting);
    m_process.start(m_program, {"--server", "--server-host", m_host, "--server-port", QString::number(m_port)});
    m_startDeadline.start();
    m_retry.start(500);
}

void Connection::stopServer() {
    m_stopping = true;
    m_retry.stop();
    m_startDeadline.stop();
    if (m_process.state() == QProcess::NotRunning)
        return;
    m_process.terminate();
    if (!m_process.waitForFinished(3000)) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
}
