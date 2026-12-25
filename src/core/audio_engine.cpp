#include "audio_engine.h"
#include <QMediaMetaData>
#include <QApplication>
#include <QLoggingCategory>
#include <algorithm>

Q_LOGGING_CATEGORY(lcEngine, "traywave.engine")

AudioEngine::AudioEngine(QObject *parent)
    : QObject(parent)
{
    m_audio = new QAudioOutput(this);
    m_player = new QMediaPlayer(this);
    m_player->setAudioOutput(m_audio);

    int volume = std::clamp(m_config.get("volume", 50).toInt(), 0, 100);
    m_audio->setVolume(volume / 100.0f);

    bool muted = m_config.get("muted", false).toBool();
    m_audio->setMuted(muted);
    m_muted = muted;
    m_volumeBeforeMute = volume;

    connect(&m_metadataWorker, &MetadataWorker::metadataFound,
            this, &AudioEngine::onWorkerMetadata);
    connect(m_player, &QMediaPlayer::playbackStateChanged,
            this, &AudioEngine::onPlaybackChanged);
    connect(m_player, &QMediaPlayer::metaDataChanged,
            this, &AudioEngine::onQtMetadataChanged);
    connect(m_player, &QMediaPlayer::errorOccurred,
            this, &AudioEngine::onPlayerError);
    connect(m_player, &QMediaPlayer::mediaStatusChanged,
            this, &AudioEngine::onMediaStatusChanged);

    m_resumeTimer.setSingleShot(true);
    connect(&m_resumeTimer, &QTimer::timeout, this, [this] {
        if (currentStation.isEmpty() && m_config.get("resume_last_station", true).toBool()
            && m_config.get("was_playing", false).toBool())
            playLast(true);
    });

    m_retryTimer.setSingleShot(true);
    connect(&m_retryTimer, &QTimer::timeout, this, &AudioEngine::retryCurrent);

    m_metadataTimer.setInterval(5000);
    connect(&m_metadataTimer, &QTimer::timeout, this, &AudioEngine::checkMetadata);

    connect(&m_sleepUpdateTimer, &QTimer::timeout, this, &AudioEngine::updateSleepDisplay);

    m_volumeSaveTimer.setSingleShot(true);
    m_volumeSaveTimer.setInterval(500);
    connect(&m_volumeSaveTimer, &QTimer::timeout, this, [this]() {
        m_config.set("volume", getVolume());
    });
}

AudioEngine::~AudioEngine()
{
    flushVolumeSave();
    m_player->stop();
    stopMetadataWorker();
}

void AudioEngine::stopMetadataWorker()
{
    if (m_metadataWorker.isRunning()) {
        m_metadataWorker.stopWorker();
        // Sva cekanja u worker-u su u koracima od 250 ms, tako da ovo
        // traje najvise ~250 ms — nema vise "Destroyed while running".
        m_metadataWorker.wait();
    }
}

void AudioEngine::flushVolumeSave()
{
    if (m_volumeSaveTimer.isActive()) {
        m_volumeSaveTimer.stop();
        m_config.set("volume", getVolume());
    }
}

void AudioEngine::play(const QString &url, const QString &stationName, const QString &bitrate)
{
    startStream(url, stationName, bitrate, false);
}

