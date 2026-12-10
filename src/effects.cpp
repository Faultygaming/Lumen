#include "effects.h"
#include "screenfeed.h"

#include <QtMath>
#include <cmath>
#include <functional>

namespace Effects {

namespace {

constexpr float Tau = 6.28318530718f;

float fract(float v) { return v - std::floor(v); }
float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
Rgb mix(const Rgb &a, const Rgb &b, float k) {
    return {a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k};
}
Rgb scale(const Rgb &c, float k) { return {c.r * k, c.g * k, c.b * k}; }

float hashFloat(quint32 h) {
    h ^= h >> 16;
    h *= 0x7feb352dU;
    h ^= h >> 15;
    h *= 0x846ca68bU;
    h ^= h >> 16;
    return float(h & 0xFFFFFF) / float(0x1000000);
}

float lattice(int x, int y) { return hashFloat(quint32(x) * 73856093U ^ quint32(y) * 19349663U); }

// Smooth value noise, then three octaves of it.
float noise(float x, float y) {
    const int ix = int(std::floor(x)), iy = int(std::floor(y));
    const float fx = x - float(ix), fy = y - float(iy);
    const float ux = fx * fx * (3 - 2 * fx), uy = fy * fy * (3 - 2 * fy);
    const float a = lattice(ix, iy), b = lattice(ix + 1, iy);
    const float c = lattice(ix, iy + 1), d = lattice(ix + 1, iy + 1);
    return a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy;
}
float fbm(float x, float y) { return noise(x, y) * 0.55f + noise(x * 2.1f, y * 2.1f) * 0.3f + noise(x * 4.3f, y * 4.3f) * 0.15f; }

// A smooth loop through colors: position 0 and 1 are the first color.
Rgb cycle(const QVector<Rgb> &colors, float position) {
    if (colors.isEmpty())
        return {};
    const float p = fract(position) * float(colors.size());
    const int i = int(p) % colors.size();
    const float k = 0.5f - 0.5f * std::cos((p - std::floor(p)) * float(M_PI));
    return mix(colors[i], colors[(i + 1) % colors.size()], k);
}

// Where a point falls along a direction, 0 at one edge of the canvas and 1
// at the other.
struct Direction {
    float dx = 1, dy = 0, low = 0, span = 1;
    void set(double degrees) {
        const float a = float(qDegreesToRadians(degrees));
        dx = std::cos(a);
        dy = std::sin(a);
        float lo = 1e9f, hi = -1e9f;
        for (float cx : {0.f, Aspect}) {
            for (float cy : {0.f, 1.f}) {
                const float p = cx * dx + cy * dy;
                lo = std::min(lo, p);
                hi = std::max(hi, p);
            }
        }
        low = lo;
        span = std::max(hi - lo, 1e-3f);
    }
    float at(float x, float y) const { return (x * dx + y * dy - low) / span; }
};

float number(const QVariantMap &p, const char *key) { return float(p.value(key).toDouble()); }
Rgb color(const QVariantMap &p, const char *key) { return rgb(QColor(p.value(key).toString())); }
// A 0-100 speed as a rate, zero when the speed is.
float rate(const QVariantMap &p, float fastest) { return number(p, "speed") / 100.f * fastest; }

// The picture on the monitor, carried out past its edges: each LED takes
// the color of the screen nearest to it. Inside the frame (a strip on the
// back of the monitor) an LED takes the picture at that spot; outside, the
// nearest edge, read from as far in as the reach says.
class ScreenGlow : public Effect {
    float m_reach = 0.12f;
    float m_saturation = 0.3f;
    float m_floor = 0;

