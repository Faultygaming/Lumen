#include "backend.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QThread>
#include <QUuid>
#include <algorithm>
#include <cmath>

namespace {

QString typeName(int type) {
    switch (type) {
    case OpenRgb::Motherboard: return Backend::tr("Mainboard");
    case OpenRgb::Dram: return Backend::tr("Memory");
    case OpenRgb::Gpu: return Backend::tr("Graphics card");
    case OpenRgb::Cooler: return Backend::tr("Cooler");
    case OpenRgb::LedStrip: return Backend::tr("LED strip");
    case OpenRgb::Keyboard: return Backend::tr("Keyboard");
    case OpenRgb::Mouse: return Backend::tr("Mouse");
    case OpenRgb::MouseMat: return Backend::tr("Mouse pad");
    case OpenRgb::Headset: return Backend::tr("Headset");
    case OpenRgb::HeadsetStand: return Backend::tr("Headset stand");
    case OpenRgb::Gamepad: return Backend::tr("Gamepad");
    case OpenRgb::Light: return Backend::tr("Light");
    case OpenRgb::Speaker: return Backend::tr("Speaker");
    case OpenRgb::Case: return Backend::tr("Case");
    case OpenRgb::Microphone: return Backend::tr("Microphone");
    case OpenRgb::Keypad: return Backend::tr("Keypad");
    default: return Backend::tr("Device");
    }
}

// Rows of a fresh layout run from what sits in the case to what sits on the desk.
int typeRank(int type) {
    static const QList<int> order = {OpenRgb::Cooler, OpenRgb::Case,     OpenRgb::LedStrip, OpenRgb::Motherboard,
                                     OpenRgb::Dram,   OpenRgb::Gpu,      OpenRgb::Light,    OpenRgb::Keyboard,
                                     OpenRgb::Keypad, OpenRgb::Mouse,    OpenRgb::MouseMat};
    const int rank = int(order.indexOf(type));
    return rank < 0 ? int(order.size()) : rank;
}

QString effectName(const QString &id) {
    if (id == "rainbow") return Backend::tr("Rainbow wave");
    if (id == "theme") return Backend::tr("Desktop theme");
    if (id == "aurora") return Backend::tr("Aurora");
    if (id == "gradient") return Backend::tr("Gradient");
    if (id == "spiral") return Backend::tr("Rainbow spiral");
    if (id == "fire") return Backend::tr("Fire");
    if (id == "ripples") return Backend::tr("Ripples");
    if (id == "stars") return Backend::tr("Starfield");
    if (id == "scanner") return Backend::tr("Scanner");
    if (id == "breathing") return Backend::tr("Breathing");
    if (id == "cycle") return Backend::tr("Color cycle");
    if (id == "screen") return Backend::tr("Screen glow");
    return Backend::tr("Solid color");
}

QString effectDescription(const QString &id) {
    if (id == "rainbow") return Backend::tr("Bands of color sweep across everything.");
    if (id == "theme") return Backend::tr("The colors of your Omarchy theme, drifting slowly. Changes when the theme does.");
    if (id == "aurora") return Backend::tr("Soft curtains of color that drift and fold.");
    if (id == "gradient") return Backend::tr("Two colors blended across the canvas.");
    if (id == "spiral") return Backend::tr("Colors turning around the middle.");
    if (id == "fire") return Backend::tr("Flames rising from the bottom edge.");
    if (id == "ripples") return Backend::tr("Rings spreading out from the middle.");
    if (id == "stars") return Backend::tr("Every light twinkles on its own.");
    if (id == "scanner") return Backend::tr("A bar of light sweeping back and forth.");
    if (id == "breathing") return Backend::tr("One color fading in and out.");
    if (id == "cycle") return Backend::tr("Everything one color, moving through the rainbow.");
    if (id == "screen") return Backend::tr("The picture on your screen, carried out past its edges.");
    return Backend::tr("One steady color.");
}

QString paramLabel(const QString &key) {
    if (key == "speed") return Backend::tr("Speed");
    if (key == "angle") return Backend::tr("Direction");
    if (key == "width") return Backend::tr("Band width");
    if (key == "twist") return Backend::tr("Twist");
    if (key == "rings") return Backend::tr("Rings");
    if (key == "density") return Backend::tr("Density");
    if (key == "height") return Backend::tr("Flame height");
    if (key == "saturation") return Backend::tr("Saturation");
    if (key == "background") return Backend::tr("Background");
    if (key == "colorA") return Backend::tr("First color");
    if (key == "colorB") return Backend::tr("Second color");
    if (key == "colorC") return Backend::tr("Third color");
    if (key == "reach") return Backend::tr("Reach");
    if (key == "smoothing") return Backend::tr("Smoothing");
    if (key == "floor") return Backend::tr("Brightness floor");
    return Backend::tr("Color");
}

} // namespace