void AudioEngine::startStream(const QString &url, const QString &stationName,
                              const QString &bitrate, bool preserveMute)
{
    m_resumeTimer.stop();
    // Radio = samo http/https. Bez ovoga bi zapis u stations.json/config-u
    // (ili lose napravljena stanica) mogao da pusti file://, ffmpeg "concat:" i sl.
    const QUrl parsed(url);
    if ((parsed.scheme() != QLatin1String("http") && parsed.scheme() != QLatin1String("https"))
        || parsed.host().isEmpty()) {
        qCWarning(lcEngine) << "Refusing non-http stream URL for" << stationName;
        emit playbackError(stationName, QStringLiteral("Unsupported stream address (only http/https)"));
        return;
    }

    // Ponovno pustanje istog live stream-a zahteva novu vezu, ne seek.
    if (m_player->source() == parsed) {
        currentStation.clear();
        m_player->setSource(QUrl());
    }
    currentUrl = url;
    m_retryTimer.stop();
    m_retryCount = 0;
    m_lastError.clear();

    stopMetadataWorker();

    if (url.startsWith("http://") || url.startsWith("https://")) {
        m_useWorker = true;
        qCDebug(lcEngine) << "MetadataWorker started for:" << stationName;
        m_metadataWorker.startWorker(url);
        m_metadataTimer.stop();
    } else {
        m_useWorker = false;
        m_metadataTimer.start();
    }

    // Stanje se postavlja PRE setSource(): greska moze stici sinhrono, a
    // onPlayerError() tada mora da zna koja se stanica pustala
    currentStation = stationName.isEmpty() ? parsed.host() : stationName;
    currentBitrate = bitrate;
    currentSong.clear();
    currentArtist.clear();
    m_player->setSource(parsed);
    if (currentStation.isEmpty()) return;
    m_player->play();
    if (currentStation.isEmpty()) return;

    QJsonObject lastStation;
    lastStation["name"] = stationName;
    lastStation["url"] = url;
    lastStation["bitrate"] = bitrate;
    m_config.set("last_station", lastStation);
    m_config.set("was_playing", true);

    if (m_muted && !preserveMute) {
        m_muted = false;
        m_audio->setMuted(false);
        m_config.set("muted", false);   // inace sledece pokretanje krece utisano
    }

    notifyIconChanged();
    notifyStationChanged();
}

void AudioEngine::stop()
{
    m_resumeTimer.stop();
    const bool wasReconnecting = m_retryTimer.isActive();
    m_retryTimer.stop();
    m_retryCount = 0;
    currentStation.clear();   // pre m_player->stop(): status signali tada ne pokrecu retry
    m_player->stop();
    stopMetadataWorker();

    currentSong.clear();
    currentArtist.clear();
    currentUrl.clear();
    m_useWorker = false;
    m_metadataTimer.stop();
    if (!m_shuttingDown)
        m_config.set("was_playing", false);   // korisnik je zaustavio -> ne nastavljaj
    notifyIconChanged();
    notifyStationChanged();
    notifyMetadataChanged({}, {});
    if (wasReconnecting)
        emit connectionStateChanged();
}

void AudioEngine::stopForShutdown()
{
    m_shuttingDown = true;
    stop();
}

bool AudioEngine::hasLastStation() const
{
    return !m_config.getLastStation().value("url").toString().isEmpty();
}

void AudioEngine::scheduleResume()
{
    m_resumeTimer.start(1500);
}

bool AudioEngine::playLast(bool preserveMute)
{
    const QJsonObject last = m_config.getLastStation();
    const QString url = last.value("url").toString();
    if (url.isEmpty())
        return false;
    startStream(url, last.value("name").toString(url),
                last.value("bitrate").toString(QStringLiteral("128 kbps")), preserveMute);
    return true;
}

// === Greske i ponovno povezivanje ===

void AudioEngine::onPlayerError(QMediaPlayer::Error error, const QString &errorString)
{
    if (currentStation.isEmpty() || error == QMediaPlayer::NoError)
        return;
    qCWarning(lcEngine) << "Player error:" << error << errorString;
    m_lastError = errorString;

    // Nepodrzan format / zabranjen pristup: nema smisla pokusavati ponovo
    if (error == QMediaPlayer::FormatError || error == QMediaPlayer::AccessDeniedError) {
        const QString station = currentStation;
        stop();
        emit playbackError(station, errorString);
        return;
    }
    scheduleRetry(errorString);
}

void AudioEngine::onMediaStatusChanged(QMediaPlayer::MediaStatus status)
{
    if (currentStation.isEmpty())
        return;

    switch (status) {
    case QMediaPlayer::BufferedMedia:
        // Stream radi -> resetuj brojac pokusaja
        if (m_retryCount > 0 || m_retryTimer.isActive()) {
            m_retryCount = 0;
            m_retryTimer.stop();
            emit connectionStateChanged();
        }
        break;
    case QMediaPlayer::EndOfMedia:
        // Radio stream ne bi smeo da se "zavrsi" -> server je prekinuo vezu
        scheduleRetry(QStringLiteral("Stream ended"));
        break;
    case QMediaPlayer::InvalidMedia:
        scheduleRetry(m_lastError.isEmpty() ? QStringLiteral("Invalid media") : m_lastError);
        break;
    default:
        break;
    }
}

