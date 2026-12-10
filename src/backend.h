#pragma once

#include <QColor>
#include <QHash>
#include <QJsonArray>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

#include "connection.h"
#include "devicemodel.h"
#include "engine.h"
#include "layout.h"
#include "openrgbclient.h"
#include "piecemodel.h"
#include "platform.h"
#include "screensource.h"
#include "updater.h"

// The app's state and actions, for the window: the connection to OpenRGB,
// the devices, the pieces on the canvas, the effect and its settings. It
// keeps the document saved, and keeps the lights running with or without a
// window.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString failure READ failure NOTIFY statusChanged)
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(int deviceCount READ deviceCount NOTIFY devicesChanged)
    Q_PROPERTY(int ledCount READ ledCount NOTIFY devicesChanged)
    Q_PROPERTY(QObject *pieces READ pieces CONSTANT)
    // The same devices as a model the Devices list updates in place.
    Q_PROPERTY(QObject *deviceModel READ deviceModel CONSTANT)
    Q_PROPERTY(int placedCount READ placedCount NOTIFY layoutChanged)
    Q_PROPERTY(int pieceCount READ pieceCount NOTIFY layoutChanged)
    // Which pieces are on the canvas, apart from the device list, so a drag
    // doesn't rebuild the list on every move.
    Q_PROPERTY(QStringList placedIds READ placedIds NOTIFY placementChanged)
    Q_PROPERTY(QVariantList effects READ effects NOTIFY effectsChanged)
    Q_PROPERTY(QString effect READ effect NOTIFY effectChanged)
    Q_PROPERTY(QVariantList effectParams READ effectParams NOTIFY effectChanged)
    Q_PROPERTY(QVariantMap effectValues READ effectValues NOTIFY effectValuesChanged)
    Q_PROPERTY(int brightness READ brightness WRITE setBrightness NOTIFY brightnessChanged)
    Q_PROPERTY(bool lightsOn READ lightsOn WRITE setLightsOn NOTIFY lightsOnChanged)
    Q_PROPERTY(QString selected READ selected NOTIFY selectionChanged)
    Q_PROPERTY(QVariantMap selection READ selection NOTIFY selectionChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
    Q_PROPERTY(bool startAtLogin READ startAtLogin WRITE setStartAtLogin NOTIFY startAtLoginChanged)
    Q_PROPERTY(bool previewing READ previewing WRITE setPreviewing NOTIFY previewingChanged)
    Q_PROPERTY(bool demo READ demo CONSTANT)
    Q_PROPERTY(double canvasWidth READ canvasWidth CONSTANT)
    Q_PROPERTY(double canvasHeight READ canvasHeight CONSTANT)
    // Screen glow: where the monitor sits on the canvas (x, y center, w, h),
    // and how capturing the screen is going.
    Q_PROPERTY(QVariantMap screenFrame READ screenFrame NOTIFY screenFrameChanged)
    Q_PROPERTY(QString screenState READ screenState NOTIFY screenStateChanged)
    Q_PROPERTY(QString screenDetail READ screenDetail NOTIFY screenStateChanged)
    Q_PROPERTY(QStringList profiles READ profiles NOTIFY profilesChanged)
    Q_PROPERTY(QString profile READ profile NOTIFY profilesChanged)
    // Updates (an AppImage only; see Updater). updateState is "ready" once a
    // new version is installed for the next start, "available" when it can
    // only be downloaded by hand, otherwise empty.
    Q_PROPERTY(bool canUpdate READ canUpdate CONSTANT)
    // False where Lumen only says a new version is out (Windows for now).
    Q_PROPERTY(bool updateInstalls READ updateInstalls CONSTANT)
    Q_PROPERTY(bool autoUpdate READ autoUpdate WRITE setAutoUpdate NOTIFY updateChanged)
    Q_PROPERTY(QString updateState READ updateState NOTIFY updateChanged)
    Q_PROPERTY(QString updateVersion READ updateVersion NOTIFY updateChanged)
    Q_PROPERTY(QString updatePage READ updatePage NOTIFY updateChanged)

public:
    struct Options {
        // Where the document is saved; empty keeps it in memory only.
        QString configPath;
        QString host = "127.0.0.1";
        quint16 port = 6742;
        // The openrgb binary to start when nothing listens; empty never starts one.
        QString openrgb;
        // The desktop's start-at-login entry; null turns the choice off.
        std::shared_ptr<Autostart> autostart;
        bool demo = false;
        // Tests and look runs don't connect until asked.
        bool connectNow = true;
        // Where Screen glow's pictures come from; empty uses the platform's
        // (see platform.h), except in the demo, which never captures the real
        // screen.
        std::function<std::unique_ptr<ScreenSource>()> screenSource;
        // Keeps the AppImage up to date; null where Lumen doesn't update
        // itself.
        std::shared_ptr<Updater> updater;
    };

    explicit Backend(const Options &options, QObject *parent = nullptr);
    ~Backend() override;

    QString status() const;
    QString failure() const { return m_connection.detail(); }
    QVariantList devices() const;
    int deviceCount() const;
    int ledCount() const;
    QObject *pieces() { return &m_pieces; }
    QObject *deviceModel() { return &m_deviceModel; }
    int placedCount() const;
    int pieceCount() const { return m_pieces.rowCount(); }
    QStringList placedIds() const { return m_placedIds; }
    QVariantList effects() const;
    QString effect() const { return m_doc.effect; }
    QVariantList effectParams() const;
    QVariantMap effectValues() const;
    int brightness() const { return m_doc.brightness; }
    void setBrightness(int percent);
    bool lightsOn() const { return m_doc.lightsOn; }
    void setLightsOn(bool on);
    QString selected() const { return m_selected; }
    QVariantMap selection() const;
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    bool startAtLogin() const;
    bool canUpdate() const { return bool(m_options.updater); }
    bool updateInstalls() const { return m_options.updater && m_options.updater->installs(); }
    bool autoUpdate() const { return m_doc.autoUpdate; }
    void setAutoUpdate(bool on);
    QString updateState() const;
    QString updateVersion() const;
    QString updatePage() const;
    void setStartAtLogin(bool on);
    bool previewing() const { return m_previewing; }
    void setPreviewing(bool previewing);
    bool demo() const { return m_options.demo; }
    double canvasWidth() const { return Layout::CanvasWidth; }
    double canvasHeight() const { return Layout::CanvasHeight; }

    Q_INVOKABLE void retry();
    Q_INVOKABLE void selectEffect(const QString &id);
    Q_INVOKABLE void stepEffect(int step);
    Q_INVOKABLE void setParam(const QString &key, const QVariant &value);
    Q_INVOKABLE void resetEffect();
    Q_INVOKABLE void toggleLights() { setLightsOn(!lightsOn()); }

    Q_INVOKABLE void select(const QString &id);
    Q_INVOKABLE void clearSelection() { select({}); }
    // The next (or previous) piece on the canvas, for Tab and Shift+Tab.
    Q_INVOKABLE void selectNext(int step);
    // A drag or a slider is one gesture, so it is one step to undo.
    Q_INVOKABLE void beginGesture();
    Q_INVOKABLE void endGesture();
    Q_INVOKABLE void movePiece(const QString &id, double x, double y);
    Q_INVOKABLE void resizePiece(const QString &id, double w, double h);
    Q_INVOKABLE void setRotation(const QString &id, double degrees);
    Q_INVOKABLE void nudge(double dx, double dy);
    Q_INVOKABLE void rotateSelected(double degrees);
    Q_INVOKABLE void setShape(const QString &id, const QString &shape);
    Q_INVOKABLE void setReverse(const QString &id, bool reverse);
    Q_INVOKABLE void setPlaced(const QString &id, bool placed);
    Q_INVOKABLE void arrange();
    Q_INVOKABLE void identify(const QString &id);

    Q_INVOKABLE void setDeviceEnabled(const QString &key, bool enabled);
    // "", "keep", "off" or "mode:<name>"; see DeviceSettings::quitMode.
    Q_INVOKABLE void setQuitMode(const QString &key, const QString &mode);

    // Profiles: whole saved setups. Changes go into the active one.
    Q_INVOKABLE bool switchProfile(const QString &name);
    // Copies the current setup under a new name and makes it active.
    Q_INVOKABLE bool saveProfileAs(const QString &name);
    Q_INVOKABLE bool renameProfile(const QString &name);
    Q_INVOKABLE bool deleteProfile(const QString &name);
    // Whether a name can be given to a new or renamed profile.
    Q_INVOKABLE bool profileNameFree(const QString &name) const;
    Q_INVOKABLE QString addComponent(const QString &deviceKey, const QString &zone, const QString &kind);
    Q_INVOKABLE void removeComponent(const QString &id);
    Q_INVOKABLE void setComponentLeds(const QString &id, int leds);

    // The screen frame, moved or resized like a piece, as one step to undo.
    Q_INVOKABLE void moveScreen(double x, double y);
    Q_INVOKABLE void resizeScreen(double w, double h);
    // Forgets the screen picked before and shows the desktop's picker.
    Q_INVOKABLE void chooseScreen();

    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void quit() { emit quitRequested(); }
    // Quits and starts the updated AppImage.
    Q_INVOKABLE void restartToUpdate() { emit restartRequested(); }

    // For the painted items.
    Engine *engine() { return &m_engine; }
    QVector<QColor> palette() const { return m_palette; }
    void setPalette(const QVector<QColor> &palette);
    // Re-reads the translated names after a language switch.
    void retranslate();
    // Hands the devices back, saves, and stops a server Lumen started.
    void shutdown();
    // What the command line's `lumen status` prints.
    QJsonObject statusJson() const;
    QVariantMap screenFrame() const;
    // "off", "asking", "live", "refused", "unavailable" or "failed".
    QString screenState() const;
    QString screenDetail() const { return m_screen ? m_screen->detail() : QString(); }
    QStringList profiles() const;
    QString profile() const { return m_doc.profile; }
    const Document &document() const { return m_doc; }
    const Piece *piece(const QString &id) const;
    QString pieceLabel(const Piece &piece) const;
    QString deviceName(const QString &key) const;
    bool deviceControlled(const QString &key) const;

signals:
    void statusChanged();
    void devicesChanged();
    void layoutChanged();
    void placementChanged();
    void effectsChanged();
    void effectChanged();
    void effectValuesChanged();
    void brightnessChanged();
    void lightsOnChanged();
    void selectionChanged();
    void historyChanged();
    void startAtLoginChanged();
    void previewingChanged();
    void paletteChanged();
    void quitRequested();
    void restartRequested();
    void updateChanged();
    void screenFrameChanged();
    void screenStateChanged();
    void profilesChanged();

private:
    void syncDevices();
    void reconcileHeaders();
    // Applies a change to one piece, as one step to undo unless a gesture
    // is under way.
    void editPiece(const QString &id, const std::function<void(Piece &)> &change);
    // After any change to the pieces: the engine's map, the model, the save.
    void relayout();
    // Tells the device list which pieces are on the canvas, when that changed.
    void updatePlacement();
    // After a change to a header's components: its size on the server too.
    void componentsChanged();
    void pushUndo(const QJsonObject &snapshot);
    void scheduleSave();
    void save();
    void applyEffect();
    void loadProfile(const QString &name);
    // Captures the screen while Screen glow plays with the lights on, and
    // only then.
    void updateScreen();
    void editScreen(const std::function<void(ScreenFrame &)> &change);
    // After the screen frame changed: the effect's copy and the window's.
    void screenFrameMoved();
    void takeControl();
    Piece *findPiece(const QString &id);
    int deviceIndex(const QString &key) const;
    const OpenRgb::Zone *zoneOf(const Piece &piece) const;
    QString newId() const;

    Options m_options;
    Document m_doc;
    OpenRgbClient m_client;
    Connection m_connection;
    Engine m_engine;
    PieceModel m_pieces;
    DeviceModel m_deviceModel;
    QStringList m_keys;
    QString m_selected;
    QVector<QColor> m_palette;
    QList<QJsonObject> m_undo;
    QList<QJsonObject> m_redo;
    QJsonObject m_gestureStart;
    bool m_inGesture = false;
    bool m_previewing = false;
    QTimer m_saveTimer;
    // The size each header ("key/zone") was last asked for on this
    // connection: its size until OpenRGB's device list catches up.
    QHash<QString, int> m_headerAsks;
    QStringList m_placedIds;
    std::unique_ptr<ScreenSource> m_screen;
};
