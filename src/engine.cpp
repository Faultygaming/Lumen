#include "engine.h"

#include <QtMath>
#include <cmath>

#include "openrgbclient.h"

namespace {

quint32 pack(const Rgb &c, float scale) {
    auto channel = [scale](float v) { return qBound(0, int(std::lround(v * scale * 255.f)), 255); };
    return OpenRgb::color(channel(c.r), channel(c.g), channel(c.b));
}

// How big to draw a piece's LEDs: a little under half the room each has.
float dotRadius(const Piece &piece, int count, const OpenRgb::Zone *zone) {
    const int n = qMax(1, count);
    double room = 0;
    switch (piece.shape) {
    case Piece::Strip: room = qMin(piece.w / n, piece.h * 1.2); break;
    case Piece::Ring: room = M_PI * (piece.w + piece.h) / 2 * 0.8 / n; break;
    case Piece::Grid:
        if (zone && zone->hasMatrix())
            room = qMin(piece.w / zone->matrixWidth, piece.h / zone->matrixHeight);
        else
            room = std::sqrt(piece.w * piece.h / n);
        break;
    case Piece::Dot: room = qMin(piece.w, piece.h) * 0.8; break;
    }
    return float(qBound(0.6, room * 0.42, 3.2));
}

} // namespace

Engine::Engine(OpenRgbClient *client, QObject *parent) : QObject(parent), m_client(client) {
    m_clock.start();
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.setInterval(FrameMs);
    connect(&m_timer, &QTimer::timeout, this, &Engine::tick);
}

void Engine::rebuild(const Document &document, const QStringList &keys) {
    const QVector<OpenRgb::Device> &devices = m_client->devices();
    m_dots.clear();
    m_buffers = QVector<QVector<quint32>>(devices.size());
    for (int d = 0; d < devices.size(); ++d)
        m_buffers[d] = QVector<quint32>(devices[d].ledCount(), 0);
    if (m_sent.size() != devices.size())
        m_sent = QVector<QVector<quint32>>(devices.size());

    for (int p = 0; p < document.pieces.size(); ++p) {
        const Piece &piece = document.pieces[p];
        const int d = int(keys.indexOf(piece.device));
        if (!piece.placed || d < 0 || devices[d].name.isEmpty())
            continue;
        const OpenRgb::Device &device = devices[d];
        int z = -1;
        for (int i = 0; i < device.zones.size(); ++i) {
            if (device.zones[i].name == piece.zone) {
                z = i;
                break;
            }
        }
        if (z < 0)
            continue;
        const OpenRgb::Zone &zone = device.zones[z];
        // A component's LEDs follow those of the components before it in
        // the chain.
        int first = device.zoneStart(z);
        if (piece.component >= 0) {
            for (const Piece &other : document.pieces) {
                if (other.device == piece.device && other.zone == piece.zone && other.component >= 0
                    && other.component < piece.component)
                    first += other.leds;
            }
        }
        const int end = device.zoneStart(z) + int(zone.ledsCount);
        const QVector<Layout::LocalLed> leds = Layout::localLeds(piece, &zone);
        const float radius = dotRadius(piece, int(leds.size()), &zone);
        for (const Layout::LocalLed &led : leds) {
            const int index = first + led.index;
            if (index >= end)
                continue;
            Dot dot;
            dot.pos = Layout::toCanvas(piece, led.pos);
            dot.radius = radius;
            dot.seed = quint32(d) * 7919U + quint32(index) * 104729U + 1;
            dot.device = d;
            dot.led = index;
            dot.piece = p;
            m_dots << dot;
        }
    }
    schedule();
}

QHash<QString, QString> Engine::takeControl(const Document &document, const QStringList &keys) {
    QHash<QString, QString> found;
    const QVector<OpenRgb::Device> &devices = m_client->devices();
    m_controlled.clear();
    for (int d = 0; d < devices.size(); ++d) {
        const OpenRgb::Device &device = devices[d];
        const int direct = device.directMode();
        if (device.name.isEmpty() || direct < 0)
            continue;
        const QString key = keys.value(d);
        const DeviceSettings settings = document.devices.value(key);
        if (settings.enabled) {
            if (device.activeMode != direct && device.activeMode >= 0 && device.activeMode < device.modes.size())
                found.insert(key, device.modes[device.activeMode].name);
            m_client->setCustomMode(d);
            m_controlled.insert(d);
        } else if (device.activeMode == direct) {
            handBack(d, settings);
        }
    }
    // Whatever was sent before went to a device that may since have changed.
    m_sent = QVector<QVector<quint32>>(devices.size());
    updateTimer();
    schedule();
    return found;
}

