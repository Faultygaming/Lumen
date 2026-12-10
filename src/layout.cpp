#include "layout.h"

#include <QJsonDocument>
#include <algorithm>
#include <QSizeF>
#include <QtMath>
#include <cmath>

QJsonObject Piece::toJson() const {
    QJsonObject json{{"id", id},
                     {"device", device},
                     {"zone", zone},
                     {"shape", Layout::shapeName(shape)},
                     {"x", x},
                     {"y", y},
                     {"w", w},
                     {"h", h},
                     {"rotation", rotation},
                     {"reverse", reverse},
                     {"placed", placed}};
    if (component >= 0) {
        json.insert("component", component);
        json.insert("leds", leds);
        json.insert("kind", kind);
    }
    return json;
}

Piece Piece::fromJson(const QJsonObject &json) {
    Piece p;
    p.id = json.value("id").toString();
    p.device = json.value("device").toString();
    p.zone = json.value("zone").toString();
    p.component = json.value("component").toInt(-1);
    p.leds = qMax(0, json.value("leds").toInt());
    p.kind = json.value("kind").toString();
    p.shape = Layout::shapeFromName(json.value("shape").toString());
    p.x = json.value("x").toDouble(160);
    p.y = json.value("y").toDouble(100);
    p.w = qMax(Layout::MinimumSize, json.value("w").toDouble(60));
    p.h = qMax(Layout::MinimumSize, json.value("h").toDouble(8));
    p.rotation = json.value("rotation").toDouble();
    p.reverse = json.value("reverse").toBool();
    p.placed = json.value("placed").toBool(true);
    return p;
}

QJsonArray Document::piecesJson() const {
    QJsonArray array;
    for (const Piece &piece : pieces)
        array << piece.toJson();
    return array;
}

void Document::setPiecesJson(const QJsonArray &json) {
    pieces.clear();
    for (const QJsonValue &value : json) {
        Piece piece = Piece::fromJson(value.toObject());
        if (!piece.id.isEmpty() && !piece.device.isEmpty())
            pieces << piece;
    }
}

QJsonObject ScreenFrame::toJson() const { return {{"x", x}, {"y", y}, {"w", w}, {"h", h}}; }

ScreenFrame ScreenFrame::fromJson(const QJsonObject &json) {
    ScreenFrame f;
    f.w = qBound(Layout::MinimumSize, json.value("w").toDouble(f.w), Layout::CanvasWidth);
    f.h = qBound(Layout::MinimumSize, json.value("h").toDouble(f.h), Layout::CanvasHeight);
    f.x = qBound(0.0, json.value("x").toDouble(f.x), Layout::CanvasWidth);
    f.y = qBound(0.0, json.value("y").toDouble(f.y), Layout::CanvasHeight);
    return f;
}

QJsonObject Document::canvasJson() const { return {{"pieces", piecesJson()}, {"screen", screen.toJson()}}; }

void Document::setCanvasJson(const QJsonObject &json) {
    setPiecesJson(json.value("pieces").toArray());
    screen = ScreenFrame::fromJson(json.value("screen").toObject());
}

QJsonObject Document::profileJson() const {
    QJsonObject paramsJson;
    for (auto it = params.begin(); it != params.end(); ++it)
        paramsJson.insert(it.key(), QJsonObject::fromVariantMap(it.value()));
    QJsonObject enabled;
    for (auto it = devices.begin(); it != devices.end(); ++it)
        enabled.insert(it.key(), it->enabled);
    return {{"effect", effect},    {"params", paramsJson}, {"brightness", brightness}, {"lightsOn", lightsOn},
            {"enabled", enabled}, {"pieces", piecesJson()}, {"screen", screen.toJson()}};
}

void Document::applyProfile(const QJsonObject &json) {
    const Document fresh;
    effect = json.value("effect").toString(fresh.effect);
    params.clear();
    const QJsonObject paramsJson = json.value("params").toObject();
    for (auto it = paramsJson.begin(); it != paramsJson.end(); ++it)
        params.insert(it.key(), it.value().toObject().toVariantMap());
    brightness = qBound(0, json.value("brightness").toInt(100), 100);
    lightsOn = json.value("lightsOn").toBool(true);
    // A device the profile has never seen starts on, as a new device does.
    const QJsonObject enabled = json.value("enabled").toObject();
    for (auto it = devices.begin(); it != devices.end(); ++it)
        it->enabled = enabled.value(it.key()).toBool(true);
    for (auto it = enabled.begin(); it != enabled.end(); ++it) {
        if (!devices.contains(it.key()))
            devices.insert(it.key(), {it.value().toBool(true), {}, {}});
    }
    setPiecesJson(json.value("pieces").toArray());
    screen = ScreenFrame::fromJson(json.value("screen").toObject());
}

