#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QHash>
#include <QLocalSocket>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVariantMap>

// Follows the Omarchy theme live: its whole palette, whether it is light or
// dark, and Hyprland's window rounding as radius. Without an Omarchy theme it
// follows the desktop instead (Windows, or a Linux desktop): light or dark,
// and its accent color where it has one.
class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
    Q_PROPERTY(QColor accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(QColor background READ background NOTIFY changed)
    Q_PROPERTY(QColor foreground READ foreground NOTIFY changed)
    Q_PROPERTY(QVariantMap colors READ colors NOTIFY changed)
    Q_PROPERTY(bool light READ light NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)

public:
    // What the desktop asks for, used when there is no Omarchy theme.
    struct SystemLook {
        bool light = false;
        // Invalid: the desktop has none, so Lumen's yellow.
        QColor accent;
        int radius = 0;
        bool operator==(const SystemLook &o) const {
            return light == o.light && accent == o.accent && radius == o.radius;
        }
    };

    // Tests pass a temp directory, a fake hyprctl, and their own event socket.
    // Only the default one (no directory) follows the desktop by itself.
    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr, const QString &hyprctl = {},
                   const QString &hyprlandEvents = {});
    ~Theme() override;

    QColor accent() const { return color("accent"); }
    QColor accentForeground() const;
    QColor background() const { return color("background"); }
    QColor foreground() const { return color("foreground"); }
    QVariantMap colors() const;
    bool light() const { return m_colors.isEmpty() ? m_system.light : m_light; }
    int radius() const;
    SystemLook systemLook() const { return m_system; }
    // What the desktop asks for; tests and look runs set it themselves.
    void setSystemLook(const SystemLook &look);

    struct Palette {
        QHash<QString, QColor> colors;
        bool light = false;
    };
    static Palette readThemeColors(const QString &path);

signals:
    void changed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QColor color(const QString &key) const;
    void reload();
    void refreshRounding();
    void followSystem();

    QString m_directory;
    QHash<QString, QColor> m_colors;
    bool m_light = false;
    SystemLook m_system;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_hyprctl;
    int m_radius = 0;
    bool m_roundingAgain = false;
    QProcess m_roundingProcess;
    QTimer m_roundingTimeout;
    QLocalSocket m_events;
    QTimer m_reconnect;
};
