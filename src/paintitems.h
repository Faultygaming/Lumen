#pragma once

#include <QImage>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QVariantMap>
#include <memory>

class Backend;
class Effect;

// The LEDs on the canvas, each drawn in the color it shows right now, with a
// glow. Fills its item with the whole canvas.
class LedCanvas : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QObject *source READ source WRITE setSource NOTIFY sourceChanged)

public:
    explicit LedCanvas(QQuickItem *parent = nullptr);

    QObject *source() const;
    void setSource(QObject *source);
    void paint(QPainter *painter) override;

signals:
    void sourceChanged();

private:
    QPointer<Backend> m_backend;
};

// An effect drawn over a whole rectangle at low resolution, smoothed: the
// canvas's backdrop and the gallery's thumbnails.
class EffectView : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QObject *source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QString effect READ effect WRITE setEffect NOTIFY effectChanged)
    Q_PROPERTY(QVariantMap params READ params WRITE setParams NOTIFY paramsChanged)
    Q_PROPERTY(bool animated READ animated WRITE setAnimated NOTIFY animatedChanged)
    Q_PROPERTY(QSize resolution READ resolution WRITE setResolution NOTIFY resolutionChanged)
    Q_PROPERTY(qreal radius READ radius WRITE setRadius NOTIFY radiusChanged)

public:
    explicit EffectView(QQuickItem *parent = nullptr);
    ~EffectView() override;

    QObject *source() const;
    void setSource(QObject *source);
    QString effect() const { return m_effectId; }
    void setEffect(const QString &id);
    QVariantMap params() const { return m_params; }
    void setParams(const QVariantMap &params);
    bool animated() const { return m_animated; }
    void setAnimated(bool animated);
    QSize resolution() const { return m_resolution; }
    void setResolution(const QSize &size);
    qreal radius() const { return m_radius; }
    void setRadius(qreal radius);

    void paint(QPainter *painter) override;

signals:
    void sourceChanged();
    void effectChanged();
    void paramsChanged();
    void animatedChanged();
    void resolutionChanged();
    void radiusChanged();

private:
    void reconfigure();
    void render();

    QPointer<Backend> m_backend;
    QString m_effectId;
    QVariantMap m_params;
    bool m_animated = false;
    QSize m_resolution{96, 60};
    qreal m_radius = 0;
    // Where a still preview stops: a moment that shows the effect well,
    // rather than the dark start of a pulse.
    float m_time = 2.0f;
    std::unique_ptr<Effect> m_effect;
    QImage m_image;
};

// Makes LedCanvas and EffectView available to QML as `import Lumen`.
void registerQmlTypes();
