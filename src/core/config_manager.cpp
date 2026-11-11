#include "config_manager.h"
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcConfig, "traywave.config")

ConfigManager::ConfigManager(QObject *parent)
    : QObject(parent)
{
    m_defaultConfig = {
        {"show_song_info", true},
        {"volume", 50},
        {"muted", false},
        {"sleep_minutes", 0},
        {"sleep_quit_on_expire", false},
        {"resume_last_station", true},
        {"was_playing", false}
    };

    m_configFile = configFile(QStringLiteral("config.json"));
    loadConfig();
}

QString ConfigManager::configDir()
{
    static const QString dir = [] {
        QString d = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                    + QStringLiteral("/traywave");
        QDir().mkpath(d);
        QFile::setPermissions(d, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        return d;
    }();
    return dir;
}

QString ConfigManager::configFile(const QString &name, const QString &legacyPath)
{
    const QString path = configDir() + QLatin1Char('/') + name;
    if (!legacyPath.isEmpty() && !QFile::exists(path) && QFile::exists(legacyPath)) {
        if (QFile::rename(legacyPath, path)) {
            QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
            qCInfo(lcConfig) << "Migrated" << legacyPath << "->" << path;
        }
        else
            qCWarning(lcConfig) << "Migration failed for" << legacyPath;
    }
    return path;
}

bool ConfigManager::writeJsonFile(const QString &path, const QByteArray &json)
{
    // QSaveFile pise u privremeni fajl pa radi rename -> nikad poluzapisan JSON
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        qCWarning(lcConfig) << "Cannot write" << path << file.errorString();
        return false;
    }
    file.write(json);
    if (!file.commit()) {
        qCWarning(lcConfig) << "Cannot commit" << path << file.errorString();
        return false;
    }
    // QSaveFile zadrzava prava postojeceg fajla -> eksplicitno 600 posle commit-a
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

void ConfigManager::loadConfig()
{
    m_config = m_defaultConfig;

    QFile file(m_configFile);
    if (!file.exists())
        return;

    if (!file.open(QIODevice::ReadOnly)) {
        qCWarning(lcConfig) << "Cannot read config file:" << file.errorString();
        return;
    }

    QJsonParseError error;
    auto doc = QJsonDocument::fromJson(file.readAll(), &error);
    file.close();

    if (error.error != QJsonParseError::NoError) {
        qCWarning(lcConfig) << "Config file corrupted, using defaults:" << error.errorString();
        return;
    }

    QJsonObject loaded = doc.object();
    for (auto it = m_defaultConfig.begin(); it != m_defaultConfig.end(); ++it) {
        if (!loaded.contains(it.key()))
            loaded[it.key()] = it.value();
    }
    m_config = loaded;
}

void ConfigManager::saveConfig()
{
    writeJsonFile(m_configFile, QJsonDocument(m_config).toJson(QJsonDocument::Indented));
}

QVariant ConfigManager::get(const QString &key, const QVariant &defaultValue) const
{
    if (!m_config.contains(key))
        return defaultValue;
    return m_config.value(key).toVariant();
}

void ConfigManager::set(const QString &key, const QVariant &value)
{
    const QJsonValue v = QJsonValue::fromVariant(value);
    if (m_config.value(key) == v)
        return;   // bez nepotrebnog upisa na disk
    m_config[key] = v;
    saveConfig();
}

bool ConfigManager::getShowSongInfo() const
{
    return m_config.value("show_song_info").toBool(true);
}

void ConfigManager::setShowSongInfo(bool value)
{
    set("show_song_info", value);
}

QJsonObject ConfigManager::getSleepTimer() const
{
    return {
        {"minutes", m_config.value("sleep_minutes").toInt(0)},
        {"quit_on_expire", m_config.value("sleep_quit_on_expire").toBool(false)}
    };
}

void ConfigManager::setSleepTimer(int minutes, bool quitOnExpire)
{
    m_config["sleep_minutes"] = minutes;
    m_config["sleep_quit_on_expire"] = quitOnExpire;
    saveConfig();
}

QJsonObject ConfigManager::getLastStation() const
{
    return m_config.value("last_station").toObject();
}
