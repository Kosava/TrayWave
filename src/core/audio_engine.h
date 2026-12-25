#pragma once
#include <QObject>
#include <QMediaPlayer>
#include <QAudioOutput>
#include <QTimer>
#include <functional>
#include "config_manager.h"
#include "metadata_worker.h"

class AudioEngine : public QObject
{
    Q_OBJECT
public:
    explicit AudioEngine(QObject *parent = nullptr);
    ~AudioEngine();

    void play(const QString &url, const QString &stationName, const QString &bitrate = "128 kbps");
    void stop();
    // Zaustavlja bez brisanja "was_playing" -> sledece pokretanje nastavlja stanicu
    void stopForShutdown();
    // Pusta poslednju sacuvanu stanicu; false ako je nema
    bool playLast(bool preserveMute = false);
    void scheduleResume();
    bool hasLastStation() const;

    void setVolume(int value);
    void changeVolume(int delta);
    bool toggleMute();

    int getVolume() const;
    bool isPlaying() const;
    bool isMuted() const;
    bool isReconnecting() const { return m_retryTimer.isActive(); }

    bool getShowSongInfo() const;
    void setShowSongInfo(bool value);

    QJsonObject getLastStation() const;

    // Sleep timer
    void setSleepTimer(int minutes, bool quitOnExpire = false);
    void cancelSleepTimer();
    QJsonObject getSleepTimerInfo() const;

    // Callbacks
    void onVolumeChanged(std::function<void(int)> cb);
    void onIconChanged(std::function<void()> cb);
    void onStationChanged(std::function<void()> cb);
    // Brise sve registrovane callback-ove (poziva se pre unistavanja vlasnika)
    void clearCallbacks();

    // Public state
    QString currentStation;
    QString currentBitrate;
    QString currentSong;
    QString currentArtist;
    QString currentUrl;

    ConfigManager *config() { return &m_config; }

signals:
    void metadataChanged(const QString &artist, const QString &title);
    void sleepTimerChanged(bool isActive, int minutesLeft);
    // Konacna greska (posle svih pokusaja); stanica je vec zaustavljena
    void playbackError(const QString &station, const QString &message);
    // Pocetak/kraj ponovnog povezivanja (za tooltip)
    void connectionStateChanged();
    // Za MPRIS i druge posmatrace (Qt signali umesto callback-ova)
    void playbackStateChanged();
    void volumeChanged(int volume);

private slots:
    void onWorkerMetadata(const QString &artist, const QString &title);
    void onQtMetadataChanged();
    void checkMetadata();
    void onPlaybackChanged(QMediaPlayer::PlaybackState state);
    void onPlayerError(QMediaPlayer::Error error, const QString &errorString);
    void onMediaStatusChanged(QMediaPlayer::MediaStatus status);
    void retryCurrent();
    void onSleepTimeout();
    void updateSleepDisplay();

private:
    void startStream(const QString &url, const QString &stationName,
                     const QString &bitrate, bool preserveMute);
    QTimer m_resumeTimer;
    ConfigManager m_config;
    QAudioOutput *m_audio;
    QMediaPlayer *m_player;
    MetadataWorker m_metadataWorker;
    QTimer m_metadataTimer;
    QTimer *m_sleepTimer = nullptr;
    QTimer m_sleepUpdateTimer;
    QTimer m_volumeSaveTimer;   // debounce: ne pisi config na svaki tick tockica
    QTimer m_retryTimer;        // automatsko ponovno povezivanje kad stream pukne
    int m_retryCount = 0;
    QString m_lastError;
    static constexpr int kMaxRetries = 3;

    bool m_muted = false;
    int m_volumeBeforeMute = 50;
    bool m_useWorker = false;
    int m_sleepMinutes = 0;
    bool m_sleepQuitOnExpire = false;
    bool m_shuttingDown = false;

    QList<std::function<void(int)>> m_volumeCallbacks;
    QList<std::function<void()>> m_iconCallbacks;
    QList<std::function<void()>> m_stationCallbacks;

    void stopMetadataWorker();
    void scheduleRetry(const QString &reason);
    void flushVolumeSave();

    void notifyVolumeChanged(int value);
    void notifyIconChanged();
    void notifyStationChanged();
    void notifyMetadataChanged(const QString &artist, const QString &title);

    std::pair<QString, QString> splitArtistTitle(const QString &metadata) const;
};
