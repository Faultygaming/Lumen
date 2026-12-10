#include "screencast.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusUnixFileDescriptor>
#include <QDBusVariant>
#include <QTimer>
#include <unistd.h>

namespace {

const QString Service = "org.freedesktop.portal.Desktop";
const QString Path = "/org/freedesktop/portal/desktop";
const QString Interface = "org.freedesktop.portal.ScreenCast";

// What SelectSources' "types" and "persist_mode" take.
constexpr uint Monitor = 1;
constexpr uint PersistUntilRevoked = 2;

QDBusMessage call(const QString &method, const QList<QVariant> &arguments) {
    QDBusMessage message = QDBusMessage::createMethodCall(Service, Path, Interface, method);
    message.setArguments(arguments);
    return message;
}

// The first stream's PipeWire node from Start's "streams", a(ua{sv}).
bool firstNode(const QVariant &streams, quint32 *node) {
    const auto argument = streams.value<QDBusArgument>();
    if (argument.currentType() != QDBusArgument::ArrayType)
        return false;
    argument.beginArray();
    bool found = false;
    while (!argument.atEnd()) {
        quint32 id = 0;
        QVariantMap properties;
        argument.beginStructure();
        argument >> id >> properties;
        argument.endStructure();
        if (!found) {
            *node = id;
            found = true;
        }
    }
    argument.endArray();
    return found;
}

} // namespace

ScreenCast::ScreenCast(QObject *parent) : ScreenSource(parent) {
    connect(&m_stream, &PipeWireStream::grid, this, [this](const ScreenGrid &grid) {
        if (state() == Asking)
            setState(Live);
        emit this->grid(grid);
    });
    connect(&m_stream, &PipeWireStream::failed, this, [this](const QString &detail) { fail(Failed, detail); });
}

ScreenCast::~ScreenCast() { stop(); }

QString ScreenCast::nextToken() { return QString("lumen%1_%2").arg(getpid()).arg(++m_counter); }

void ScreenCast::start(const QString &token) {
    stop();
    const int run = ++m_run;
    m_restoreToken = token;
    setState(Asking);
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        fail(Unavailable, "No D-Bus session bus");
        return;
    }
    // The interface's version says whether it can remember a screen (4 on).
    QDBusMessage get = QDBusMessage::createMethodCall(Service, Path, "org.freedesktop.DBus.Properties", "Get");
    get.setArguments({Interface, QString("version")});
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(get), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, run](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<QDBusVariant> reply = *w;
        // A reply to an earlier start, after a stop or a restart, is stale.
        if (run != m_run || state() != Asking || m_step != None)
            return;
        if (reply.isError()) {
            fail(Unavailable, "The desktop portal has no ScreenCast interface: " + reply.error().message());
            return;
        }
        m_version = reply.value().variant().toUInt();
        request(Creating, "CreateSession", {}, {{"session_handle_token", nextToken()}});
    });
}

void ScreenCast::request(Step step, const QString &method, const QList<QVariant> &arguments, QVariantMap options) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    const QString handle = nextToken();
    options.insert("handle_token", handle);
    // The portal answers on a path made from our bus name and the token, so
    // listen there before asking, or a quick answer is missed.
    QString sender = bus.baseService().mid(1);
    sender.replace('.', '_');
    m_requestPath = QString("%1/request/%2/%3").arg(Path, sender, handle);
    bus.connect(Service, m_requestPath, "org.freedesktop.portal.Request", "Response", this,
                SLOT(onResponse(uint, QVariantMap)));
    m_step = step;
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call(method, QList<QVariant>(arguments) << options)), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, method](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (w->isError())
            fail(Failed, QString("The desktop portal refused %1: %2").arg(method, w->error().message()));
    });
}

