#pragma once

#include "screensource.h"

// Stands in for the desktop portal in tests: it never touches the real
// screen, records what it was asked, and goes live or fails on request.
class FakeScreenSource : public ScreenSource {
    Q_OBJECT

public:
    using ScreenSource::ScreenSource;

    void start(const QString &token) override {
        ++starts;
        lastToken = token;
        setState(Asking);
    }
    void stop() override { setState(Idle); }

    void goLive(const ScreenGrid &frame) {
        setState(Live);
        emit grid(frame);
    }
    void refuse() { setState(Refused, "No screen was picked"); }
    void handOutToken(const QString &token) { emit tokenChanged(token); }

    int starts = 0;
    QString lastToken;
};