Backend::Backend(const Options &options, QObject *parent)
    : QObject(parent), m_options(options), m_connection(&m_client, options.host, options.port, options.openrgb),
      m_engine(&m_client), m_pieces(this) {
    if (!m_options.configPath.isEmpty()) {
        QFile file(m_options.configPath);
        if (file.open(QIODevice::ReadOnly))
            m_doc = Document::fromJson(QJsonDocument::fromJson(file.readAll()).object());
    }
    if (!Effects::exists(m_doc.effect))
        m_doc.effect = Effects::ids().constFirst();

    if (m_options.demo && m_doc.pieces.isEmpty()) {
        // Three fans and a strip on the demo mainboard's headers, the way a
        // case is usually wired.
        for (int i = 0; i < 3; ++i) {
            Piece fan;
            fan.id = newId();
            fan.device = "ROG Mainboard#1";
            fan.zone = "Addressable 1";
            fan.component = i;
            fan.leds = 8;
            fan.kind = "fan";
            fan.shape = Piece::Ring;
            fan.w = fan.h = 34;
            fan.x = -1;
            m_doc.pieces << fan;
        }
        Piece strip;
        strip.id = newId();
        strip.device = "ROG Mainboard#1";
        strip.zone = "Addressable 2";
        strip.component = 0;
        strip.leds = 30;
        strip.kind = "strip";
        const QSizeF size = Layout::defaultSize(Piece::Strip, 30, nullptr);
        strip.w = size.width();
        strip.h = size.height();
        strip.x = -1;
        m_doc.pieces << strip;
    }

    // A first run, or a file from before profiles, has one profile.
    m_doc.profiles.insert(m_doc.profile, m_doc.profileJson());

    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(500);
    connect(&m_saveTimer, &QTimer::timeout, this, &Backend::save);

    connect(&m_client, &OpenRgbClient::devicesChanged, this, &Backend::syncDevices);
    connect(this, &Backend::devicesChanged, this, [this] { m_deviceModel.refresh(devices()); });
    connect(&m_client, &OpenRgbClient::stateChanged, this, [this] {
        if (m_client.state() == OpenRgbClient::Disconnected)
            m_headerAsks.clear();
    });
    connect(&m_connection, &Connection::statusChanged, this, &Backend::statusChanged);

    if (m_options.screenSource)
        m_screen = m_options.screenSource();
    else if (!m_options.demo)
        m_screen = Platform::screenSource();
    if (m_screen) {
        connect(m_screen.get(), &ScreenSource::grid, this, [](const ScreenGrid &grid) { ScreenFeed::instance().push(grid); });
        connect(m_screen.get(), &ScreenSource::stateChanged, this, [this] {
            if (m_screen->state() != ScreenSource::Live)
                ScreenFeed::instance().clear();
            if (!m_screen->detail().isEmpty())
                qInfo("lumen: screen glow: %s", qPrintable(m_screen->detail()));
            emit screenStateChanged();
        });
        connect(m_screen.get(), &ScreenSource::tokenChanged, this, [this](const QString &token) {
            m_doc.screenToken = token;
            scheduleSave();
        });
    }
    screenFrameMoved();

    if (m_options.updater) {
        connect(m_options.updater.get(), &Updater::changed, this, &Backend::updateChanged);
        m_options.updater->setAutomatic(m_doc.autoUpdate);
    }

    m_engine.setBrightness(m_doc.brightness);
    m_engine.setLightsOn(m_doc.lightsOn);
    applyEffect();
    if (m_options.connectNow)
        m_connection.start();
}

Backend::~Backend() {
    if (m_screen)
        m_screen->disconnect(this);
    // The client reports its socket closing as it is destroyed, after the
    // pieces and the engine already are; nothing here may hear that.
    m_client.disconnect(this);
    m_connection.disconnect(this);
    m_saveTimer.stop();
}

QString Backend::status() const {
    switch (m_connection.status()) {
    case Connection::Connecting: return "connecting";
    case Connection::Starting: return "starting";
    case Connection::Connected: return "connected";
    case Connection::Offline: return "offline";
    case Connection::Missing: return "missing";
    case Connection::Failed: return "failed";
    }
    return "connecting";
}

void Backend::retry() { m_connection.retry(); }

// --- Devices -----------------------------------------------------------

int Backend::deviceIndex(const QString &key) const {
    const int index = int(m_keys.indexOf(key));
    return index >= 0 && index < m_client.devices().size() && !m_client.devices()[index].name.isEmpty() ? index : -1;
}

const OpenRgb::Zone *Backend::zoneOf(const Piece &piece) const {
    const int d = deviceIndex(piece.device);
    if (d < 0)
        return nullptr;
    for (const OpenRgb::Zone &zone : m_client.devices()[d].zones) {
        if (zone.name == piece.zone)
            return &zone;
    }
    return nullptr;
}

QString Backend::deviceName(const QString &key) const {
    const int d = deviceIndex(key);
    return d < 0 ? QString() : m_client.devices()[d].name;
}

bool Backend::deviceControlled(const QString &key) const {
    const int d = deviceIndex(key);
    return d >= 0 && m_client.devices()[d].directMode() >= 0 && m_doc.devices.value(key).enabled;
}

int Backend::deviceCount() const {
    int count = 0;
    for (const OpenRgb::Device &device : m_client.devices())
        count += device.name.isEmpty() ? 0 : 1;
    return count;
}

int Backend::ledCount() const {
    int count = 0;
    for (const OpenRgb::Device &device : m_client.devices())
        count += device.ledCount();
    return count;
}

namespace {
// The device's own modes, for the quit setting: not Direct, which is
// Lumen's, and not Off, which the setting offers by itself.
QStringList ownModes(const OpenRgb::Device &device) {
    QStringList names;
    for (int m = 0; m < device.modes.size(); ++m) {
        const QString name = device.modes[m].name;
        if (m != device.directMode() && name.compare("Off", Qt::CaseInsensitive) != 0 && !names.contains(name))
            names << name;
    }
    return names;
}
} // namespace

