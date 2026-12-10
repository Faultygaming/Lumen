#pragma once

#include <QHash>
#include <QMap>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QVariantMap>
#include <QVector>

#include "openrgbprotocol.h"

// What sits on the canvas. A piece is a run of LEDs with a shape and a place:
// a whole zone of a device (a graphics card's light bar, a keyboard), or one
// thing plugged into an addressable header (a fan, a strip), since a header
// only knows how many LEDs hang off it, not what they are.
struct Piece {
    enum Shape { Strip, Ring, Grid, Dot };

    QString id;
    QString device; // the device's key, see Layout::deviceKeys
    QString zone;   // the zone's name
    // -1 for a whole zone; otherwise this piece's place in its header's chain.
    int component = -1;
    // For a component, how many LEDs it has; a whole zone takes the zone's.
    int leds = 0;
    QString kind; // "fan" or "strip" for components
    Shape shape = Strip;
    // Center, size and rotation on the canvas, in canvas units.
    double x = 160, y = 100, w = 60, h = 8, rotation = 0;
    bool reverse = false;
    bool placed = true;

    QJsonObject toJson() const;
    static Piece fromJson(const QJsonObject &json);
    bool operator==(const Piece &other) const { return toJson() == other.toJson(); }
};

struct DeviceSettings {
    bool enabled = true;
    // The device's own mode when Lumen took it over, to hand it back to.
    QString restoreMode;
    // What the device shows once Lumen lets go of it: empty goes back to
    // restoreMode, or keeps the last colors when none is known; "keep" keeps
    // the last colors; "off" turns it off; "mode:<name>" picks one of the
    // device's own modes.
    QString quitMode;
};

// Everything Lumen remembers, saved as one JSON file.
// Where the monitor sits on the canvas, for the Screen glow effect: center
// and size in canvas units. It has no LEDs; the effect extends the picture
// on the screen outward from it.
struct ScreenFrame {
    double x = 160, y = 100, w = 112, h = 63;

    QJsonObject toJson() const;
    static ScreenFrame fromJson(const QJsonObject &json);
    bool operator==(const ScreenFrame &other) const { return toJson() == other.toJson(); }
};

struct Document {
    QString effect = "rainbow";
    QHash<QString, QVariantMap> params;
    int brightness = 100;
    bool lightsOn = true;
    QHash<QString, DeviceSettings> devices;
    QVector<Piece> pieces;
    ScreenFrame screen;
    // The desktop portal's token for the screen picked last time, so the
    // picker isn't shown again; empty asks.
    QString screenToken;
    // The AppImage checks for and installs new versions (see Updater).
    bool autoUpdate = true;
    // Saved setups. The live document is the active one; the others wait
    // in their saved form. The globals above (each device's quit choice and
    // the mode it had before Lumen, the screen token) are shared by all.
    QString profile = "Default";
    QMap<QString, QJsonObject> profiles;

    QJsonObject toJson() const;
    // What a profile holds: everything but the globals.
    QJsonObject profileJson() const;
    void applyProfile(const QJsonObject &json);
    static Document fromJson(const QJsonObject &json);
    QJsonArray piecesJson() const;
    void setPiecesJson(const QJsonArray &json);
    // What undo takes back: the pieces and the screen frame.
    QJsonObject canvasJson() const;
    void setCanvasJson(const QJsonObject &json);
};

namespace Layout {

constexpr double CanvasWidth = 320;
constexpr double CanvasHeight = 200;
constexpr double MinimumSize = 6;

struct LocalLed {
    QPointF pos;   // relative to the piece's center, before rotation
    int index = 0; // which of the piece's LEDs, from 0
};

QString shapeName(Piece::Shape shape);
Piece::Shape shapeFromName(const QString &name);

// Where a piece's LEDs sit. zone is the device's zone, for a key matrix.
QVector<LocalLed> localLeds(const Piece &piece, const OpenRgb::Zone *zone);
QPointF toCanvas(const Piece &piece, const QPointF &local);
// A good size for a fresh piece of this shape.
QSizeF defaultSize(Piece::Shape shape, int leds, const OpenRgb::Zone *zone);
Piece::Shape defaultShape(const OpenRgb::Device &device, const OpenRgb::Zone &zone);
// The upright box around a piece once rotated.
QRectF bounds(const Piece &piece);
// Lays pieces out in centered rows, in order.
void arrange(const QVector<Piece *> &pieces);

// Stable names for devices across restarts. OpenRGB's own location (a HID
// path, an I2C bus) can change from one boot to the next, so a device is its
// name and serial, or its name and its place among devices of that name.
QStringList deviceKeys(const QVector<OpenRgb::Device> &devices);

} // namespace Layout
