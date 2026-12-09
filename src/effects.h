#pragma once

#include <QColor>
#include <QList>
#include <QStringList>
#include <QVariantMap>
#include <QVector>
#include <memory>

struct Rgb {
    float r = 0, g = 0, b = 0;
};

struct EffectParam {
    enum Type { Number, Angle, Color };
    QString key;
    Type type = Number;
    double min = 0;
    double max = 100;
    QVariant value; // the default
};

// One lighting effect: a color for every point of the canvas at every
// moment. The canvas runs from 0 to Effects::Aspect across and 0 to 1 down,
// so a circle stays round. The same function lights the real LEDs, the
// canvas preview, and the gallery's thumbnails.
class Effect {
public:
    virtual ~Effect() = default;
    // Takes new settings or a new desktop palette; never called per frame.
    virtual void configure(const QVariantMap &params, const QVector<QColor> &palette) = 0;
    // False when the picture never changes, so nothing needs redrawing.
    virtual bool animated() const { return true; }
    // seed is stable per LED (and per preview pixel), for effects that give
    // each light its own life, like twinkling stars.
    virtual Rgb sample(float x, float y, float t, quint32 seed) const = 0;
};

namespace Effects {

constexpr float Aspect = 1.6f;

QStringList ids();
bool exists(const QString &id);
QList<EffectParam> params(const QString &id);
QVariantMap defaults(const QString &id);
// Fills in what a saved set of settings lacks and drops what the effect
// doesn't have, clamping numbers into range.
QVariantMap sanitize(const QString &id, const QVariantMap &values);
std::unique_ptr<Effect> make(const QString &id);

Rgb hsv(float hue, float saturation, float value);
Rgb rgb(const QColor &color);

} // namespace Effects