QVariantList Backend::devices() const {
    QVariantList list;
    const QVector<OpenRgb::Device> &devices = m_client.devices();
    for (int d = 0; d < devices.size(); ++d) {
        const OpenRgb::Device &device = devices[d];
        if (device.name.isEmpty())
            continue;
        const QString key = m_keys.value(d);
        QVariantList zones;
        for (const OpenRgb::Zone &zone : device.zones) {
            QVector<const Piece *> owned;
            for (const Piece &piece : m_doc.pieces) {
                if (piece.device == key && piece.zone == zone.name)
                    owned << &piece;
            }
            std::sort(owned.begin(), owned.end(), [](const Piece *a, const Piece *b) { return a->component < b->component; });
            QVariantList pieces;
            int used = 0;
            for (const Piece *piece : owned) {
                used += piece->component >= 0 ? piece->leds : 0;
                pieces << QVariantMap{{"id", piece->id},     {"label", pieceLabel(*piece)},
                                      {"leds", piece->leds}, {"kind", piece->kind},
                                      {"placed", piece->placed}, {"component", piece->component >= 0}};
            }
            if (!zone.resizable() && zone.ledsCount == 0)
                continue;
            zones << QVariantMap{{"name", zone.name},
                                 {"leds", int(zone.ledsCount)},
                                 {"resizable", zone.resizable()},
                                 {"max", int(zone.ledsMax)},
                                 {"free", int(zone.ledsMax) - used},
                                 {"pieces", pieces}};
        }
        list << QVariantMap{{"key", key},
                            {"name", device.name},
                            {"vendor", device.vendor},
                            {"type", device.type},
                            {"typeName", typeName(device.type)},
                            {"enabled", m_doc.devices.value(key).enabled},
                            {"canDrive", device.directMode() >= 0},
                            {"quitMode", m_doc.devices.value(key).quitMode},
                            {"restoreMode", m_doc.devices.value(key).restoreMode},
                            {"modes", ownModes(device)},
                            {"ledCount", device.ledCount()},
                            {"zones", zones}};
    }
    return list;
}

QString Backend::newId() const { return QUuid::createUuid().toString(QUuid::WithoutBraces).left(8); }

void Backend::syncDevices() {
    const QVector<OpenRgb::Device> &devices = m_client.devices();
    m_keys = Layout::deviceKeys(devices);
    bool changed = false;

    for (int d = 0; d < devices.size(); ++d) {
        const OpenRgb::Device &device = devices[d];
        if (device.name.isEmpty())
            continue;
        const QString key = m_keys[d];
        if (!m_doc.devices.contains(key)) {
            m_doc.devices.insert(key, {});
            changed = true;
        }
        for (const OpenRgb::Zone &zone : device.zones) {
            Piece *whole = nullptr;
            bool hasComponents = false;
            for (Piece &piece : m_doc.pieces) {
                if (piece.device != key || piece.zone != zone.name)
                    continue;
                if (piece.component >= 0)
                    hasComponents = true;
                else
                    whole = &piece;
            }
            if (zone.resizable()) {
                // OpenRGB already knows what's on this header (set in its own
                // window): start from one strip of that length. Not when the
                // size is one Lumen asked for: then this list may only be
                // catching up with a strip the user has since removed.
                if (!hasComponents && zone.ledsCount > 0 && !m_headerAsks.contains(key + '/' + zone.name)) {
                    Piece strip;
                    strip.id = newId();
                    strip.device = key;
                    strip.zone = zone.name;
                    strip.component = 0;
                    strip.leds = int(zone.ledsCount);
                    strip.kind = "strip";
                    const QSizeF size = Layout::defaultSize(Piece::Strip, strip.leds, nullptr);
                    strip.w = size.width();
                    strip.h = size.height();
                    strip.x = -1;
                    m_doc.pieces << strip;
                    changed = true;
                }
                continue;
            }
            if (zone.ledsCount == 0)
                continue;
            if (!whole) {
                Piece piece;
                piece.id = newId();
                piece.device = key;
                piece.zone = zone.name;
                piece.leds = int(zone.ledsCount);
                piece.shape = Layout::defaultShape(device, zone);
                const QSizeF size = Layout::defaultSize(piece.shape, piece.leds, &zone);
                piece.w = size.width();
                piece.h = size.height();
                // Memory sticks stand upright.
                if (device.type == OpenRgb::Dram && piece.shape == Piece::Strip)
                    piece.rotation = 90;
                piece.x = -1;
                m_doc.pieces << piece;
                changed = true;
            } else if (whole->leds != int(zone.ledsCount)) {
                whole->leds = int(zone.ledsCount);
                changed = true;
            }
        }
    }

    // Lay out what is new: everything, the first time, or just the newcomers.
    QVector<Piece *> fresh;
    bool anyPositioned = false;
    for (Piece &piece : m_doc.pieces) {
        if (deviceIndex(piece.device) < 0)
            continue;
        if (piece.x < 0)
            fresh << &piece;
        else if (piece.placed)
            anyPositioned = true;
    }
    if (!fresh.isEmpty()) {
        auto rank = [this](const Piece *p) { return typeRank(m_client.devices()[deviceIndex(p->device)].type); };
        std::stable_sort(fresh.begin(), fresh.end(), [&](const Piece *a, const Piece *b) { return rank(a) < rank(b); });
        if (!anyPositioned) {
            Layout::arrange(fresh);
        } else {
            for (Piece *piece : fresh) {
                piece->x = Layout::CanvasWidth / 2;
                piece->y = Layout::CanvasHeight / 2;
            }
        }
        changed = true;
    }

    reconcileHeaders();
    takeControl();
    m_engine.rebuild(m_doc, m_keys);
    m_pieces.refresh();
    if (!m_selected.isEmpty() && (!piece(m_selected) || deviceIndex(piece(m_selected)->device) < 0))
        m_selected.clear();
    updatePlacement();
    emit devicesChanged();
    emit layoutChanged();
    emit selectionChanged();
    if (changed)
        scheduleSave();
}

