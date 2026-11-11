#include "mpris_service.h"
#include "tray_main.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QUrl>
#include <QFile>
#include <QLoggingCategory>
#include <algorithm>
#include <cmath>

Q_LOGGING_CATEGORY(lcMpris, "traywave.mpris")

static const QString kService = QStringLiteral("org.mpris.MediaPlayer2.traywave");
static const QString kPath = QStringLiteral("/org/mpris/MediaPlayer2");
static const QString kPlayerIface = QStringLiteral("org.mpris.MediaPlayer2.Player");

// ============ org.mpris.MediaPlayer2 ============

MprisRootAdaptor::MprisRootAdaptor(QObject *parent, TrayWave *tray)
    : QDBusAbstractAdaptor(parent), m_tray(tray)
{
}

QStringList MprisRootAdaptor::supportedMimeTypes() const
{
    return {QStringLiteral("audio/mpeg"), QStringLiteral("audio/aac"),
            QStringLiteral("audio/ogg"), QStringLiteral("application/x-mpegurl")};
}

void MprisRootAdaptor::Raise() { m_tray->openSettings(); }
void MprisRootAdaptor::Quit()  { m_tray->quit(); }

// ============ org.mpris.MediaPlayer2.Player ============

MprisPlayerAdaptor::MprisPlayerAdaptor(QObject *parent, TrayWave *tray)
    : QDBusAbstractAdaptor(parent), m_tray(tray), m_engine(tray->engine())
{
}

QString MprisPlayerAdaptor::playbackStatus() const
{
    // Radio nema pauzu: ili svira (ili se povezuje), ili je zaustavljen
    return m_engine->currentStation.isEmpty() ? QStringLiteral("Stopped")
                                              : QStringLiteral("Playing");
}

QVariantMap MprisPlayerAdaptor::metadata() const
{
    QVariantMap md;
    const QString station = m_engine->currentStation;
    if (station.isEmpty())
        return md;

    const QString artist = m_engine->currentArtist;
    const QString song = m_engine->currentSong;

    // trackid mora biti validna D-Bus putanja i menja se sa pesmom
    const QString trackKey = station + QLatin1Char('|') + artist + QLatin1Char('|') + song;
    md.insert(QStringLiteral("mpris:trackid"), QVariant::fromValue(QDBusObjectPath(
        QStringLiteral("/org/traywave/track/t%1").arg(qHash(trackKey), 0, 16))));

    // Bez naslova pesme -> naslov je ime stanice
    md.insert(QStringLiteral("xesam:title"), song.isEmpty() ? station : song);
    if (!artist.isEmpty())
        md.insert(QStringLiteral("xesam:artist"), QStringList{artist});
    md.insert(QStringLiteral("xesam:album"), station);
    if (!m_engine->currentUrl.isEmpty())
        md.insert(QStringLiteral("xesam:url"), m_engine->currentUrl);

    const QString icon = m_tray->stationIconPath();
    if (!icon.isEmpty() && !icon.startsWith(QLatin1Char(':')))
        md.insert(QStringLiteral("mpris:artUrl"), QUrl::fromLocalFile(icon).toString());
    return md;
}

double MprisPlayerAdaptor::volume() const
{
    return m_engine->isMuted() ? 0.0 : m_engine->getVolume() / 100.0;
}

void MprisPlayerAdaptor::setVolume(double v)
{
    if (!std::isfinite(v))
        return;   // NaN/inf sa D-Bus-a se ignorise
    v = std::clamp(v, 0.0, 1.0);
    const int percent = std::clamp(int(std::lround(v * 100.0)), 0, 100);
    if (m_engine->isMuted() && percent > 0)
        m_tray->toggleMute();
    m_engine->setVolume(percent);
}

bool MprisPlayerAdaptor::canGoNext() const { return m_tray->hasStations(); }
bool MprisPlayerAdaptor::canPlay() const   { return m_tray->hasStations() || m_engine->hasLastStation(); }
bool MprisPlayerAdaptor::canPause() const  { return !m_engine->currentStation.isEmpty(); }