void AudioEngine::scheduleRetry(const QString &reason)
{
    if (m_retryTimer.isActive())
        return;   // vec zakazano (greska i status cesto stizu zajedno)

    if (m_retryCount >= kMaxRetries) {
        const QString station = currentStation;
        qCWarning(lcEngine) << "Giving up on" << station << "-" << reason;
        stop();
        emit playbackError(station, reason);
        return;
    }

    ++m_retryCount;
    const int delayMs = 2000 * m_retryCount;   // 2 s, 4 s, 6 s
    qCDebug(lcEngine) << "Reconnect attempt" << m_retryCount << "in" << delayMs << "ms:" << reason;
    m_retryTimer.start(delayMs);
    emit connectionStateChanged();
}

void AudioEngine::retryCurrent()
{
    if (currentStation.isEmpty() || currentUrl.isEmpty())
        return;
    m_player->stop();
    m_player->setSource(QUrl());
    m_player->setSource(QUrl(currentUrl));
    m_player->play();
    emit connectionStateChanged();
}

void AudioEngine::setVolume(int value)
{
    value = std::clamp(value, 0, 100);
    m_audio->setVolume(value / 100.0f);

    if (!m_muted)
        m_volumeBeforeMute = value;

    m_volumeSaveTimer.start();   // upis na disk tek 500 ms posle poslednje promene
    notifyVolumeChanged(value);
}

void AudioEngine::changeVolume(int delta)
{
    setVolume(getVolume() + delta);
}

bool AudioEngine::toggleMute()
{
    m_muted = !m_muted;

    if (m_muted) {
        m_volumeBeforeMute = getVolume();
        m_audio->setMuted(true);
    } else {
        m_audio->setMuted(false);
        setVolume(m_volumeBeforeMute);
    }

    m_config.set("muted", m_muted);
    notifyIconChanged();
    return m_muted;
}

int AudioEngine::getVolume() const
{
    return qRound(m_audio->volume() * 100);
}

bool AudioEngine::isPlaying() const
{
    return m_player->playbackState() == QMediaPlayer::PlayingState;
}

bool AudioEngine::isMuted() const
{
    return m_muted;
}

bool AudioEngine::getShowSongInfo() const
{
    return m_config.getShowSongInfo();
}

void AudioEngine::setShowSongInfo(bool value)
{
    m_config.setShowSongInfo(value);
}

QJsonObject AudioEngine::getLastStation() const
{
    return m_config.getLastStation();
}

// === Sleep Timer ===

void AudioEngine::setSleepTimer(int minutes, bool quitOnExpire)
{
    cancelSleepTimer();

    if (minutes > 0) {
        m_sleepMinutes = minutes;
        m_sleepQuitOnExpire = quitOnExpire;

        m_sleepTimer = new QTimer(this);
        m_sleepTimer->setSingleShot(true);
        connect(m_sleepTimer, &QTimer::timeout, this, &AudioEngine::onSleepTimeout);
        m_sleepTimer->start(minutes * 60 * 1000);

        m_sleepUpdateTimer.start(60000);
        m_config.setSleepTimer(minutes, quitOnExpire);

        qCDebug(lcEngine) << "Sleep timer set:" << minutes << "min, quit:" << quitOnExpire;
        emit sleepTimerChanged(true, minutes);
    }
}

void AudioEngine::cancelSleepTimer()
{
    if (m_sleepTimer) {
        m_sleepTimer->stop();
        m_sleepTimer->deleteLater();
        m_sleepTimer = nullptr;
    }
    m_sleepUpdateTimer.stop();
    m_sleepMinutes = 0;
    m_sleepQuitOnExpire = false;
    m_config.setSleepTimer(0, false);

    qCDebug(lcEngine) << "Sleep timer cancelled";
    emit sleepTimerChanged(false, 0);
}

QJsonObject AudioEngine::getSleepTimerInfo() const
{
    if (!m_sleepTimer) {
        return {
            {"active", false},
            {"minutes_set", 0},
            {"minutes_left", 0},
            {"quit_on_expire", false}
        };
    }

    // zaokruzi navise: odmah posle postavljanja 15 min prikazuje 15, ne 14
    int minutesLeft = std::max(0, (m_sleepTimer->remainingTime() + 59999) / 60000);
    return {
        {"active", true},
        {"minutes_set", m_sleepMinutes},
        {"minutes_left", minutesLeft},
        {"quit_on_expire", m_sleepQuitOnExpire}
    };
}

