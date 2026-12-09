#include "paintitems.h"

#include <QPainter>
#include <QPainterPath>
#include <QQmlEngine>
#include <QRadialGradient>
#include <cmath>

#include "backend.h"

namespace {

// LEDs are far brighter than a screen; a dim LED still reads as lit in the
// room, so the preview lifts the dark end the way eyes do.
QColor display(const Rgb &c, qreal alpha = 1) {
    auto lift = [](float v) { return std::sqrt(qBound(0.f, v, 1.f)); };
    return QColor::fromRgbF(lift(c.r), lift(c.g), lift(c.b), float(alpha));
}

} // namespace

LedCanvas::LedCanvas(QQuickItem *parent) : QQuickPaintedItem(parent) { setAntialiasing(true); }

QObject *LedCanvas::source() const { return m_backend; }

void LedCanvas::setSource(QObject *object) {
    auto *backend = qobject_cast<Backend *>(object);
    if (backend == m_backend)
        return;
    if (m_backend)
        disconnect(m_backend->engine(), nullptr, this, nullptr);
    m_backend = backend;
    if (m_backend)
        connect(m_backend->engine(), &Engine::frame, this, [this] { update(); });
    emit sourceChanged();
    update();
}

void LedCanvas::paint(QPainter *painter) {
    if (!m_backend)
        return;
    const QVector<Engine::Dot> &dots = m_backend->engine()->dots();
    const qreal s = width() / Layout::CanvasWidth;
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);

    // The glow first, added together as light is, then the LEDs over it.
    painter->setCompositionMode(QPainter::CompositionMode_Plus);
    for (const Engine::Dot &dot : dots) {
        const float level = std::max({dot.color.r, dot.color.g, dot.color.b});
        if (level < 0.02f)
            continue;
        const QPointF c = dot.pos * s;
        const qreal r = std::max(1.5, dot.radius * s) * 3.4;
        QRadialGradient glow(c, r);
        glow.setColorAt(0, display(dot.color, dot.controlled ? 0.55 : 0.15));
        glow.setColorAt(1, Qt::transparent);
        painter->setBrush(glow);
        painter->drawEllipse(c, r, r);
    }

    painter->setCompositionMode(QPainter::CompositionMode_SourceOver);
    for (const Engine::Dot &dot : dots) {
        const QPointF c = dot.pos * s;
        const qreal r = std::max(1.5, dot.radius * s);
        painter->setOpacity(dot.controlled ? 1.0 : 0.35);
        painter->setBrush(QColor(18, 18, 22));
        painter->drawEllipse(c, r, r);
        painter->setBrush(display(dot.color));
        painter->drawEllipse(c, r * 0.82, r * 0.82);
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(QColor(255, 255, 255, 40), 1));
        painter->drawEllipse(c, r, r);
        painter->setPen(Qt::NoPen);
    }
    painter->setOpacity(1);
}

EffectView::EffectView(QQuickItem *parent) : QQuickPaintedItem(parent) {
    connect(this, &QQuickItem::visibleChanged, this, [this] {
        if (isVisible())
            render();
    });
}

EffectView::~EffectView() = default;

QObject *EffectView::source() const { return m_backend; }

void EffectView::setSource(QObject *object) {
    auto *backend = qobject_cast<Backend *>(object);
    if (backend == m_backend)
        return;
    if (m_backend) {
        disconnect(m_backend->engine(), nullptr, this, nullptr);
        disconnect(m_backend, nullptr, this, nullptr);
    }
    m_backend = backend;
    if (m_backend) {
        connect(m_backend->engine(), &Engine::frame, this, [this] {
            if (m_animated && isVisible())
                render();
        });
        connect(m_backend, &Backend::paletteChanged, this, &EffectView::reconfigure);
    }
    emit sourceChanged();
    reconfigure();
}

void EffectView::setEffect(const QString &id) {
    if (id == m_effectId)
        return;
    m_effectId = id;
    m_effect = Effects::make(id);
    emit effectChanged();
    reconfigure();
}

void EffectView::setParams(const QVariantMap &params) {
    if (params == m_params)
        return;
    m_params = params;
    emit paramsChanged();
    reconfigure();
}

void EffectView::setAnimated(bool animated) {
    if (animated == m_animated)
        return;
    m_animated = animated;
    emit animatedChanged();
}

void EffectView::setResolution(const QSize &size) {
    if (size == m_resolution || size.isEmpty())
        return;
    m_resolution = size;
    emit resolutionChanged();
    render();
}

void EffectView::setRadius(qreal radius) {
    if (qFuzzyCompare(radius, m_radius))
        return;
    m_radius = radius;
    emit radiusChanged();
    update();
}

void EffectView::reconfigure() {
    if (!m_effect)
        return;
    m_effect->configure(Effects::sanitize(m_effectId, m_params), m_backend ? m_backend->palette() : QVector<QColor>{});
    render();
}

void EffectView::render() {
    if (!m_effect || !isVisible())
        return;
    const int w = m_resolution.width(), h = m_resolution.height();
    if (m_image.size() != m_resolution)
        m_image = QImage(m_resolution, QImage::Format_RGB32);
    if (m_animated && m_backend)
        m_time = m_backend->engine()->time();
    const float t = m_time;
    for (int y = 0; y < h; ++y) {
        auto *line = reinterpret_cast<QRgb *>(m_image.scanLine(y));
        const float v = (y + 0.5f) / h;
        for (int x = 0; x < w; ++x) {
            const Rgb c = m_effect->sample((x + 0.5f) / w * Effects::Aspect, v, t, quint32(y * w + x) * 2654435761U);
            line[x] = qRgb(qBound(0, int(c.r * 255.f), 255), qBound(0, int(c.g * 255.f), 255),
                           qBound(0, int(c.b * 255.f), 255));
        }
    }
    update();
}

void EffectView::paint(QPainter *painter) {
    if (m_image.isNull())
        return;
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->setRenderHint(QPainter::Antialiasing);
    if (m_radius > 0) {
        QPainterPath clip;
        clip.addRoundedRect(QRectF(0, 0, width(), height()), m_radius, m_radius);
        painter->setClipPath(clip);
    }
    painter->drawImage(QRectF(0, 0, width(), height()), m_image);
}

void registerQmlTypes() {
    qmlRegisterType<LedCanvas>("Lumen", 1, 0, "LedCanvas");
    qmlRegisterType<EffectView>("Lumen", 1, 0, "EffectView");
}
