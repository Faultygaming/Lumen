#include "platform.h"

#include <QDir>
#include <QFile>
#include <QSaveFile>

XdgAutostart::XdgAutostart(const QString &directory, const QString &executable)
    : m_directory(directory), m_executable(executable) {}

bool XdgAutostart::enabled() const { return QFile::exists(path()); }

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
                   .arg(m_executable)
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
