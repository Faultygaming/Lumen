#include "platform.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <algorithm>

namespace {

// The desktop entry spec's quoting for an Exec argument (an AppImage in a
// folder with a space in its name, say).
QString execQuoted(const QString &path) {
    static const QString special = QStringLiteral(" \t\n\"'\\><~|&;$*?#()`");
    if (std::none_of(path.begin(), path.end(), [](QChar c) { return special.contains(c); }))
        return path;
    QString quoted = path;
    for (const char *c : {"\\", "\"", "`", "$"})
        quoted.replace(QLatin1String(c), QLatin1String("\\") + QLatin1String(c));
    return '"' + quoted + '"';
}

} // namespace

XdgAutostart::XdgAutostart(const QString &directory, const QString &executable)
    : m_directory(directory), m_executable(executable) {}

bool XdgAutostart::enabled() const { return QFile::exists(path()); }

bool XdgAutostart::stale() const {
    QFile file(path());
    if (!file.open(QIODevice::ReadOnly))
        return false;
    for (const QByteArray &raw : file.readAll().split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (!line.startsWith("Exec="))
            continue;
        // The program is the first argument, quoted or not.
        QString exec = line.mid(5);
        QString program;
        if (exec.startsWith('"')) {
            for (int i = 1; i < exec.size() && exec[i] != '"'; ++i) {
                if (exec[i] == '\\' && i + 1 < exec.size())
                    ++i;
                program += exec[i];
            }
        } else {
            program = exec.section(' ', 0, 0);
        }
        return program.startsWith('/') && !QFileInfo::exists(program);
    }
    return false;
}

bool XdgAutostart::setEnabled(bool on) {
    if (!on)
        return !QFile::exists(path()) || QFile::remove(path());
    QDir().mkpath(m_directory);
    QSaveFile file(path());
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(QString("[Desktop Entry]\n"
                       "Type=Application\n"
                       "Name=Lumen\n"
                       "Comment=Keeps your lighting running\n"
                       "Exec=%1 --background\n"
                       "Icon=lumen\n"
                       "NoDisplay=true\n")
                   .arg(execQuoted(m_executable))
                   .toUtf8());
    return file.commit();
}

RunKeyAutostart::RunKeyAutostart(const QString &settingsPath, QSettings::Format format, const QString &executable)
    : m_settingsPath(settingsPath), m_format(format), m_executable(executable) {}

QString RunKeyAutostart::command() const {
    return QString("\"%1\" --background").arg(QDir::toNativeSeparators(m_executable));
}

bool RunKeyAutostart::enabled() const { return QSettings(m_settingsPath, m_format).contains("Lumen"); }

bool RunKeyAutostart::setEnabled(bool on) {
    QSettings settings(m_settingsPath, m_format);
    if (on)
        settings.setValue("Lumen", command());
    else
        settings.remove("Lumen");
    settings.sync();
    return settings.status() == QSettings::NoError;
}
