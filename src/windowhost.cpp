#include "windowhost.h"

#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QTimer>

#include "backend.h"
#include "theme.h"
#include "translator.h"

WindowHost::WindowHost(Backend *backend, Theme *theme, Translator *translator, QObject *parent)
    : QObject(parent), m_backend(backend), m_theme(theme), m_translator(translator) {}

WindowHost::~WindowHost() { delete m_engine; }

QQuickWindow *WindowHost::window() const {
    if (!m_engine || m_engine->rootObjects().isEmpty())
        return nullptr;
    return qobject_cast<QQuickWindow *>(m_engine->rootObjects().constFirst());
}

void WindowHost::show() {
    if (!m_engine) {
        m_engine = new QQmlApplicationEngine;
        connect(m_translator, &Translator::changed, m_engine, &QQmlEngine::retranslate);
        m_engine->rootContext()->setContextProperty("translator", m_translator);
        m_engine->rootContext()->setContextProperty("theme", m_theme);
        m_engine->rootContext()->setContextProperty("backend", m_backend);
        m_engine->load(QUrl("qrc:/Main.qml"));
        QQuickWindow *created = window();
        if (!created) {
            emit failed();
            return;
        }
        connect(created, &QQuickWindow::visibleChanged, this, [this](bool visible) {
            if (!visible)
                QTimer::singleShot(0, this, &WindowHost::close);
        });
    }
    QQuickWindow *shown = window();
    shown->show();
    shown->raise();
    shown->requestActivate();
}

void WindowHost::close() {
    QQuickWindow *current = window();
    if (!m_engine || (current && current->isVisible()))
        return;
    m_backend->setPreviewing(false);
    delete m_engine;
    m_engine = nullptr;
}
