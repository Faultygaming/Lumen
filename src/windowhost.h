#pragma once

#include <QObject>
#include <QPointer>

class Backend;
class QQmlApplicationEngine;
class QQuickWindow;
class Theme;
class Translator;

// The window comes and goes; the lights don't. Closing it frees the whole
// QML scene, so a Lumen running in the background stays small, and showing
// it again builds a fresh one.
class WindowHost : public QObject {
    Q_OBJECT

public:
    WindowHost(Backend *backend, Theme *theme, Translator *translator, QObject *parent = nullptr);
    ~WindowHost() override;

    void show();
    QQuickWindow *window() const;
    QQmlApplicationEngine *engine() const { return m_engine; }

signals:
    // The QML failed to load.
    void failed();

private:
    void close();

    Backend *m_backend;
    Theme *m_theme;
    Translator *m_translator;
    QQmlApplicationEngine *m_engine = nullptr;
};