void Backend::reconcileHeaders() {
    const QVector<OpenRgb::Device> &devices = m_client.devices();
    for (int d = 0; d < devices.size(); ++d) {
        const QString key = m_keys.value(d);
        if (devices[d].name.isEmpty() || !m_doc.devices.value(key).enabled)
            continue;
        for (int z = 0; z < devices[d].zones.size(); ++z) {
            const OpenRgb::Zone &zone = devices[d].zones[z];
            if (!zone.resizable())
                continue;
            // syncDevices() has already given a header OpenRGB sized itself
            // a strip, so one with no strips is one the user emptied: it
            // shrinks to nothing, or the next sync would bring a strip back.
            int want = 0;
            for (const Piece &piece : m_doc.pieces) {
                if (piece.device == key && piece.zone == zone.name && piece.component >= 0)
                    want += piece.leds;
            }
            want = qBound(int(zone.ledsMin), want, int(zone.ledsMax));
            // OpenRGB sends no notice after a resize, so until the next
            // device list the header is at the size last asked for. That also
            // keeps a server that won't take a size from being asked again
            // and again.
            const QString header = key + '/' + zone.name;
            const int current = m_headerAsks.value(header, int(zone.ledsCount));
            if (want != current) {
                m_headerAsks.insert(header, want);
                m_client.resizeZone(d, z, want);
            }
        }
    }
}

void Backend::takeControl() {
    const QHash<QString, QString> found = m_engine.takeControl(m_doc, m_keys);
    bool changed = false;
    for (auto it = found.begin(); it != found.end(); ++it) {
        if (m_doc.devices[it.key()].restoreMode != it.value()) {
            m_doc.devices[it.key()].restoreMode = it.value();
            changed = true;
        }
    }
    if (changed)
        scheduleSave();
}

void Backend::setDeviceEnabled(const QString &key, bool enabled) {
    if (!m_doc.devices.contains(key) || m_doc.devices[key].enabled == enabled)
        return;
    m_doc.devices[key].enabled = enabled;
    takeControl();
    reconcileHeaders();
    m_engine.rebuild(m_doc, m_keys);
    m_pieces.refresh();
    emit devicesChanged();
    emit selectionChanged();
    scheduleSave();
}

void Backend::setQuitMode(const QString &key, const QString &mode) {
    const bool known = mode.isEmpty() || mode == "keep" || mode == "off" || (mode.startsWith("mode:") && mode.size() > 5);
    if (!known || !m_doc.devices.contains(key) || m_doc.devices[key].quitMode == mode)
        return;
    m_doc.devices[key].quitMode = mode;
    emit devicesChanged();
    scheduleSave();
}

// --- Profiles ----------------------------------------------------------

QStringList Backend::profiles() const {
    QStringList names = m_doc.profiles.keys();
    std::sort(names.begin(), names.end(), [](const QString &a, const QString &b) { return a.localeAwareCompare(b) < 0; });
    return names;
}

bool Backend::profileNameFree(const QString &name) const {
    const QString trimmed = name.trimmed();
    return !trimmed.isEmpty() && !m_doc.profiles.contains(trimmed);
}

bool Backend::switchProfile(const QString &name) {
    if (!m_doc.profiles.contains(name))
        return false;
    if (name != m_doc.profile) {
        m_doc.profiles[m_doc.profile] = m_doc.profileJson();
        loadProfile(name);
    }
    return true;
}

bool Backend::saveProfileAs(const QString &name) {
    if (!profileNameFree(name))
        return false;
    m_doc.profiles[m_doc.profile] = m_doc.profileJson();
    m_doc.profile = name.trimmed();
    m_doc.profiles[m_doc.profile] = m_doc.profileJson();
    emit profilesChanged();
    save();
    return true;
}

bool Backend::renameProfile(const QString &name) {
    if (!profileNameFree(name))
        return false;
    m_doc.profiles.remove(m_doc.profile);
    m_doc.profile = name.trimmed();
    m_doc.profiles[m_doc.profile] = m_doc.profileJson();
    emit profilesChanged();
    save();
    return true;
}

bool Backend::deleteProfile(const QString &name) {
    if (!m_doc.profiles.contains(name) || m_doc.profiles.size() < 2)
        return false;
    m_doc.profiles.remove(name);
    if (name == m_doc.profile)
        loadProfile(profiles().constFirst());
    else
        emit profilesChanged();
    save();
    return true;
}

