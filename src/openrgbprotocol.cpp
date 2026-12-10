#include "openrgbprotocol.h"

#include <QtEndian>

namespace OpenRgb {

namespace {

// Appends little-endian fields to a payload.
class Writer {
public:
    void u16(quint16 value) { append(qToLittleEndian(value)); }
    void u32(quint32 value) { append(qToLittleEndian(value)); }
    void i32(qint32 value) { append(qToLittleEndian(value)); }
    // OpenRGB strings are a 16-bit length that counts the closing NUL, then
    // the bytes and the NUL.
    void str(const QString &text) {
        const QByteArray bytes = text.toUtf8();
        u16(quint16(bytes.size() + 1));
        data.append(bytes);
        data.append('\0');
    }
    QByteArray data;

private:
    template <typename T> void append(T value) { data.append(reinterpret_cast<const char *>(&value), sizeof value); }
};

// Reads little-endian fields; any read past the end sets ok to false and
// returns zeros, so a parser checks once at the end.
class Reader {
public:
    explicit Reader(const QByteArray &bytes, qsizetype end = -1) : m_bytes(bytes), m_end(end < 0 ? bytes.size() : end) {}

    quint16 u16() { return read<quint16>(); }
    quint32 u32() { return read<quint32>(); }
    qint32 i32() { return read<qint32>(); }
    QString str() {
        const quint16 length = u16();
        if (!take(length))
            return {};
        QByteArray bytes = m_bytes.mid(m_pos - length, length);
        while (bytes.endsWith('\0'))
            bytes.chop(1);
        return QString::fromUtf8(bytes);
    }
    bool ok = true;

private:
    template <typename T> T read() {
        if (!take(sizeof(T)))
            return 0;
        return qFromLittleEndian<T>(m_bytes.constData() + m_pos - sizeof(T));
    }
    bool take(qsizetype count) {
        if (!ok || m_pos + count > m_end) {
            ok = false;
            return false;
        }
        m_pos += count;
        return true;
    }

