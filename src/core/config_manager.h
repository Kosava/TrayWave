#pragma once
#include <QObject>
#include <QJsonObject>
#include <QString>
#include <QVariant>

class ConfigManager : public QObject
{
    Q_OBJECT
public:
    explicit ConfigManager(QObject *parent = nullptr);

    // ~/.config/traywave (pravi ga ako ne postoji, prava 700)
    static QString configDir();
    // Putanja fajla u configDir(); ako novi ne postoji a stari (~/.traywave_*.json)
    // postoji, stari se jednom premesta na novu lokaciju.
    static QString configFile(const QString &name, const QString &legacyPath = {});
    // Atomicno cuvanje (QSaveFile) sa pravima 600
    static bool writeJsonFile(const QString &path, const QByteArray &json);

    static bool backupCorruptFile(const QString &path);

    QVariant get(const QString &key, const QVariant &defaultValue = {}) const;
    void set(const QString &key, const QVariant &value);
    bool contains(const QString &key) const { return m_config.contains(key); }
    void saveConfig();

    bool getShowSongInfo() const;
    void setShowSongInfo(bool value);

    QJsonObject getSleepTimer() const;
    void setSleepTimer(int minutes, bool quitOnExpire);

    QJsonObject getLastStation() const;

private:
    bool m_writable = true;
    QString m_configFile;
    QJsonObject m_config;
    QJsonObject m_defaultConfig;

    void loadConfig();
};