// Everything a whole new document needs, in the order start-up does it.
void Backend::loadProfile(const QString &name) {
    m_doc.profile = name;
    m_doc.applyProfile(m_doc.profiles.value(name));
    if (!Effects::exists(m_doc.effect))
        m_doc.effect = Effects::ids().constFirst();
    // Undo would bring back the other profile's pieces.
    m_undo.clear();
    m_redo.clear();
    m_inGesture = false;
    m_selected.clear();
    takeControl();
    reconcileHeaders();
    m_engine.setBrightness(m_doc.brightness);
    m_engine.setLightsOn(m_doc.lightsOn);
    applyEffect();
    screenFrameMoved();
    relayout();
    emit profilesChanged();
    emit effectChanged();
    emit effectValuesChanged();
    emit brightnessChanged();
    emit lightsOnChanged();
    emit devicesChanged();
    emit historyChanged();
    save();
}

// --- Effects -----------------------------------------------------------

QVariantList Backend::effects() const {
    QVariantList list;
    for (const QString &id : Effects::ids())
        list << QVariantMap{{"id", id}, {"name", effectName(id)}, {"description", effectDescription(id)},
                            {"defaults", Effects::defaults(id)}};
    return list;
}

QVariantList Backend::effectParams() const {
    QVariantList list;
    for (const EffectParam &param : Effects::params(m_doc.effect)) {
        const char *type = param.type == EffectParam::Color ? "color" : param.type == EffectParam::Angle ? "angle" : "number";
        // Settings in milliseconds or percent say so beside the number.
        const QString unit = param.key == "smoothing" ? "ms" : (param.key == "reach" || param.key == "floor") ? "%" : "";
        list << QVariantMap{{"key", param.key}, {"label", paramLabel(param.key)}, {"type", type},
                            {"min", param.min}, {"max", param.max}, {"unit", unit}};
    }
    return list;
}

QVariantMap Backend::effectValues() const { return Effects::sanitize(m_doc.effect, m_doc.params.value(m_doc.effect)); }

void Backend::applyEffect() {
    if (m_doc.effect == "screen")
        ScreenFeed::instance().setSmoothing(effectValues().value("smoothing").toInt());
    m_engine.setEffect(m_doc.effect, effectValues(), m_palette);
    updateScreen();
}

void Backend::updateScreen() {
    if (!m_screen)
        return;
    const bool wanted = m_doc.effect == "screen" && m_doc.lightsOn;
    const ScreenSource::State state = m_screen->state();
    if (wanted && state == ScreenSource::Idle)
        m_screen->start(m_doc.screenToken);
    else if (!wanted && state != ScreenSource::Idle)
        m_screen->stop();
}

QString Backend::screenState() const {
    if (!m_screen)
        return "off";
    switch (m_screen->state()) {
    case ScreenSource::Idle: return "off";
    case ScreenSource::Asking: return "asking";
    case ScreenSource::Live: return "live";
    case ScreenSource::Refused: return "refused";
    case ScreenSource::Unavailable: return "unavailable";
    case ScreenSource::Failed: return "failed";
    }
    return "off";
}

QVariantMap Backend::screenFrame() const {
    const ScreenFrame &f = m_doc.screen;
    return {{"x", f.x}, {"y", f.y}, {"w", f.w}, {"h", f.h}};
}

void Backend::screenFrameMoved() {
    const ScreenFrame &f = m_doc.screen;
    const double unit = Layout::CanvasHeight;
    // The effect reads the frame from the feed on every frame, so moving it
    // needs no new effect.
    ScreenFeed::instance().setFrame(QRectF((f.x - f.w / 2) / unit, (f.y - f.h / 2) / unit, f.w / unit, f.h / unit));
    emit screenFrameChanged();
}

void Backend::editScreen(const std::function<void(ScreenFrame &)> &change) {
    const QJsonObject before = m_doc.canvasJson();
    change(m_doc.screen);
    if (m_doc.canvasJson() == before)
        return;
    if (!m_inGesture)
        pushUndo(before);
    screenFrameMoved();
    scheduleSave();
}

void Backend::moveScreen(double x, double y) {
    editScreen([x, y](ScreenFrame &f) {
        f.x = qBound(0.0, std::round(x * 2) / 2, Layout::CanvasWidth);
        f.y = qBound(0.0, std::round(y * 2) / 2, Layout::CanvasHeight);
    });
}

void Backend::resizeScreen(double w, double h) {
    editScreen([w, h](ScreenFrame &f) {
        f.w = qBound(Layout::MinimumSize, std::round(w * 2) / 2, Layout::CanvasWidth);
        f.h = qBound(Layout::MinimumSize, std::round(h * 2) / 2, Layout::CanvasHeight);
    });
}

void Backend::chooseScreen() {
    if (!m_screen)
        return;
    m_doc.screenToken.clear();
    scheduleSave();
    m_screen->stop();
    updateScreen();
}

void Backend::selectEffect(const QString &id) {
    if (!Effects::exists(id) || id == m_doc.effect)
        return;
    m_doc.effect = id;
    applyEffect();
    emit effectChanged();
    emit effectValuesChanged();
    scheduleSave();
}

void Backend::stepEffect(int step) {
    const QStringList ids = Effects::ids();
    const int at = int(ids.indexOf(m_doc.effect));
    selectEffect(ids[((at + step) % ids.size() + ids.size()) % ids.size()]);
}