    const QByteArray &m_bytes;
    qsizetype m_end;
    qsizetype m_pos = 0;
};

void writeMode(Writer &w, const Mode &mode, quint32 version) {
    w.str(mode.name);
    if (version <= 5)
        w.i32(mode.value);
    w.u32(mode.flags);
    w.u32(mode.speedMin);
    w.u32(mode.speedMax);
    if (version >= 3) {
        w.u32(mode.brightnessMin);
        w.u32(mode.brightnessMax);
    }
    w.u32(mode.colorsMin);
    w.u32(mode.colorsMax);
    w.u32(mode.speed);
    if (version >= 3)
        w.u32(mode.brightness);
    w.u32(mode.direction);
    w.u32(mode.colorMode);
    w.u16(quint16(mode.colors.size()));
    for (quint32 c : mode.colors)
        w.u32(c);
}

Mode readMode(Reader &r, quint32 version) {
    Mode mode;
    mode.name = r.str();
    if (version <= 5)
        mode.value = r.i32();
    mode.flags = r.u32();
    mode.speedMin = r.u32();
    mode.speedMax = r.u32();
    if (version >= 3) {
        mode.brightnessMin = r.u32();
        mode.brightnessMax = r.u32();
    }
    mode.colorsMin = r.u32();
    mode.colorsMax = r.u32();
    mode.speed = r.u32();
    if (version >= 3)
        mode.brightness = r.u32();
    mode.direction = r.u32();
    mode.colorMode = r.u32();
    const quint16 count = r.u16();
    for (int i = 0; i < count && r.ok; ++i)
        mode.colors << r.u32();
    return mode;
}

} // namespace

int Device::zoneStart(int zone) const {
    int start = 0;
    for (int i = 0; i < zone && i < zones.size(); ++i)
        start += int(zones[i].ledsCount);
    return start;
}

int Device::directMode() const {
    // MODE_COLORS_PER_LED is 1 in OpenRGB's mode color modes.
    for (const char *name : {"Direct", "Custom", "Static"}) {
        for (int i = 0; i < modes.size(); ++i) {
            if (modes[i].name == QLatin1String(name) && modes[i].colorMode == 1)
                return i;
        }
    }
    return -1;
}

void Device::resizeZone(int zone, int size) {
    if (zone < 0 || zone >= zones.size())
        return;
    zones[zone].ledsCount = quint32(size);
    leds.clear();
    ledValues.clear();
    for (const Zone &z : std::as_const(zones)) {
        for (quint32 i = 0; i < z.ledsCount; ++i) {
            leds << QString("%1 LED %2").arg(z.name).arg(i + 1);
            ledValues << 0;
        }
    }
    colors = QVector<quint32>(leds.size(), 0);
}

QByteArray u32(quint32 value) {
    Writer w;
    w.u32(value);
    return w.data;
}

QByteArray packet(quint32 device, quint32 id, const QByteArray &payload) {
    Writer w;
    w.data = QByteArrayLiteral("ORGB");
    w.u32(device);
    w.u32(id);
    w.u32(quint32(payload.size()));
    w.data.append(payload);
    return w.data;
}

bool readHeader(const QByteArray &bytes, Header *header) {
    if (bytes.size() < HeaderSize || !bytes.startsWith("ORGB"))
        return false;
    Reader r(bytes);
    r.u32(); // the magic
    header->device = r.u32();
    header->id = r.u32();
    header->size = r.u32();
    return r.ok;
}

bool parseDevice(const QByteArray &payload, quint32 version, Device *device) {
    Reader sized(payload);
    const quint32 dataSize = sized.u32();
    if (!sized.ok || dataSize > quint32(payload.size()))
        return false;

    Reader r(payload, dataSize);
    r.u32();
    Device d;
    d.type = r.i32();
    d.name = r.str();
    if (version >= 1)
        d.vendor = r.str();
    d.description = r.str();
    d.version = r.str();
    d.serial = r.str();
    d.location = r.str();

    const quint16 modeCount = r.u16();
    d.activeMode = r.i32();
    for (int i = 0; i < modeCount && r.ok; ++i)
        d.modes << readMode(r, version);

    const quint16 zoneCount = r.u16();
    for (int i = 0; i < zoneCount && r.ok; ++i) {
        Zone zone;
        zone.name = r.str();
        zone.type = r.i32();
        zone.ledsMin = r.u32();
        zone.ledsMax = r.u32();
        zone.ledsCount = r.u32();
        // The matrix length counts its height and width words too.
        const quint16 matrixLength = r.u16();
        if (matrixLength > 0) {
            zone.matrixHeight = r.u32();
            zone.matrixWidth = r.u32();
            const quint64 cells = quint64(zone.matrixHeight) * zone.matrixWidth;
            if (8 + 4 * cells != matrixLength)
                return false;
            for (quint64 c = 0; c < cells && r.ok; ++c)
                zone.matrix << r.u32();
        }
        if (version >= 4) {
            const quint16 segmentCount = r.u16();
            for (int s = 0; s < segmentCount && r.ok; ++s) {
                Segment segment;
                segment.name = r.str();
                segment.type = r.i32();
                segment.start = r.u32();
                segment.count = r.u32();
                zone.segments << segment;
            }
        }
        if (version >= 5)
            zone.flags = r.u32();
        d.zones << zone;
    }

    const quint16 ledCount = r.u16();
    for (int i = 0; i < ledCount && r.ok; ++i) {
        d.leds << r.str();
        d.ledValues << (version <= 5 ? r.u32() : 0);
    }
    const quint16 colorCount = r.u16();
    for (int i = 0; i < colorCount && r.ok; ++i)
        d.colors << r.u32();
    if (version >= 5) {
        const quint16 names = r.u16();
        for (int i = 0; i < names && r.ok; ++i)
            d.ledDisplayNames << r.str();
        d.flags = r.u32();
    }
    if (!r.ok)
        return false;
    *device = d;
    return true;
}

QByteArray encodeDevice(const Device &d, quint32 version) {
    Writer w;
    w.i32(d.type);
    w.str(d.name);
    if (version >= 1)
        w.str(d.vendor);
    w.str(d.description);
    w.str(d.version);
    w.str(d.serial);
    w.str(d.location);
    w.u16(quint16(d.modes.size()));
    w.i32(d.activeMode);
    for (const Mode &mode : d.modes)
        writeMode(w, mode, version);
    w.u16(quint16(d.zones.size()));
    for (const Zone &zone : d.zones) {
        w.str(zone.name);
        w.i32(zone.type);
        w.u32(zone.ledsMin);
        w.u32(zone.ledsMax);
        w.u32(zone.ledsCount);
        if (zone.hasMatrix()) {
            w.u16(quint16(8 + 4 * zone.matrix.size()));
            w.u32(zone.matrixHeight);
            w.u32(zone.matrixWidth);
            for (quint32 cell : zone.matrix)
                w.u32(cell);
        } else {
            w.u16(0);
        }
        if (version >= 4) {
            w.u16(quint16(zone.segments.size()));
            for (const Segment &segment : zone.segments) {
                w.str(segment.name);
                w.i32(segment.type);
                w.u32(segment.start);
                w.u32(segment.count);
            }
        }
        if (version >= 5)
            w.u32(zone.flags);
    }
    w.u16(quint16(d.leds.size()));
    for (int i = 0; i < d.leds.size(); ++i) {
        w.str(d.leds[i]);
        if (version <= 5)
            w.u32(d.ledValues.value(i));
    }
    w.u16(quint16(d.colors.size()));
    for (quint32 c : d.colors)
        w.u32(c);
    if (version >= 5) {
        w.u16(quint16(d.ledDisplayNames.size()));
        for (const QString &name : d.ledDisplayNames)
            w.str(name);
        w.u32(d.flags);
    }
    // The leading data_size counts its own four bytes.
    return u32(quint32(w.data.size() + 4)) + w.data;
}

QByteArray encodeUpdateLeds(const QVector<quint32> &colors) {
    Writer w;
    w.u32(quint32(4 + 2 + 4 * colors.size()));
    w.u16(quint16(colors.size()));
    for (quint32 c : colors)
        w.u32(c);
    return w.data;
}

bool parseUpdateLeds(const QByteArray &payload, QVector<quint32> *colors) {
    Reader r(payload);
    const quint32 dataSize = r.u32();
    const quint16 count = r.u16();
    if (!r.ok || dataSize != quint32(payload.size()) || payload.size() != 6 + 4 * count)
        return false;
    colors->clear();
    for (int i = 0; i < count; ++i)
        *colors << r.u32();
    return r.ok;
}

QByteArray encodeUpdateMode(int index, const Mode &mode, quint32 version) {
    Writer w;
    w.i32(index);
    writeMode(w, mode, version);
    return u32(quint32(w.data.size() + 4)) + w.data;
}

bool parseUpdateMode(const QByteArray &payload, quint32 version, int *index, Mode *mode) {
    Reader r(payload);
    const quint32 dataSize = r.u32();
    if (!r.ok || dataSize != quint32(payload.size()))
        return false;
    *index = r.i32();
    *mode = readMode(r, version);
    return r.ok;
}

QByteArray encodeResizeZone(int zone, int size) {
    Writer w;
    w.i32(zone);
    w.i32(size);
    return w.data;
}

namespace {
// The connection itself: "HID: /dev/hidraw4" out of
// "HID: /dev/hidraw4 (Receiver)\nWireless Index: 255".
QString baseLocation(const QString &location) {
    QString base = location.section('\n', 0, 0);
    if (const int paren = base.indexOf(" ("); paren >= 0)
        base.truncate(paren);
    return base.trimmed();
}
} // namespace

void hideDuplicates(QVector<Device> &devices) {
    for (int i = 0; i < devices.size(); ++i) {
        const QString base = baseLocation(devices[i].location);
        if (devices[i].name.isEmpty() || base.isEmpty())
            continue;
        for (int j = i + 1; j < devices.size(); ++j) {
            if (devices[j].name != devices[i].name || baseLocation(devices[j].location) != base)
                continue;
            // Keep the one found the plain way, without the extra path.
            const bool keepLater = devices[j].location.trimmed() == base && devices[i].location.trimmed() != base;
            devices[keepLater ? i : j].name.clear();
            if (keepLater)
                break;
        }
    }
}

} // namespace OpenRgb
