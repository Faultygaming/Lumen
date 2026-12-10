#pragma once

#include <QObject>
#include <QString>

#include "screenfeed.h"

// Somewhere screen pictures come from, for Screen glow. The real one asks
// the desktop portal; tests hand frames in themselves.
class ScreenSource : public QObject {
    Q_OBJECT

public:
    enum State {
        Idle,        // not capturing
        Asking,      // waiting for the desktop, or for the user to pick a screen
        Live,        // frames are arriving
        Refused,     // the user said no in the picker
        Unavailable, // this desktop can't share its screen with Lumen
        Failed,      // something broke; detail() says what
    };
    Q_ENUM(State)

    using QObject::QObject;

    // Starts capturing. A token from an earlier run skips the picker when
    // the desktop still honors it.
    virtual void start(const QString &token) = 0;
    virtual void stop() = 0;
    State state() const { return m_state; }
    // In English, for the log and under the message the window shows.
    QString detail() const { return m_detail; }

signals:
    void stateChanged();
    // The desktop handed out a token for next time.
    void tokenChanged(const QString &token);
    void grid(const ScreenGrid &grid);

protected:
    void setState(State state, const QString &detail = {}) {
        if (state == m_state && detail == m_detail)
            return;
        m_state = state;
        m_detail = detail;
        emit stateChanged();
    }

private:
    State m_state = Idle;
    QString m_detail;
};