QJsonObject Document::toJson() const {
    QJsonObject paramsJson;
    for (auto it = params.begin(); it != params.end(); ++it)
        paramsJson.insert(it.key(), QJsonObject::fromVariantMap(it.value()));
    QJsonObject devicesJson;
    for (auto it = devices.begin(); it != devices.end(); ++it) {
        QJsonObject device{{"enabled", it->enabled}};
        if (!it->restoreMode.isEmpty())
            device.insert("restoreMode", it->restoreMode);
        if (!it->quitMode.isEmpty())
            device.insert("quitMode", it->quitMode);
        devicesJson.insert(it.key(), device);
    }
    QJsonObject json{{"version", 1},       {"effect", effect},          {"params", paramsJson}, {"brightness", brightness},
                     {"lightsOn", lightsOn}, {"devices", devicesJson}, {"pieces", piecesJson()},
                     {"screen", screen.toJson()}};
    if (!screenToken.isEmpty())
        json.insert("screenToken", screenToken);
    json.insert("autoUpdate", autoUpdate);
    QJsonObject saved;
    for (auto it = profiles.begin(); it != profiles.end(); ++it)
        saved.insert(it.key(), it.key() == profile ? profileJson() : it.value());
    saved.insert(profile, profileJson());
    json.insert("profile", profile);
    json.insert("profiles", saved);
    return json;
}

Document Document::fromJson(const QJsonObject &json) {
    Document d;
    d.effect = json.value("effect").toString(d.effect);
    const QJsonObject paramsJson = json.value("params").toObject();
    for (auto it = paramsJson.begin(); it != paramsJson.end(); ++it)
        d.params.insert(it.key(), it.value().toObject().toVariantMap());
    d.brightness = qBound(0, json.value("brightness").toInt(100), 100);
    d.lightsOn = json.value("lightsOn").toBool(true);
    const QJsonObject devicesJson = json.value("devices").toObject();
    for (auto it = devicesJson.begin(); it != devicesJson.end(); ++it) {
        const QJsonObject device = it.value().toObject();
        d.devices.insert(it.key(), {device.value("enabled").toBool(true), device.value("restoreMode").toString(),
                                    device.value("quitMode").toString()});
    }
    d.setPiecesJson(json.value("pieces").toArray());
    d.screen = ScreenFrame::fromJson(json.value("screen").toObject());
    d.screenToken = json.value("screenToken").toString();
    d.autoUpdate = json.value("autoUpdate").toBool(true);
    const QJsonObject saved = json.value("profiles").toObject();
    for (auto it = saved.begin(); it != saved.end(); ++it) {
        if (!it.key().trimmed().isEmpty())
            d.profiles.insert(it.key(), it.value().toObject());
    }
    if (const QString active = json.value("profile").toString().trimmed(); !active.isEmpty())
        d.profile = active;
    // The top level is the active profile as last saved; a file from before
    // profiles becomes the one profile.
    d.profiles.insert(d.profile, d.profileJson());
    return d;
}

