#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

// The OpenRGB SDK's wire format: a 16-byte header ("ORGB", device index,
// packet id, payload size) and little-endian payloads. Lumen speaks protocol
// 4, which every OpenRGB since 0.9 answers: devices are addressed by their
// index in the server's list, and requests get no acknowledgements.
namespace OpenRgb {

enum PacketId : quint32 {
    RequestControllerCount = 0,
    RequestControllerData = 1,
    RequestProtocolVersion = 40,
    SetClientName = 50,
    DeviceListUpdated = 100,
    ResizeZone = 1000,
    UpdateLeds = 1050,
    SetCustomMode = 1100,
    UpdateMode = 1101,
};

constexpr quint32 ClientProtocol = 4;
constexpr int HeaderSize = 16;
constexpr quint32 MaxPayload = 8 * 1024 * 1024;
constexpr quint32 NoLed = 0xFFFFFFFF;

enum ZoneType : qint32 { ZoneSingle = 0, ZoneLinear = 1, ZoneMatrix = 2 };

enum DeviceType : qint32 {
    Motherboard = 0,
    Dram,
    Gpu,
    Cooler,
    LedStrip,
    Keyboard,
    Mouse,
    MouseMat,
    Headset,
    HeadsetStand,
    Gamepad,
    Light,
    Speaker,
    Virtual,
    Storage,
    Case,
    Microphone,
    Accessory,
    Keypad,
};

struct Mode {
    QString name;
    qint32 value = 0;
    quint32 flags = 0;
    quint32 speedMin = 0, speedMax = 0;
    quint32 brightnessMin = 0, brightnessMax = 0;
    quint32 colorsMin = 0, colorsMax = 0;
    quint32 speed = 0;
    quint32 brightness = 0;
    quint32 direction = 0;
    quint32 colorMode = 0;
    QVector<quint32> colors;
};

struct Segment {
    QString name;
    qint32 type = ZoneLinear;
    quint32 start = 0;
    quint32 count = 0;
};

struct Zone {
    QString name;
    qint32 type = ZoneLinear;
    quint32 ledsMin = 0, ledsMax = 0, ledsCount = 0;
    // Row by row, each cell the index of an LED within the zone, or NoLed.
    quint32 matrixHeight = 0, matrixWidth = 0;
    QVector<quint32> matrix;
    QVector<Segment> segments;
    quint32 flags = 0;

    // A header for addressable strips and fans: its size is whatever is
    // plugged into it, which only the user knows.
    bool resizable() const { return ledsMin != ledsMax; }
    bool hasMatrix() const { return matrixWidth > 0 && matrixHeight > 0; }
};

struct Device {
    qint32 type = Virtual;
    QString name, vendor, description, version, serial, location;
    QVector<Mode> modes;
    qint32 activeMode = 0;
    QVector<Zone> zones;
    QStringList leds;
    QVector<quint32> ledValues;
    QVector<quint32> colors;
    QStringList ledDisplayNames;
    quint32 flags = 0;

    int ledCount() const { return int(leds.size()); }
    // The index of the zone's first LED in the device's list.
    int zoneStart(int zone) const;
    // The first mode that takes colors per LED from a client, as OpenRGB's
    // own SetCustomMode picks it; -1 when there is none.
    int directMode() const;
    // Rebuilds the LED list after a zone changed size, as OpenRGB does.
    void resizeZone(int zone, int size);
};

struct Header {
    quint32 device = 0;
    quint32 id = 0;
    quint32 size = 0;
};

QByteArray packet(quint32 device, quint32 id, const QByteArray &payload = {});
// False when the bytes don't start with the "ORGB" magic.
bool readHeader(const QByteArray &bytes, Header *header);
QByteArray u32(quint32 value);

// A REQUEST_CONTROLLER_DATA reply, including its leading data_size.
bool parseDevice(const QByteArray &payload, quint32 version, Device *device);
// Clears the name of a device that is another one found a second way, such
// as a wired Logitech mouse OpenRGB also lists as behind a wireless receiver.
void hideDuplicates(QVector<Device> &devices);
QByteArray encodeDevice(const Device &device, quint32 version);

QByteArray encodeUpdateLeds(const QVector<quint32> &colors);
bool parseUpdateLeds(const QByteArray &payload, QVector<quint32> *colors);
QByteArray encodeUpdateMode(int index, const Mode &mode, quint32 version);
bool parseUpdateMode(const QByteArray &payload, quint32 version, int *index, Mode *mode);
QByteArray encodeResizeZone(int zone, int size);

// OpenRGB's RGBColor: red in the low byte, then green, then blue.
inline quint32 color(int r, int g, int b) {
    return quint32(r & 0xFF) | quint32(g & 0xFF) << 8 | quint32(b & 0xFF) << 16;
}
inline int red(quint32 c) { return int(c & 0xFF); }
inline int green(quint32 c) { return int((c >> 8) & 0xFF); }
inline int blue(quint32 c) { return int((c >> 16) & 0xFF); }

} // namespace OpenRgb
