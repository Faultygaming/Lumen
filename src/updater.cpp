#include "updater.h"

#include <QDir>
#include <QFileInfo>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>

namespace {

// Far above the real sizes; a reply past them isn't what was asked for.
constexpr qint64 MaxSumsBytes = 64 * 1024;
constexpr qint64 MaxAppImageBytes = 1024LL * 1024 * 1024;

} // namespace

Updater::Updater(const Options &options, QObject *parent) : QObject(parent), m_options(options) {
    m_timer.setSingleShot(false);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        if (m_timer.interval() != m_options.intervalMs)
            m_timer.start(m_options.intervalMs);
        check();
    });
}

Updater::~Updater() {
    if (m_reply)
        m_reply->abort();
    if (m_file)
        m_file->cancelWriting();
}

std::optional<Updater::Release> Updater::pick(const QByteArray &sums, const QString &assetSuffix) {
    const QRegularExpression line("^([0-9a-fA-F]{64}) [ *](Lumen-([0-9]+(?:\\.[0-9]+){1,3})"
                                  + QRegularExpression::escape(assetSuffix) + ")$");
    std::optional<Release> best;
    for (const QByteArray &raw : sums.split('\n')) {
        const QRegularExpressionMatch m = line.match(QString::fromUtf8(raw).trimmed());
        if (!m.hasMatch())
            continue;
        Release release{m.captured(3), m.captured(2), m.captured(1).toLower().toLatin1()};
        if (!best || compare(release.version, best->version) > 0)
            best = release;
    }
    return best;
}

int Updater::compare(const QString &a, const QString &b) {
    const QStringList x = a.split('.');
    const QStringList y = b.split('.');
    for (int i = 0; i < qMax(x.size(), y.size()); ++i) {
        const int p = x.value(i, "0").toInt();
        const int q = y.value(i, "0").toInt();
        if (p != q)
            return p < q ? -1 : 1;
    }
    return 0;
}

QUrl Updater::releasePage() const {
    QUrl url = m_options.releases;
    url.setPath(url.path() + (m_release ? "/tag/v" + m_release->version : QString("/latest")));
    return url;
}

void Updater::setAutomatic(bool on) {
    if (!on)
        m_timer.stop();
    else if (!m_timer.isActive())
        m_timer.start(m_options.firstDelayMs);
}

QNetworkReply *Updater::get(const QUrl &url) {
    QNetworkRequest request(url);
    // HTTPS to HTTP is refused, as is a long chain of redirects.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setMaximumRedirectsAllowed(10);
    request.setTransferTimeout(60 * 1000);
    request.setHeader(QNetworkRequest::UserAgentHeader, QString("Lumen/%1").arg(m_options.version));
    return m_network.get(request);
}

void Updater::check() {
    if (busy())
        return;
    setState(State::Checking);
    QUrl url = m_options.releases;
    url.setPath(url.path() + "/latest/download/SHA256SUMS");
    QNetworkReply *reply = get(url);
    m_reply = reply;
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
        if (received > MaxSumsBytes)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] { onSums(reply); });
}

void Updater::onSums(QNetworkReply *reply) {
    reply->deleteLater();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    // No release yet, or none marked latest: nothing to update to.
    if (status == 404) {
        setState(m_installedNew ? State::Ready : State::UpToDate);
        emit finished();
        return;
    }
    if (reply->error() != QNetworkReply::NoError) {
        setState(State::Failed, reply->errorString());
        emit finished();
        return;
    }
    const std::optional<Release> release = pick(reply->readAll(), m_options.assetSuffix);
    if (!release || compare(release->version, m_installed.isEmpty() ? m_options.version : m_installed) <= 0) {
        setState(m_installedNew ? State::Ready : State::UpToDate);
        emit finished();
        return;
    }
    m_release = release;
    if (!installs() || !QFileInfo(QFileInfo(m_options.target).absolutePath()).isWritable()) {
        m_available = true;
        setState(State::Available);
        emit finished();
        return;
    }
    download();
}

void Updater::download() {
    // QSaveFile writes beside the AppImage and renames over it on commit, so
    // the running file is never written into, and a failed download leaves
    // it as it was.
    m_file = std::make_unique<QSaveFile>(m_options.target);
    m_file->setDirectWriteFallback(false);
    if (!m_file->open(QIODevice::WriteOnly)) {
        const QString why = m_file->errorString();
        m_file.reset();
        m_available = true;
        setState(State::Available, why);
        emit finished();
        return;
    }
    m_hash.reset();
    m_received = 0;
    setState(State::Downloading);
    QUrl url = m_options.releases;
    url.setPath(url.path() + QString("/download/v%1/%2").arg(m_release->version, m_release->file));
    QNetworkReply *reply = get(url);
    m_reply = reply;
    connect(reply, &QNetworkReply::readyRead, this, [this, reply] {
        const QByteArray chunk = reply->readAll();
        m_received += chunk.size();
        if (m_received > MaxAppImageBytes) {
            reply->abort();
            return;
        }
        m_hash.addData(chunk);
        if (m_file->write(chunk) != chunk.size())
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] { onDownloaded(reply); });
}

void Updater::onDownloaded(QNetworkReply *reply) {
    reply->deleteLater();
    std::unique_ptr<QSaveFile> file = std::move(m_file);
    QString failure;
    if (reply->error() != QNetworkReply::NoError)
        failure = m_received > MaxAppImageBytes ? QString("the download is too big") : reply->errorString();
    else if (m_hash.result().toHex() != m_release->sha256)
        failure = QString("the download doesn't match SHA256SUMS");
    if (!failure.isEmpty()) {
        file->cancelWriting();
        setState(State::Failed, failure);
        emit finished();
        return;
    }
    const QFile::Permissions permissions = QFileInfo(m_options.target).permissions();
    if (!file->commit()) {
        setState(State::Failed, file->errorString());
        emit finished();
        return;
    }
    // QSaveFile keeps the old file's permissions; whatever they were, the
    // owner must be able to run it.
    QFile::setPermissions(m_options.target, permissions | QFile::ExeOwner | QFile::ExeUser | QFile::ReadOwner
                                                  | QFile::ReadUser | QFile::WriteOwner | QFile::WriteUser);
    m_installed = m_release->version;
    m_installedNew = true;
    setState(State::Ready);
    emit finished();
}

void Updater::setState(State state, const QString &error) {
    m_error = error;
    if (m_state == state && error.isEmpty())
        return;
    m_state = state;
    emit changed();
}