namespace Layout {

QString shapeName(Piece::Shape shape) {
    switch (shape) {
    case Piece::Ring: return "ring";
    case Piece::Grid: return "grid";
    case Piece::Dot: return "dot";
    case Piece::Strip: break;
    }
    return "strip";
}

Piece::Shape shapeFromName(const QString &name) {
    if (name == "ring")
        return Piece::Ring;
    if (name == "grid")
        return Piece::Grid;
    if (name == "dot")
        return Piece::Dot;
    return Piece::Strip;
}

namespace {

// Columns and rows for a grid of n LEDs without a key matrix: about as many
// columns per row as the piece is wide per tall.
QSize autoGrid(int leds, double w, double h) {
    const int columns = qBound(1, int(std::lround(std::sqrt(leds * w / qMax(1.0, h)))), qMax(1, leds));
    return {columns, (leds + columns - 1) / columns};
}

} // namespace

QVector<LocalLed> localLeds(const Piece &piece, const OpenRgb::Zone *zone) {
    QVector<LocalLed> leds;
    const int n = piece.component >= 0 ? piece.leds : zone ? int(zone->ledsCount) : piece.leds;
    if (n <= 0)
        return leds;
    auto order = [&](int i) { return piece.reverse ? n - 1 - i : i; };
    switch (piece.shape) {
    case Piece::Strip: {
        const double step = piece.w / n;
        for (int i = 0; i < n; ++i)
            leds << LocalLed{{-piece.w / 2 + step * (i + 0.5), 0}, order(i)};
        break;
    }
    case Piece::Ring: {
        // Clockwise from the top, as fans are usually wired.
        for (int i = 0; i < n; ++i) {
            const double a = -M_PI / 2 + 2 * M_PI * i / n;
            leds << LocalLed{{piece.w / 2 * 0.8 * std::cos(a), piece.h / 2 * 0.8 * std::sin(a)}, order(i)};
        }
        break;
    }
    case Piece::Grid: {
        if (zone && zone->hasMatrix() && piece.component < 0) {
            const int columns = int(zone->matrixWidth), rows = int(zone->matrixHeight);
            for (int r = 0; r < rows; ++r) {
                for (int c = 0; c < columns; ++c) {
                    const quint32 index = zone->matrix.value(r * columns + c, OpenRgb::NoLed);
                    if (index == OpenRgb::NoLed || int(index) >= n)
                        continue;
                    leds << LocalLed{{-piece.w / 2 + (c + 0.5) * piece.w / columns,
                                      -piece.h / 2 + (r + 0.5) * piece.h / rows},
                                     int(index)};
                }
            }
        } else {
            const QSize grid = autoGrid(n, piece.w, piece.h);
            for (int i = 0; i < n; ++i) {
                const int c = i % grid.width(), r = i / grid.width();
                leds << LocalLed{{-piece.w / 2 + (c + 0.5) * piece.w / grid.width(),
                                  -piece.h / 2 + (r + 0.5) * piece.h / grid.height()},
                                 order(i)};
            }
        }
        break;
    }
    case Piece::Dot:
        for (int i = 0; i < n; ++i)
            leds << LocalLed{{0, 0}, i};
        break;
    }
    return leds;
}

QPointF toCanvas(const Piece &piece, const QPointF &local) {
    const double a = qDegreesToRadians(piece.rotation);
    const double c = std::cos(a), s = std::sin(a);
    return {piece.x + local.x() * c - local.y() * s, piece.y + local.x() * s + local.y() * c};
}

QSizeF defaultSize(Piece::Shape shape, int leds, const OpenRgb::Zone *zone) {
    switch (shape) {
    case Piece::Strip: return {qBound(16.0, leds * 5.0, 220.0), 6};
    case Piece::Ring: {
        const double d = qBound(24.0, 16 + leds * 1.6, 64.0);
        return {d, d};
    }
    case Piece::Grid: {
        if (zone && zone->hasMatrix())
            return {zone->matrixWidth * 5.5, zone->matrixHeight * 5.5};
        const QSize grid = autoGrid(leds, 1, 1);
        return {grid.width() * 6.0, grid.height() * 6.0};
    }
    case Piece::Dot: break;
    }
    return {10, 10};
}

Piece::Shape defaultShape(const OpenRgb::Device &device, const OpenRgb::Zone &zone) {
    if (zone.hasMatrix())
        return Piece::Grid;
    if (zone.type == OpenRgb::ZoneSingle || zone.ledsCount == 1)
        return Piece::Dot;
    if (device.type == OpenRgb::Cooler || zone.name.contains("fan", Qt::CaseInsensitive))
        return Piece::Ring;
    return Piece::Strip;
}

QRectF bounds(const Piece &piece) {
    // By the corners' extremes: QRectF::united() skips a rectangle of no
    // size, so it can't grow a box from points.
    double left = 0, top = 0, right = 0, bottom = 0;
    bool first = true;
    for (const QPointF corner : {QPointF(-piece.w / 2, -piece.h / 2), QPointF(piece.w / 2, -piece.h / 2),
                                 QPointF(piece.w / 2, piece.h / 2), QPointF(-piece.w / 2, piece.h / 2)}) {
        const QPointF p = toCanvas(piece, corner);
        left = first ? p.x() : std::min(left, p.x());
        right = first ? p.x() : std::max(right, p.x());
        top = first ? p.y() : std::min(top, p.y());
        bottom = first ? p.y() : std::max(bottom, p.y());
        first = false;
    }
    return QRectF(QPointF(left, top), QPointF(right, bottom));
}

void arrange(const QVector<Piece *> &pieces) {
    constexpr double Gap = 12;
    struct Row {
        QVector<Piece *> pieces;
        double width = 0, height = 0;
    };
    QVector<Row> rows(1);
    for (Piece *piece : pieces) {
        const QRectF box = bounds(*piece);
        Row &row = rows.last();
        if (!row.pieces.isEmpty() && row.width + Gap + box.width() > CanvasWidth - 2 * Gap)
            rows << Row{};
        Row &target = rows.last();
        target.width += (target.pieces.isEmpty() ? 0 : Gap) + box.width();
        target.height = qMax(target.height, box.height());
        target.pieces << piece;
    }
    double total = -Gap;
    for (const Row &row : std::as_const(rows))
        total += row.height + Gap;
    double y = qMax(Gap, (CanvasHeight - total) / 2);
    for (const Row &row : std::as_const(rows)) {
        double x = (CanvasWidth - row.width) / 2;
        for (Piece *piece : row.pieces) {
            const QRectF box = bounds(*piece);
            piece->x = x + box.width() / 2;
            piece->y = y + row.height / 2;
            x += box.width() + Gap;
        }
        y += row.height + Gap;
    }
}

QStringList deviceKeys(const QVector<OpenRgb::Device> &devices) {
    QStringList keys;
    QHash<QString, int> seen;
    for (const OpenRgb::Device &device : devices) {
        if (!device.serial.trimmed().isEmpty())
            keys << device.name + "|" + device.serial.trimmed();
        else
            keys << device.name + "#" + QString::number(++seen[device.name]);
    }
    return keys;
}

} // namespace Layout