void Backend::setParam(const QString &key, const QVariant &value) {
    QVariantMap values = effectValues();
    if (!values.contains(key) || values.value(key) == value)
        return;
    values.insert(key, value);
    m_doc.params.insert(m_doc.effect, Effects::sanitize(m_doc.effect, values));
    applyEffect();
    emit effectValuesChanged();
    scheduleSave();
}

void Backend::resetEffect() {
    if (!m_doc.params.remove(m_doc.effect))
        return;
    applyEffect();
    emit effectValuesChanged();
    scheduleSave();
}

void Backend::setPalette(const QVector<QColor> &palette) {
    m_palette = palette;
    applyEffect();
    emit paletteChanged();
}

void Backend::retranslate() {
    emit effectsChanged();
    emit effectChanged();
    emit devicesChanged();
    emit selectionChanged();
    m_pieces.refresh();
}

void Backend::setBrightness(int percent) {
    percent = qBound(0, percent, 100);
    if (percent == m_doc.brightness)
        return;
    m_doc.brightness = percent;
    m_engine.setBrightness(percent);
    emit brightnessChanged();
    scheduleSave();
}

void Backend::setLightsOn(bool on) {
    if (on == m_doc.lightsOn)
        return;
    m_doc.lightsOn = on;
    m_engine.setLightsOn(on);
    updateScreen();
    emit lightsOnChanged();
    scheduleSave();
}

void Backend::setPreviewing(bool previewing) {
    if (previewing == m_previewing)
        return;
    m_previewing = previewing;
    m_engine.setPreviewing(previewing);
    emit previewingChanged();
}

// --- Pieces ------------------------------------------------------------

const Piece *Backend::piece(const QString &id) const {
    for (const Piece &piece : m_doc.pieces) {
        if (piece.id == id)
            return &piece;
    }
    return nullptr;
}

Piece *Backend::findPiece(const QString &id) { return const_cast<Piece *>(piece(id)); }

QString Backend::pieceLabel(const Piece &piece) const {
    if (piece.component >= 0) {
        int number = 1;
        for (const Piece &other : m_doc.pieces) {
            if (other.device == piece.device && other.zone == piece.zone && other.kind == piece.kind
                && other.component >= 0 && other.component < piece.component)
                ++number;
        }
        return piece.kind == "fan" ? tr("Fan %1").arg(number) : tr("Strip %1").arg(number);
    }
    const int d = deviceIndex(piece.device);
    if (d >= 0 && m_client.devices()[d].zones.size() == 1)
        return m_client.devices()[d].name;
    return piece.zone;
}

int Backend::placedCount() const {
    int count = 0;
    for (const Piece &piece : m_doc.pieces)
        count += piece.placed && deviceIndex(piece.device) >= 0 ? 1 : 0;
    return count;
}

QVariantMap Backend::selection() const {
    const Piece *p = piece(m_selected);
    if (!p)
        return {};
    const OpenRgb::Zone *zone = zoneOf(*p);
    int others = 0;
    for (const Piece &other : m_doc.pieces) {
        if (other.device == p->device && other.zone == p->zone && other.component >= 0 && other.id != p->id)
            others += other.leds;
    }
    return {{"id", p->id},
            {"label", pieceLabel(*p)},
            {"deviceName", deviceName(p->device)},
            {"zone", p->zone},
            {"shape", Layout::shapeName(p->shape)},
            {"reverse", p->reverse},
            {"rotation", p->rotation},
            {"w", p->w},
            {"h", p->h},
            {"leds", p->leds},
            {"maxLeds", zone ? int(zone->ledsMax) - others : p->leds},
            {"component", p->component >= 0},
            {"kind", p->kind},
            {"placed", p->placed},
            {"controlled", deviceControlled(p->device)}};
}

void Backend::selectNext(int step) {
    QStringList ids;
    for (const Piece &piece : std::as_const(m_doc.pieces)) {
        if (piece.placed && deviceIndex(piece.device) >= 0)
            ids << piece.id;
    }
    if (ids.isEmpty())
        return;
    const int at = int(ids.indexOf(m_selected));
    const int n = int(ids.size());
    select(ids[at < 0 ? (step > 0 ? 0 : n - 1) : ((at + step) % n + n) % n]);
}

void Backend::select(const QString &id) {
    const QString next = piece(id) ? id : QString();
    if (next == m_selected)
        return;
    m_selected = next;
    m_pieces.refresh();
    emit selectionChanged();
}

void Backend::relayout() {
    m_engine.rebuild(m_doc, m_keys);
    m_pieces.refresh();
    updatePlacement();
    emit layoutChanged();
    emit selectionChanged();
    scheduleSave();
}

void Backend::updatePlacement() {
    QStringList placed;
    for (const Piece &piece : std::as_const(m_doc.pieces)) {
        if (piece.placed)
            placed << piece.id;
    }
    if (placed != m_placedIds) {
        m_placedIds = placed;
        emit placementChanged();
    }
}

void Backend::componentsChanged() {
    reconcileHeaders();
    relayout();
    emit devicesChanged();
}