void MprisPlayerAdaptor::Next()      { m_tray->playAdjacentStation(+1); }
void MprisPlayerAdaptor::Previous()  { m_tray->playAdjacentStation(-1); }
void MprisPlayerAdaptor::Pause()     { m_engine->stop(); }
void MprisPlayerAdaptor::Stop()      { m_engine->stop(); }
void MprisPlayerAdaptor::PlayPause() { m_tray->togglePlayback(); }

void MprisPlayerAdaptor::Play()
{
    if (m_engine->currentStation.isEmpty())
        m_tray->togglePlayback();
}

void MprisPlayerAdaptor::Seek(qlonglong) {}
void MprisPlayerAdaptor::SetPosition(const QDBusObjectPath &, qlonglong) {}

void MprisPlayerAdaptor::OpenUri(const QString &uri)
{
    const QUrl url(uri);
    if (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https"))
        m_engine->play(uri, url.host());
}

// ============ Servis ============

MprisService::MprisService(TrayWave *tray, QObject *parent)
    : QObject(parent), m_tray(tray)
{
    m_root = new MprisRootAdaptor(this, tray);
    m_player = new MprisPlayerAdaptor(this, tray);

    AudioEngine *engine = tray->engine();
    connect(engine, &AudioEngine::playbackStateChanged, this, &MprisService::emitPlayerChanges);
    connect(engine, &AudioEngine::metadataChanged, this, &MprisService::emitPlayerChanges);
    connect(engine, &AudioEngine::volumeChanged, this, &MprisService::emitPlayerChanges);
    connect(engine, &AudioEngine::connectionStateChanged, this, &MprisService::emitPlayerChanges);
}

MprisService::~MprisService()
{
    if (m_registered) {
        auto bus = QDBusConnection::sessionBus();
        bus.unregisterObject(kPath);
        bus.unregisterService(kService);
    }
}

bool MprisService::registerService()
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    if (!bus.registerService(kService)) {
        qCWarning(lcMpris) << "Cannot register" << kService << bus.lastError().message();
        return false;
    }
    if (!bus.registerObject(kPath, this, QDBusConnection::ExportAdaptors)) {
        qCWarning(lcMpris) << "Cannot register object" << bus.lastError().message();
        bus.unregisterService(kService);
        return false;
    }
    m_registered = true;

    m_lastStatus = m_player->playbackStatus();
    m_lastMetadata = m_player->metadata();
    m_lastVolume = m_player->volume();
    qCInfo(lcMpris) << "MPRIS registered as" << kService;
    return true;
}

void MprisService::emitPlayerChanges()
{
    if (!m_registered)
        return;

    // Saljemo samo ono sto se stvarno promenilo
    QVariantMap changed;
    const QString status = m_player->playbackStatus();
    if (status != m_lastStatus) {
        m_lastStatus = status;
        changed.insert(QStringLiteral("PlaybackStatus"), status);
        changed.insert(QStringLiteral("CanPause"), m_player->canPause());
        changed.insert(QStringLiteral("CanPlay"), m_player->canPlay());
    }
    const QVariantMap md = m_player->metadata();
    if (md != m_lastMetadata) {
        m_lastMetadata = md;
        changed.insert(QStringLiteral("Metadata"), md);
    }
    const double vol = m_player->volume();
    if (!qFuzzyCompare(vol + 1.0, m_lastVolume + 1.0)) {
        m_lastVolume = vol;
        changed.insert(QStringLiteral("Volume"), vol);
    }

    if (!changed.isEmpty())
        emitPropertiesChanged(kPlayerIface, changed);
}

void MprisService::emitPropertiesChanged(const QString &interface, const QVariantMap &changed)
{
    QDBusMessage signal = QDBusMessage::createSignal(
        kPath, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("PropertiesChanged"));
    signal << interface << changed << QStringList();
    QDBusConnection::sessionBus().send(signal);
}
