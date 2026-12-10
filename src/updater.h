#pragma once

// Keeps an AppImage up to date from the project's GitHub releases.
//
// Once a day (and on demand) it reads SHA256SUMS from the latest release,
// which names the AppImage and so its version. When that version is newer it
// downloads the AppImage beside the running one, checks it against the sum,
// and moves it over the running file: the running Lumen keeps its own copy
// open, and the next start is the new version. Where the folder can't be
// written, it only says a new version exists.
//
// Only an AppImage updates itself. The Windows installer's Lumen only says a
// new version is out (no file to replace). A distro package or a build from
// source is updated the way it was installed, so it gets no Updater (see
// Platform::updateTarget).

#include <QByteArray>
#include <QCryptographicHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QSaveFile>
#include <QTimer>
#include <QUrl>
#include <memory>
#include <optional>

class QNetworkReply;

class Updater : public QObject {
    Q_OBJECT
public:
    struct Options {
        // The releases page; latest/download/<file> and download/v<x>/<file>
        // are under it.
        QUrl releases = QUrl("https://github.com/Faultygaming/Lumen/releases");
        // The end of the release file's name after "Lumen-<version>".
        QString assetSuffix = "-x86_64.AppImage";
        // The file to replace (normally $APPIMAGE); empty only says a new
        // version is out.
        QString target;
        // The running version.
        QString version;
        // How long after start the first automatic check waits, and the time
        // between checks.
        int firstDelayMs = 60 * 1000;
        int intervalMs = 24 * 60 * 60 * 1000;
    };

    enum class State {
        Idle,       // nothing checked yet
        Checking,   // reading SHA256SUMS
        UpToDate,   // nothing newer (or no release at all)
        Downloading,
        Ready,      // the new version replaced the file; it runs from the next start
        Available,  // newer, but the folder can't be written: only say so
        Failed,     // see error()
    };
    Q_ENUM(State)

    struct Release {
        QString version;
        QString file;
        QByteArray sha256; // hex, lower case
    };

    explicit Updater(const Options &options, QObject *parent = nullptr);
    ~Updater() override;

    // The newest line for files ending in assetSuffix in a SHA256SUMS file
    // (sha256sum's format); none when there's no well-formed one.
    static std::optional<Release> pick(const QByteArray &sums, const QString &assetSuffix = "-x86_64.AppImage");
    // Compares dotted version numbers: <0, 0 or >0.
    static int compare(const QString &a, const QString &b);

    // Checks now, and installs a newer version. Does nothing while busy.
    void check();
    // Checks once a day while on, the first time shortly after.
    void setAutomatic(bool on);
    bool automatic() const { return m_timer.isActive(); }

    State state() const { return m_state; }
    bool busy() const { return m_state == State::Checking || m_state == State::Downloading; }
    // This run has put a new version in the file; stays true through later
    // checks, failed ones included.
    bool installed() const { return m_installedNew; }
    // A newer version is out, but this Lumen doesn't (or can't) install it.
    bool available() const { return m_available && !m_installedNew; }
    QString newVersion() const { return m_release ? m_release->version : QString(); }
    QString error() const { return m_error; }
    QString target() const { return m_options.target; }
    // Installs updates, rather than only saying they're out.
    bool installs() const { return !m_options.target.isEmpty(); }
    QUrl releasePage() const;

signals:
    void changed();
    // A check (and any download) has ended; see state().
    void finished();

private:
    QNetworkReply *get(const QUrl &url);
    void onSums(QNetworkReply *reply);
    void download();
    void onDownloaded(QNetworkReply *reply);
    void setState(State state, const QString &error = {});

    Options m_options;
    QNetworkAccessManager m_network;
    QTimer m_timer;
    State m_state = State::Idle;
    QString m_error;
    std::optional<Release> m_release;
    // The version now in the file, once this run has replaced it.
    QString m_installed;
    bool m_installedNew = false;
    bool m_available = false;
    QPointer<QNetworkReply> m_reply;
    std::unique_ptr<QSaveFile> m_file;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    qint64 m_received = 0;
};
