#pragma once

#include <QDBusObjectPath>
#include <QVariantMap>

#include "pipewirestream.h"
#include "screensource.h"

// The screen, through the desktop portal's ScreenCast interface (the same
// permission screen recorders and video calls ask for) and the PipeWire
// stream it opens. It asks the portal to remember the screen picked, and
// hands out the portal's token, so the picker shows once rather than at
// every login.
class ScreenCast : public ScreenSource {
    Q_OBJECT

public:
    explicit ScreenCast(QObject *parent = nullptr);
    ~ScreenCast() override;

    void start(const QString &token) override;
    void stop() override;

private slots:
    void onResponse(uint response, const QVariantMap &results);
    void onSessionClosed();

private:
    enum Step { None, Creating, Selecting, Starting };

    // Sends one portal request and waits for its Response signal.
    void request(Step step, const QString &method, const QList<QVariant> &arguments, QVariantMap options);
    void fail(State state, const QString &detail);
    void closeSession();
    QString nextToken();

    Step m_step = None;
    QString m_requestPath;
    QString m_session;
    QString m_restoreToken;
    uint m_version = 0;
    int m_counter = 0;
    // Counts starts and stops, so a late reply to an earlier one is ignored.
    int m_run = 0;
    PipeWireStream m_stream;
};