void AudioEngine::onSleepTimeout()
{
    qCDebug(lcEngine) << "Sleep timer expired";
    const bool quitAfter = m_sleepQuitOnExpire;

    if (m_sleepTimer) {
        m_sleepTimer->deleteLater();
        m_sleepTimer = nullptr;
    }
    m_sleepUpdateTimer.stop();
    m_sleepMinutes = 0;
    m_sleepQuitOnExpire = false;
    m_config.setSleepTimer(0, false);

    stop();
    emit sleepTimerChanged(false, 0);

    if (quitAfter)
        QApplication::quit();
}

void AudioEngine::updateSleepDisplay()
{
    if (m_sleepTimer) {
        int minutesLeft = std::max(0, (m_sleepTimer->remainingTime() + 59999) / 60000);
        if (minutesLeft > 0)
            emit sleepTimerChanged(true, minutesLeft);
    }
}

// === Metadata ===

std::pair<QString, QString> AudioEngine::splitArtistTitle(const QString &metadata) const
{
    if (metadata.isEmpty())
        return {{}, {}};

    QString m = metadata.trimmed();
    if (m.startsWith("StreamTitle='") && m.endsWith("';"))
        m = m.mid(13, m.length() - 15);

    if (m.contains(" - ")) {
        auto parts = m.split(" - ", Qt::KeepEmptyParts);
        return {parts[0].trimmed(), parts.mid(1).join(" - ").trimmed()};
    } else if (m.contains(": ")) {
        auto parts = m.split(": ", Qt::KeepEmptyParts);
        return {parts[0].trimmed(), parts.mid(1).join(": ").trimmed()};
    }
    return {{}, m};
}

void AudioEngine::onWorkerMetadata(const QString &artist, const QString &title)
{
    // Signal iz stare niti moze stici (queued) posle stop()/promene stanice
    if (currentStation.isEmpty())
        return;

    qCDebug(lcEngine) << "Worker metadata: artist=" << artist << "title=" << title;
    if (artist != currentArtist || title != currentSong) {
        currentArtist = artist;
        currentSong = title;
        notifyMetadataChanged(artist, title);
    }
}

void AudioEngine::onQtMetadataChanged()
{
    if (m_useWorker) return;

    auto metadata = m_player->metaData();
    QString titleValue = metadata.stringValue(QMediaMetaData::Title);

    if (!titleValue.isEmpty()) {
        auto [artist, title] = splitArtistTitle(titleValue);
        if (artist != currentArtist || title != currentSong) {
            currentArtist = artist;
            currentSong = title;
            notifyMetadataChanged(artist, title);
        }
    }
}

void AudioEngine::checkMetadata()
{
    if (isPlaying() && !m_useWorker)
        onQtMetadataChanged();
}

void AudioEngine::onPlaybackChanged(QMediaPlayer::PlaybackState /*state*/)
{
    notifyIconChanged();
}

// === Callbacks ===

void AudioEngine::onVolumeChanged(std::function<void(int)> cb)
{
    m_volumeCallbacks.append(std::move(cb));
}

void AudioEngine::onIconChanged(std::function<void()> cb)
{
    m_iconCallbacks.append(std::move(cb));
}

void AudioEngine::onStationChanged(std::function<void()> cb)
{
    m_stationCallbacks.append(std::move(cb));
}

void AudioEngine::clearCallbacks()
{
    m_volumeCallbacks.clear();
    m_iconCallbacks.clear();
    m_stationCallbacks.clear();
}

void AudioEngine::notifyVolumeChanged(int value)
{
    for (auto &cb : m_volumeCallbacks) cb(value);
    emit volumeChanged(value);
}

void AudioEngine::notifyIconChanged()
{
    for (auto &cb : m_iconCallbacks) cb();
    emit playbackStateChanged();
}

void AudioEngine::notifyStationChanged()
{
    for (auto &cb : m_stationCallbacks) cb();
}

void AudioEngine::notifyMetadataChanged(const QString &artist, const QString &title)
{
    emit metadataChanged(artist, title);
}
