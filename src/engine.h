#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointF>
#include <QSet>
#include <QTimer>
#include <QVector>
#include <memory>

#include "effects.h"
#include "layout.h"

class OpenRgbClient;

// Lights the LEDs. Every frame it samples the effect at each placed LED's
// spot on the canvas and sends each device its colors. A still effect is
// sent once per change rather than every frame.
class Engine : public QObject {
    Q_OBJECT

public:
    struct Dot {
        QPointF pos;       // on the canvas, in canvas units
        float radius = 2;  // how big to draw it, in canvas units
        quint32 seed = 0;
        int device = -1;
        int led = -1;      // in the device's LED list
        int piece = -1;    // in the document's pieces
        bool controlled = true;
        Rgb color;
    };

    static constexpr int FrameMs = 33;

    explicit Engine(OpenRgbClient *client, QObject *parent = nullptr);

    // Rebuilds the LED map from the document and the client's devices.
    void rebuild(const Document &document, const QStringList &keys);
    void setEffect(const QString &id, const QVariantMap &params, const QVector<QColor> &palette);
    void setBrightness(int percent);
    void setLightsOn(bool on);
    // The window is up: keep frames coming for the previews.
    void setPreviewing(bool previewing);
    // Flashes a piece's LEDs white for a moment, to find it in the case.
    void identify(int piece);

    // Takes over the devices the document lets Lumen drive, and hands back
    // the others in their own modes. Returns the modes it found the devices
    // in, by device key, so the document can remember them.
    QHash<QString, QString> takeControl(const Document &document, const QStringList &keys);
    // Hands every device back in the mode the document remembers.
    void releaseAll(const Document &document, const QStringList &keys);
    // Puts one device in what its settings ask for once Lumen lets go.
    void handBack(int device, const DeviceSettings &settings);

    const QVector<Dot> &dots() const { return m_dots; }
    float time() const { return float(m_clock.elapsed()) / 1000.f; }
    bool running() const { return m_timer.isActive(); }
    int framesSent() const { return m_framesSent; }

signals:
    // A frame was computed: previews redraw.
    void frame();

private:
    void tick();
    void schedule();
    void updateTimer();
    bool driving() const;

    OpenRgbClient *m_client;
    std::unique_ptr<Effect> m_effect;
    QVector<Dot> m_dots;
    QVector<QVector<quint32>> m_buffers;
    QVector<QVector<quint32>> m_sent;
    QSet<int> m_controlled;
    QElapsedTimer m_clock;
    QTimer m_timer;
    bool m_tickQueued = false;
    float m_brightness = 1;
    bool m_lightsOn = true;
    bool m_previewing = false;
    int m_identify = -1;
    qint64 m_identifyUntil = 0;
    int m_framesSent = 0;
};