void Backend::editPiece(const QString &id, const std::function<void(Piece &)> &change) {
    Piece *p = findPiece(id);
    if (!p)
        return;
    const QJsonObject before = m_doc.canvasJson();
    change(*p);
    if (m_doc.canvasJson() == before)
        return;
    if (!m_inGesture)
        pushUndo(before);
    relayout();
}

void Backend::beginGesture() {
    if (m_inGesture)
        return;
    m_inGesture = true;
    m_gestureStart = m_doc.canvasJson();
}

void Backend::endGesture() {
    if (!m_inGesture)
        return;
    m_inGesture = false;
    if (m_doc.canvasJson() != m_gestureStart)
        pushUndo(m_gestureStart);
}

void Backend::movePiece(const QString &id, double x, double y) {
    editPiece(id, [x, y](Piece &p) {
        p.x = qBound(0.0, std::round(x * 2) / 2, Layout::CanvasWidth);
        p.y = qBound(0.0, std::round(y * 2) / 2, Layout::CanvasHeight);
    });
}

void Backend::resizePiece(const QString &id, double w, double h) {
    editPiece(id, [w, h](Piece &p) {
        p.w = qBound(Layout::MinimumSize, std::round(w * 2) / 2, Layout::CanvasWidth * 1.5);
        p.h = qBound(Layout::MinimumSize, std::round(h * 2) / 2, Layout::CanvasWidth * 1.5);
    });
}

void Backend::setRotation(const QString &id, double degrees) {
    editPiece(id, [degrees](Piece &p) {
        const double turned = std::fmod(degrees, 360.0);
        p.rotation = std::round(turned < 0 ? turned + 360 : turned);
    });
}

void Backend::nudge(double dx, double dy) {
    if (const Piece *p = piece(m_selected))
        movePiece(m_selected, p->x + dx, p->y + dy);
}

void Backend::rotateSelected(double degrees) {
    if (const Piece *p = piece(m_selected))
        setRotation(m_selected, p->rotation + degrees);
}

void Backend::setShape(const QString &id, const QString &shape) {
    const OpenRgb::Zone *zone = piece(id) ? zoneOf(*piece(id)) : nullptr;
    editPiece(id, [&](Piece &p) {
        const Piece::Shape next = Layout::shapeFromName(shape);
        if (p.shape == next)
            return;
        p.shape = next;
        const QSizeF size = Layout::defaultSize(next, p.leds, p.component < 0 ? zone : nullptr);
        p.w = size.width();
        p.h = size.height();
    });
}

void Backend::setReverse(const QString &id, bool reverse) {
    editPiece(id, [reverse](Piece &p) { p.reverse = reverse; });
}

void Backend::setPlaced(const QString &id, bool placed) {
    editPiece(id, [placed](Piece &p) { p.placed = placed; });
    if (placed)
        select(id);
    else if (id == m_selected)
        clearSelection();
}

void Backend::arrange() {
    QVector<Piece *> placed;
    for (Piece &piece : m_doc.pieces) {
        if (piece.placed && deviceIndex(piece.device) >= 0)
            placed << &piece;
    }
    if (placed.isEmpty())
        return;
    const QJsonObject before = m_doc.canvasJson();
    auto rank = [this](const Piece *p) { return typeRank(m_client.devices()[deviceIndex(p->device)].type); };
    std::stable_sort(placed.begin(), placed.end(), [&](const Piece *a, const Piece *b) { return rank(a) < rank(b); });
    Layout::arrange(placed);
    if (m_doc.canvasJson() != before)
        pushUndo(before);
    relayout();
}

void Backend::identify(const QString &id) {
    for (int i = 0; i < m_doc.pieces.size(); ++i) {
        if (m_doc.pieces[i].id == id)
            m_engine.identify(i);
    }
}

QString Backend::addComponent(const QString &deviceKey, const QString &zoneName, const QString &kind) {
    const int d = deviceIndex(deviceKey);
    if (d < 0)
        return {};
    const OpenRgb::Zone *zone = nullptr;
    for (const OpenRgb::Zone &z : m_client.devices()[d].zones) {
        if (z.name == zoneName && z.resizable())
            zone = &z;
    }
    if (!zone)
        return {};
    int count = 0, used = 0;
    for (const Piece &piece : m_doc.pieces) {
        if (piece.device == deviceKey && piece.zone == zoneName && piece.component >= 0) {
            ++count;
            used += piece.leds;
        }
    }
    const int leds = qMin(kind == "fan" ? 8 : 20, int(zone->ledsMax) - used);
    if (leds <= 0)
        return {};
    const QJsonObject before = m_doc.canvasJson();
    Piece piece;
    piece.id = newId();
    piece.device = deviceKey;
    piece.zone = zoneName;
    piece.component = count;
    piece.leds = leds;
    piece.kind = kind == "fan" ? "fan" : "strip";
    piece.shape = kind == "fan" ? Piece::Ring : Piece::Strip;
    const QSizeF size = Layout::defaultSize(piece.shape, leds, nullptr);
    piece.w = size.width();
    piece.h = size.height();
    piece.x = Layout::CanvasWidth / 2;
    piece.y = Layout::CanvasHeight / 2;
    m_doc.pieces << piece;
    pushUndo(before);
    m_selected = piece.id;
    componentsChanged();
    return piece.id;
}