    // A stand-in while nothing is captured, so the gallery and the canvas
    // show what the effect does: a dusk sky over dark hills.
    static Rgb standIn(float u, float v, float t) {
        const Rgb sky = mix({0.08f, 0.1f, 0.45f}, {1.f, 0.45f, 0.15f}, clamp01(v / 0.62f));
        const float sunX = 0.68f + 0.04f * std::sin(t * 0.2f), sunY = 0.46f;
        const float sun = clamp01(1.f - std::hypot((u - sunX) * 1.7f, v - sunY) / 0.12f);
        const Rgb lit = mix(sky, {1.f, 0.85f, 0.4f}, sun);
        const float hill = 0.62f + 0.06f * std::sin(u * 7.f + 1.f);
        return v > hill ? mix({0.05f, 0.25f, 0.2f}, {0.02f, 0.08f, 0.1f}, clamp01((v - hill) / 0.3f)) : lit;
    }

public:
    void configure(const QVariantMap &p, const QVector<QColor> &) override {
        m_reach = number(p, "reach") / 100.f;
        m_saturation = number(p, "saturation") / 100.f;
        m_floor = number(p, "floor") / 100.f;
    }
    Rgb sample(float x, float y, float t, quint32) const override {
        const ScreenFeed &feed = ScreenFeed::instance();
        const QRectF frame = feed.frame();
        const float w = std::max(float(frame.width()), 1e-3f), h = std::max(float(frame.height()), 1e-3f);
        float u = (x - float(frame.x())) / w;
        float v = (y - float(frame.y())) / h;
        // Outside the frame, step in from the nearest edge by half the reach:
        // the grid is already a blur, so one look there stands for the band.
        const float in = m_reach / 2;
        if (u < 0) u = in; else if (u > 1) u = 1 - in;
        if (v < 0) v = in; else if (v > 1) v = 1 - in;
        Rgb c = feed.live() ? feed.live()->at(u, v) : standIn(u, v, t);
        const float gray = c.r * 0.299f + c.g * 0.587f + c.b * 0.114f;
        const float boost = 1 + m_saturation;
        c = {clamp01(gray + (c.r - gray) * boost), clamp01(gray + (c.g - gray) * boost),
             clamp01(gray + (c.b - gray) * boost)};
        return {m_floor + c.r * (1 - m_floor), m_floor + c.g * (1 - m_floor), m_floor + c.b * (1 - m_floor)};
    }
};

class Solid : public Effect {
    Rgb m_color;

public:
    void configure(const QVariantMap &p, const QVector<QColor> &) override { m_color = color(p, "color"); }
    bool animated() const override { return false; }
    Rgb sample(float, float, float, quint32) const override { return m_color; }
};

class RainbowWave : public Effect {
    Direction m_dir;
    float m_rate = 0, m_length = 1;

public:
    void configure(const QVariantMap &p, const QVector<QColor> &) override {
        m_dir.set(number(p, "angle"));
        m_rate = rate(p, 1.2f);
        m_length = 0.25f + number(p, "width") / 100.f * 2.75f;
    }
    Rgb sample(float x, float y, float t, quint32) const override {
        return hsv(fract((x * m_dir.dx + y * m_dir.dy) / m_length - t * m_rate), 1, 1);
    }
};

class Spiral : public Effect {
    float m_rate = 0, m_twist = 0;

public:
    void configure(const QVariantMap &p, const QVector<QColor> &) override {
        m_rate = rate(p, 0.8f);
        m_twist = number(p, "twist") / 100.f * 4.f;
    }
    Rgb sample(float x, float y, float t, quint32) const override {
        const float dx = x - Aspect / 2, dy = y - 0.5f;
        const float angle = std::atan2(dy, dx) / Tau;
        return hsv(fract(angle + std::sqrt(dx * dx + dy * dy) * m_twist - t * m_rate), 1, 1);
    }
};

class Gradient : public Effect {
    Rgb m_a, m_b;
    Direction m_dir;
    float m_rate = 0;

public:
    void configure(const QVariantMap &p, const QVector<QColor> &) override {
        m_a = color(p, "colorA");
        m_b = color(p, "colorB");
        m_dir.set(number(p, "angle"));
        m_rate = rate(p, 0.6f);
    }
    bool animated() const override { return m_rate > 0; }
    Rgb sample(float x, float y, float t, quint32) const override {
        // Still, the gradient runs once from A to B; moving, it sweeps back
        // and forth without a seam.
        const float k = 0.5f - 0.5f * std::cos(float(M_PI) * (m_dir.at(x, y) + t * m_rate));
        return mix(m_a, m_b, k);
    }
};

class Breathing : public Effect {
    Rgb m_color;
    float m_rate = 0;

public:
    void configure(const QVariantMap &p, const QVector<QColor> &) override {
        m_color = color(p, "color");
        m_rate = 0.05f + rate(p, 0.6f);
    }
    Rgb sample(float, float, float t, quint32) const override {
        const float k = 0.5f - 0.5f * std::cos(Tau * t * m_rate);
        return scale(m_color, 0.03f + 0.97f * std::pow(k, 1.6f));
    }
};

class ColorCycle : public Effect {
    float m_rate = 0, m_saturation = 1;

public:
    void configure(const QVariantMap &p, const QVector<QColor> &) override {
        m_rate = rate(p, 0.25f);
        m_saturation = number(p, "saturation") / 100.f;
    }
    Rgb sample(float, float, float t, quint32) const override { return hsv(fract(t * m_rate), m_saturation, 1); }
};

class Ripples : public Effect {
    Rgb m_color, m_background;
    float m_rate = 0, m_rings = 1;

public:
    void configure(const QVariantMap &p, const QVector<QColor> &) override {
        m_color = color(p, "color");
        m_background = color(p, "background");
        m_rate = rate(p, 1.2f);
        m_rings = 1.f + number(p, "rings") / 100.f * 7.f;
    }
    Rgb sample(float x, float y, float t, quint32) const override {
        const float dx = x - Aspect / 2, dy = y - 0.5f;
        const float wave = 0.5f + 0.5f * std::cos(Tau * (std::sqrt(dx * dx + dy * dy) * m_rings - t * m_rate));
        return mix(m_background, m_color, std::pow(wave, 6.f));
    }
};

class Starfield : public Effect {
    Rgb m_color, m_background;
    float m_rate = 0, m_window = 0.2f;

public:
    void configure(const QVariantMap &p, const QVector<QColor> &) override {
        m_color = color(p, "color");
        m_background = color(p, "background");
        m_rate = 0.05f + rate(p, 0.6f);
        m_window = 0.06f + number(p, "density") / 100.f * 0.5f;
    }
    Rgb sample(float, float, float t, quint32 seed) const override {
        // Each light twinkles on its own clock: its own phase and pace.
        const float phase = hashFloat(seed), pace = 0.6f + hashFloat(seed * 2654435761U + 1) * 0.8f;
        const float local = fract(t * m_rate * pace + phase);
        const float star = local < m_window ? std::sin(float(M_PI) * local / m_window) : 0.f;
        return mix(m_background, m_color, star * star);
    }
};

class Aurora : public Effect {
    QVector<Rgb> m_colors;
    float m_rate = 0;

public:
    void configure(const QVariantMap &p, const QVector<QColor> &) override {
        m_colors = {color(p, "colorA"), color(p, "colorB"), color(p, "colorC")};
        m_rate = 0.05f + rate(p, 1.2f);
    }
    Rgb sample(float x, float y, float t, quint32) const override {
        const float s = t * m_rate;
        const float dx = x - Aspect / 2, dy = y - 0.5f;
        const float n = std::sin(x * 3.1f + s * 0.9f) + std::sin(y * 5.3f - s * 0.7f)
                        + std::sin(x * 2.3f + y * 3.7f + s * 0.6f) + std::sin(std::sqrt(dx * dx + dy * dy) * 6.f - s);
        return cycle(m_colors, n * 0.12f + s * 0.04f);
    }
};

class Fire : public Effect {
    float m_rate = 0, m_height = 0.5f;

public:
    void configure(const QVariantMap &p, const QVector<QColor> &) override {
        m_rate = 0.1f + rate(p, 2.5f);
        m_height = 0.2f + number(p, "height") / 100.f * 0.8f;
    }
    Rgb sample(float x, float y, float t, quint32) const override {
        // Hot at the bottom edge, cooling upward, with noise rising through it.
        const float rise = (y - (1.f - m_height)) / m_height;
        const float heat = clamp01(rise * 1.05f + (fbm(x * 3.5f, y * 3.f + t * m_rate) - 0.5f) * 1.1f);
        static const Rgb stops[] = {{0, 0, 0}, {0.45f, 0.02f, 0}, {1, 0.2f, 0}, {1, 0.55f, 0.02f}, {1, 0.92f, 0.55f}};
        const float p = heat * 4.f;
        const int i = std::min(int(p), 3);
        return mix(stops[i], stops[i + 1], p - float(i));
    }
};

class Scanner : public Effect {
    Rgb m_color, m_background;
    Direction m_dir;
    float m_rate = 0, m_width = 0.1f;

public:
    void configure(const QVariantMap &p, const QVector<QColor> &) override {
        m_color = color(p, "color");
        m_background = color(p, "background");
        m_dir.set(number(p, "angle"));
        m_rate = 0.1f + rate(p, 3.f);
        m_width = 0.03f + number(p, "width") / 100.f * 0.3f;
    }
    Rgb sample(float x, float y, float t, quint32) const override {
        const float center = 0.5f + 0.56f * std::sin(t * m_rate);
        const float d = (m_dir.at(x, y) - center) / m_width;
        return mix(m_background, m_color, std::exp(-d * d));
    }
};

class DesktopTheme : public Effect {
    QVector<Rgb> m_colors;
    float m_rate = 0;

public:
    void configure(const QVariantMap &p, const QVector<QColor> &palette) override {
        m_colors.clear();
        for (const QColor &c : palette)
            m_colors << rgb(c);
        if (m_colors.isEmpty())
            m_colors << rgb(QColor("#ffd60a"));
        m_rate = rate(p, 0.25f);
    }
    bool animated() const override { return m_rate > 0; }
    Rgb sample(float x, float y, float t, quint32) const override {
        const float flow = x / Aspect * 0.75f + y * 0.25f + 0.06f * std::sin(y * 4.f + t * m_rate * 4.f);
        return cycle(m_colors, flow * 0.9f + t * m_rate);
    }
};

struct Entry {
    QString id;
    QList<EffectParam> params;
    std::function<std::unique_ptr<Effect>()> make;
};

EffectParam num(const char *key, double value) { return {key, EffectParam::Number, 0, 100, value}; }
EffectParam angle(const char *key, double value) { return {key, EffectParam::Angle, 0, 359, value}; }
EffectParam col(const char *key, const char *value) { return {key, EffectParam::Color, 0, 0, QString(value)}; }

template <typename T> std::function<std::unique_ptr<Effect>()> factory() {
    return [] { return std::make_unique<T>(); };
}

// The gallery's order.
const QList<Entry> &registry() {
    static const QList<Entry> entries = {
        {"rainbow", {num("speed", 40), angle("angle", 0), num("width", 45)}, factory<RainbowWave>()},
        {"theme", {num("speed", 25)}, factory<DesktopTheme>()},
        {"aurora", {col("colorA", "#00ffa3"), col("colorB", "#7b2ff7"), col("colorC", "#00b3ff"), num("speed", 35)},
         factory<Aurora>()},
        {"gradient", {col("colorA", "#ff2d95"), col("colorB", "#2de2ff"), angle("angle", 0), num("speed", 20)},
         factory<Gradient>()},
        {"spiral", {num("speed", 35), num("twist", 30)}, factory<Spiral>()},
        {"fire", {num("speed", 45), num("height", 60)}, factory<Fire>()},
        {"ripples", {col("color", "#38bdf8"), col("background", "#05070d"), num("speed", 40), num("rings", 35)},
         factory<Ripples>()},
        {"stars", {col("color", "#ffffff"), col("background", "#0b1030"), num("speed", 35), num("density", 35)},
         factory<Starfield>()},
        {"scanner",
         {col("color", "#ff1a1a"), col("background", "#000000"), angle("angle", 0), num("speed", 40), num("width", 25)},
         factory<Scanner>()},
        {"breathing", {col("color", "#ff3355"), num("speed", 30)}, factory<Breathing>()},
        {"cycle", {num("speed", 30), num("saturation", 100)}, factory<ColorCycle>()},
        {"solid", {col("color", "#4f7cff")}, factory<Solid>()},
        {"screen",
         {{"reach", EffectParam::Number, 5, 30, 12},
          {"smoothing", EffectParam::Number, 0, 500, 150},
          {"saturation", EffectParam::Number, 0, 100, 30},
          {"floor", EffectParam::Number, 0, 30, 0}},
         factory<ScreenGlow>()},
    };
    return entries;
}

const Entry *find(const QString &id) {
    for (const Entry &entry : registry()) {
        if (entry.id == id)
            return &entry;
    }
    return nullptr;
}

} // namespace

QStringList ids() {
    QStringList list;
    for (const Entry &entry : registry())
        list << entry.id;
    return list;
}

bool exists(const QString &id) { return find(id) != nullptr; }

QList<EffectParam> params(const QString &id) {
    const Entry *entry = find(id);
    return entry ? entry->params : QList<EffectParam>{};
}

QVariantMap defaults(const QString &id) {
    QVariantMap values;
    for (const EffectParam &param : params(id))
        values.insert(param.key, param.value);
    return values;
}

QVariantMap sanitize(const QString &id, const QVariantMap &values) {
    QVariantMap clean;
    for (const EffectParam &param : params(id)) {
        const QVariant value = values.value(param.key);
        if (param.type == EffectParam::Color) {
            const QColor c(value.toString());
            clean.insert(param.key, c.isValid() ? c.name() : param.value);
        } else {
            bool ok = false;
            const double number = value.toDouble(&ok);
            clean.insert(param.key, ok ? qBound(param.min, number, param.max) : param.value);
        }
    }
    return clean;
}

std::unique_ptr<Effect> make(const QString &id) {
    const Entry *entry = find(id);
    return entry ? entry->make() : nullptr;
}

Rgb hsv(float hue, float saturation, float value) {
    const float h = fract(hue) * 6.f;
    const int i = int(h);
    const float f = h - float(i);
    const float p = value * (1 - saturation), q = value * (1 - saturation * f), t = value * (1 - saturation * (1 - f));
    switch (i) {
    case 0: return {value, t, p};
    case 1: return {q, value, p};
    case 2: return {p, value, t};
    case 3: return {p, q, value};
    case 4: return {t, p, value};
    default: return {value, p, q};
    }
}

Rgb rgb(const QColor &color) { return {float(color.redF()), float(color.greenF()), float(color.blueF())}; }

} // namespace Effects