void ScreenCast::onResponse(uint response, const QVariantMap &results) {
    QDBusConnection::sessionBus().disconnect(Service, m_requestPath, "org.freedesktop.portal.Request", "Response",
                                             this, SLOT(onResponse(uint, QVariantMap)));
    const Step step = m_step;
    m_step = None;
    if (state() != Asking)
        return;
    if (response == 1) {
        fail(Refused, "No screen was picked");
        return;
    }
    if (response != 0) {
        fail(Failed, "The desktop portal ended the request");
        return;
    }

    if (step == Creating) {
        m_session = results.value("session_handle").toString();
        if (m_session.isEmpty()) {
            fail(Failed, "The desktop portal gave no session");
            return;
        }
        QDBusConnection::sessionBus().connect(Service, m_session, "org.freedesktop.portal.Session", "Closed", this,
                                              SLOT(onSessionClosed()));
        QVariantMap options{{"types", Monitor}, {"multiple", false}};
        if (m_version >= 4) {
            options.insert("persist_mode", PersistUntilRevoked);
            if (!m_restoreToken.isEmpty())
                options.insert("restore_token", m_restoreToken);
        }
        request(Selecting, "SelectSources", {QVariant::fromValue(QDBusObjectPath(m_session))}, options);
    } else if (step == Selecting) {
        request(Starting, "Start", {QVariant::fromValue(QDBusObjectPath(m_session)), QString()}, {});
    } else if (step == Starting) {
        const QString token = results.value("restore_token").toString();
        if (!token.isEmpty() && token != m_restoreToken) {
            m_restoreToken = token;
            emit tokenChanged(token);
        }
        quint32 node = 0;
        if (!firstNode(results.value("streams"), &node)) {
            fail(Failed, "The desktop portal shared no screen");
            return;
        }
        QDBusMessage open = call("OpenPipeWireRemote", {QVariant::fromValue(QDBusObjectPath(m_session)), QVariantMap()});
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(open), this);
        const int run = m_run;
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, node, run](QDBusPendingCallWatcher *w) {
            w->deleteLater();
            const QDBusPendingReply<QDBusUnixFileDescriptor> reply = *w;
            if (run != m_run || state() != Asking)
                return;
            if (reply.isError() || !reply.value().isValid()) {
                fail(Failed, "Couldn't open the screen stream: " + reply.error().message());
                return;
            }
            // The stream closes its own copy.
            if (!m_stream.start(::dup(reply.value().fileDescriptor()), node)) {
                fail(m_stream.error().startsWith("PipeWire isn't installed") ? Unavailable : Failed, m_stream.error());
                return;
            }
            // A stream that never sends a picture (a desktop offering only
            // graphics-card buffers, which Lumen can't read) says so rather
            // than waiting for ever.
            QTimer::singleShot(10000, this, [this, run] {
                if (run == m_run && state() == Asking)
                    fail(Failed, "The screen stream sent no pictures Lumen can read");
            });
        });
    }
}

void ScreenCast::onSessionClosed() {
    // The desktop stopped sharing, from its own indicator or a monitor
    // going away.
    m_session.clear();
    fail(Failed, "The desktop stopped sharing the screen");
}

void ScreenCast::fail(State state, const QString &detail) {
    m_stream.stop();
    closeSession();
    m_step = None;
    setState(state, detail);
}

void ScreenCast::closeSession() {
    if (m_session.isEmpty())
        return;
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.disconnect(Service, m_session, "org.freedesktop.portal.Session", "Closed", this, SLOT(onSessionClosed()));
    bus.asyncCall(QDBusMessage::createMethodCall(Service, m_session, "org.freedesktop.portal.Session", "Close"));
    m_session.clear();
}

void ScreenCast::stop() {
    ++m_run;
    if (!m_requestPath.isEmpty())
        QDBusConnection::sessionBus().disconnect(Service, m_requestPath, "org.freedesktop.portal.Request", "Response",
                                                 this, SLOT(onResponse(uint, QVariantMap)));
    m_requestPath.clear();
    m_stream.stop();
    closeSession();
    m_step = None;
    setState(Idle);
}