void Backend::removeComponent(const QString &id) {
    const Piece *p = piece(id);
    if (!p || p->component < 0)
        return;
    const QJsonObject before = m_doc.canvasJson();
    const QString device = p->device, zone = p->zone;
    m_doc.pieces.erase(std::remove_if(m_doc.pieces.begin(), m_doc.pieces.end(), [&](const Piece &x) { return x.id == id; }),
                       m_doc.pieces.end());
    // Close the gap in the chain.
    QVector<Piece *> chain;
    for (Piece &piece : m_doc.pieces) {
        if (piece.device == device && piece.zone == zone && piece.component >= 0)
            chain << &piece;
    }
    std::sort(chain.begin(), chain.end(), [](const Piece *a, const Piece *b) { return a->component < b->component; });
    for (int i = 0; i < chain.size(); ++i)
        chain[i]->component = i;
    pushUndo(before);
    if (m_selected == id)
        m_selected.clear();
    componentsChanged();
}

void Backend::setComponentLeds(const QString &id, int leds) {
    const Piece *p = piece(id);
    if (!p || p->component < 0)
        return;
    const OpenRgb::Zone *zone = zoneOf(*p);
    int others = 0;
    for (const Piece &other : m_doc.pieces) {
        if (other.device == p->device && other.zone == p->zone && other.component >= 0 && other.id != id)
            others += other.leds;
    }
    const int limit = zone ? int(zone->ledsMax) - others : 300;
    leds = qBound(1, leds, qMax(1, limit));
    if (leds == p->leds)
        return;
    const QJsonObject before = m_doc.canvasJson();
    findPiece(id)->leds = leds;
    if (!m_inGesture)
        pushUndo(before);
    componentsChanged();
}

// --- History -----------------------------------------------------------

void Backend::pushUndo(const QJsonObject &snapshot) {
    m_undo << snapshot;
    while (m_undo.size() > 100)
        m_undo.removeFirst();
    m_redo.clear();
    emit historyChanged();
}

void Backend::undo() {
    if (m_undo.isEmpty())
        return;
    m_redo << m_doc.canvasJson();
    m_doc.setCanvasJson(m_undo.takeLast());
    if (!piece(m_selected))
        m_selected.clear();
    componentsChanged();
    screenFrameMoved();
    emit historyChanged();
}

void Backend::redo() {
    if (m_redo.isEmpty())
        return;
    m_undo << m_doc.canvasJson();
    m_doc.setCanvasJson(m_redo.takeLast());
    if (!piece(m_selected))
        m_selected.clear();
    componentsChanged();
    screenFrameMoved();
    emit historyChanged();
}

// --- Saving and the desktop --------------------------------------------

void Backend::scheduleSave() {
    if (!m_options.configPath.isEmpty())
        m_saveTimer.start();
}

void Backend::save() {
    if (m_options.configPath.isEmpty())
        return;
    QDir().mkpath(QFileInfo(m_options.configPath).absolutePath());
    QSaveFile file(m_options.configPath);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(QJsonDocument(m_doc.toJson()).toJson(QJsonDocument::Indented));
    file.commit();
}

bool Backend::startAtLogin() const { return m_options.autostart && m_options.autostart->enabled(); }

void Backend::setStartAtLogin(bool on) {
    if (!m_options.autostart || on == startAtLogin())
        return;
    if (!m_options.autostart->setEnabled(on))
        qWarning("lumen: couldn't change starting with the desktop");
    // Also after a failure, so a switch the user flipped shows what's true.
    emit startAtLoginChanged();
}

void Backend::setAutoUpdate(bool on) {
    if (on == m_doc.autoUpdate)
        return;
    m_doc.autoUpdate = on;
    if (m_options.updater)
        m_options.updater->setAutomatic(on);
    scheduleSave();
    emit updateChanged();
}

QString Backend::updateState() const {
    // Not from state(), which passes through Checking (and maybe Failed) at
    // each later check: the button stays.
    if (m_options.updater && m_options.updater->installed())
        return "ready";
    if (m_options.updater && m_options.updater->available())
        return "available";
    return {};
}

QString Backend::updateVersion() const { return m_options.updater ? m_options.updater->newVersion() : QString(); }

QString Backend::updatePage() const {
    return m_options.updater ? m_options.updater->releasePage().toString() : QString();
}

QJsonObject Backend::statusJson() const {
    QJsonArray devices;
    for (const QVariant &device : this->devices()) {
        const QVariantMap map = device.toMap();
        devices << QJsonObject{{"name", map.value("name").toString()},
                               {"type", map.value("typeName").toString()},
                               {"leds", map.value("ledCount").toInt()},
                               {"enabled", map.value("enabled").toBool()}};
    }
    return {{"status", status()},  {"effect", m_doc.effect},       {"brightness", m_doc.brightness},
            {"lightsOn", m_doc.lightsOn}, {"devices", devices}, {"profile", m_doc.profile},
            {"profiles", QJsonArray::fromStringList(profiles())}};
}

void Backend::shutdown() {
    if (m_screen)
        m_screen->stop();
    m_saveTimer.stop();
    save();
    m_engine.releaseAll(m_doc, m_keys);
    m_client.flush(500);
    if (m_connection.startedServer()) {
        // OpenRGB applies a mode on its own thread per device; give it a
        // moment before stopping it, or the hand-back is lost.
        QThread::msleep(300);
    }
    m_client.disconnectFromServer();
    m_connection.stopServer();
}