// Some controllers can't report the mode they were in, so OpenRGB says
// Direct and there is nothing to go back to: the quit setting decides.
void Engine::handBack(int d, const DeviceSettings &settings) {
    const OpenRgb::Device &device = m_client->devices()[d];
    const int direct = device.directMode();
    auto find = [&](const QString &name) {
        for (int m = 0; m < device.modes.size(); ++m) {
            if (m != direct && device.modes[m].name.compare(name, Qt::CaseInsensitive) == 0)
                return m;
        }
        return -1;
    };
    QString target = settings.restoreMode;
    if (settings.quitMode == "keep") {
        target.clear();
    } else if (settings.quitMode == "off") {
        const int off = find("Off");
        if (off >= 0)
            m_client->restoreMode(d, off);
        else
            m_client->updateLeds(d, QVector<quint32>(device.ledCount(), 0));
        return;
    } else if (settings.quitMode.startsWith("mode:")) {
        target = settings.quitMode.mid(5);
    }
    if (const int m = target.isEmpty() ? -1 : find(target); m >= 0)
        m_client->restoreMode(d, m);
}

void Engine::releaseAll(const Document &document, const QStringList &keys) {
    const QVector<OpenRgb::Device> &devices = m_client->devices();
    for (int d : std::as_const(m_controlled)) {
        if (d < devices.size())
            handBack(d, document.devices.value(keys.value(d)));
    }
    m_controlled.clear();
    updateTimer();
}

void Engine::setEffect(const QString &id, const QVariantMap &params, const QVector<QColor> &palette) {
    m_effect = Effects::make(id);
    if (m_effect)
        m_effect->configure(Effects::sanitize(id, params), palette);
    updateTimer();
    schedule();
}

void Engine::setBrightness(int percent) {
    // Squared, so the slider's middle looks like half as bright, not nearly
    // as bright as the top.
    const float level = qBound(0, percent, 100) / 100.f;
    m_brightness = level * level;
    schedule();
}

void Engine::setLightsOn(bool on) {
    m_lightsOn = on;
    updateTimer();
    schedule();
}

void Engine::setPreviewing(bool previewing) {
    m_previewing = previewing;
    updateTimer();
    schedule();
}

void Engine::identify(int piece) {
    m_identify = piece;
    m_identifyUntil = m_clock.elapsed() + 2500;
    updateTimer();
    schedule();
}

bool Engine::driving() const { return m_lightsOn && !m_controlled.isEmpty(); }

void Engine::updateTimer() {
    const bool animated = m_effect && m_effect->animated();
    const bool identifying = m_identify >= 0 && m_clock.elapsed() < m_identifyUntil;
    const bool needed = identifying || m_previewing || (animated && driving());
    if (needed && !m_timer.isActive())
        m_timer.start();
    else if (!needed && m_timer.isActive())
        m_timer.stop();
}

// One frame soon, for a change while the timer is off.
void Engine::schedule() {
    if (m_timer.isActive() || m_tickQueued)
        return;
    m_tickQueued = true;
    QTimer::singleShot(0, this, [this] {
        m_tickQueued = false;
        tick();
    });
}

void Engine::tick() {
    const float t = time();
    const bool identifying = m_identify >= 0 && m_clock.elapsed() < m_identifyUntil;
    if (!identifying)
        m_identify = -1;
    const bool flashOn = int(t * 6) % 2 == 0;

    for (QVector<quint32> &buffer : m_buffers)
        buffer.fill(0);
    for (Dot &dot : m_dots) {
        Rgb color = m_effect && m_lightsOn ? m_effect->sample(dot.pos.x() / Layout::CanvasHeight,
                                                              dot.pos.y() / Layout::CanvasHeight, t, dot.seed)
                                           : Rgb{};
        color = {color.r * m_brightness, color.g * m_brightness, color.b * m_brightness};
        if (dot.piece == m_identify)
            color = flashOn ? Rgb{1, 1, 1} : Rgb{};
        dot.color = color;
        dot.controlled = m_controlled.contains(dot.device);
        if (dot.controlled && dot.device < m_buffers.size() && dot.led < m_buffers[dot.device].size())
            m_buffers[dot.device][dot.led] = pack(color, 1.f);
    }

    for (int d : std::as_const(m_controlled)) {
        if (d >= m_buffers.size() || m_buffers[d].isEmpty() || m_buffers[d] == m_sent.value(d))
            continue;
        // Skip a frame rather than pile them up behind a slow device.
        if (m_client->congested())
            break;
        m_client->updateLeds(d, m_buffers[d]);
        m_sent[d] = m_buffers[d];
        ++m_framesSent;
    }
    updateTimer();
    emit frame();
}
