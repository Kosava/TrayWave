#include "stations_manager.h"
#include "config_manager.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcStations, "traywave.stations")

StationsManager::StationsManager(QObject *parent)
    : QObject(parent)
{
    // ~/.config/traywave/stations.json (stari ~/.traywave_stations.json se migrira)
    m_stationsFile = ConfigManager::configFile(QStringLiteral("stations.json"),
                                               QDir::homePath() + "/.traywave_stations.json");
    loadStations();
}

bool StationsManager::loadStations()
{
    QFile file(m_stationsFile);
    if (!file.exists()) {
        m_writable = true;
        stations = m_saved = getDefaultStations();
        return saveStations();
    }

    // Ne prepisuj fajl koji nismo uspeli da procitamo ili sacuvamo.
    m_writable = false;
    if (!file.open(QIODevice::ReadOnly)) {
        qCWarning(lcStations) << "Cannot read stations" << file.errorString();
        return false;
    }
    const auto doc = QJsonDocument::fromJson(file.readAll());
    if (file.error() != QFileDevice::NoError)
        return false;
    file.close();

    StationMap loaded;
    bool valid = doc.isObject();
    const auto obj = doc.object();
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        if (!it.value().isArray()) valid = false;
        auto &list = loaded[it.key()];
        const auto entries = it.value().toArray();
        for (const auto &entry : entries) {
            const auto station = entry.toObject();
            if (!station["name"].isString() || !station["url"].isString()) {
                valid = false;
                continue;
            }
            list.append({station["name"].toString(), station["url"].toString()});
        }
    }
    if (!valid && !ConfigManager::backupCorruptFile(m_stationsFile))
        return false;
    m_writable = true;
    // Zadrzi ispravne stanice i kada je deo dokumenta ostecen.
    stations = m_saved = doc.isObject() ? loaded : getDefaultStations();
    return valid || saveStations();
}

bool StationsManager::saveStations()
{
    QJsonObject obj;
    for (auto it = stations.cbegin(); it != stations.cend(); ++it) {
        QJsonArray arr;
        for (const auto &[name, url] : it.value())
            arr.append(QJsonObject{{"name", name}, {"url", url}});
        obj[it.key()] = arr;
    }

    if (!m_writable || !ConfigManager::writeJsonFile(m_stationsFile, QJsonDocument(obj).toJson())) {
        stations = m_saved;
        return false;
    }
    m_saved = stations;
    emit stationsChanged();
    return true;
}

QStringList StationsManager::getCategories() const
{
    return stations.keys();
}

StationList StationsManager::getStationsInCategory(const QString &category) const
{
    return stations.value(category);
}

StationMap StationsManager::getAllStations() const
{
    return stations;
}

bool StationsManager::addCategory(const QString &name)
{
    if (name.isEmpty() || stations.contains(name)) return false;
    stations[name] = {};
    return true;
}

bool StationsManager::removeCategory(const QString &name)
{
    return stations.remove(name) > 0;
}

bool StationsManager::addStation(const QString &category, const QString &name, const QString &url)
{
    stations[category].append({name, url});
    return true;
}

bool StationsManager::removeStation(const QString &category, int index)
{
    auto it = stations.find(category);
    if (it == stations.end()) return false;
    if (index < 0 || index >= it->size()) return false;
    it->removeAt(index);   // kategorija ostaje i kad se isprazni; brise se eksplicitno
    return true;
}

bool StationsManager::removeStationByName(const QString &category, const QString &name)
{
    auto it = stations.find(category);
    if (it == stations.end()) return false;
    for (int i = 0; i < it->size(); ++i) {
        if (it->at(i).first == name) {
            it->removeAt(i);
            return true;
        }
    }
    return false;
}

bool StationsManager::updateStation(const QString &category, int index, const QString &name, const QString &url)
{
    auto it = stations.find(category);
    if (it == stations.end()) return false;
    if (index < 0 || index >= it->size()) return false;
    (*it)[index] = {name, url};
    return true;
}

int StationsManager::moveStation(const QString &fromCategory, int index, const QString &toCategory,
                                 const QString &name, const QString &url)
{
    if (!removeStation(fromCategory, index))
        return -1;
    addStation(toCategory, name, url);
    return stations[toCategory].size() - 1;
}

StationMap StationsManager::getDefaultStations() const
{
    StationMap s;

    s[QString::fromUtf8("\xF0\x9F\x87\xB7\xF0\x9F\x87\xB8 EX-YU")] = {
        {"Cool Radio", "http://176.9.30.66/cool64"},
        {"OK radio", "https://sslstream.okradio.net/;?type=http&nocache=8804"},
        {"Hit FM Radio Beograd", "http://streaming.hitfm.rs:8000/hit"},
        {"Naxi Radio", "http://naxi48.streaming.rs:9180/"},
        {"Radio Lola", "https://streaming.tdiradio.com/radiolola.mp3"},
        {"TDI Radio", "http://streaming.tdiradio.com:8000/tdiradio"},
        {"Play", "http://stream.playradio.rs:8001/play.aac"},
        {QString::fromUtf8("Radio S3 Ju\xC5\xBEni"), "https://stream.radios.rs:9038/;*.mp3"},
        {"Karolina", "http://streaming.karolina.rs:8000/karolina"},
        {"Extra FM", "http://streams.extrafm.hr:8110/;"},
    };

    s[QString::fromUtf8("\xF0\x9F\x8E\xB8 Rock")] = {
        {"Hit FM (Ukraine) - 128kb/s", "http://195.95.206.17/HitFM"},
        {"Rockabilly-radio.net", "http://lin3.ash.fast-serv.com:6026/stream_96"},
        {"Radio Caroline", "http://78.129.202.200:8040/;"},
        {"Big R Radio - 80s Metal FM", "http://bigrradio.cdnstream1.com/5186_128"},
        {"RTL2", "http://streaming.radio.rtl2.fr/rtl2-1-44-128"},
        {"Virgin Radio Classic Rock", "http://icy.unitedradio.it/VirginRockClassics.mp3"},
        {"Hard Rock Heaven", "http://hydra.cdnstream.com/1521_128"},
        {"1LIVE", "http://wdr-1live-live.icecast.wdr.de/wdr/1live/live/mp3/128/stream.mp3"},
        {"Radio ROKS Ballads", "http://online.radioroks.ua/RadioROKS_Ballads_HD"},
        {"Antyradio", "https://n-4-2.dcs.redcdn.pl/sc/o2/Eurozet/live/antyradio.livx?audio=5"},
    };

    s[QString::fromUtf8("\xF0\x9F\x8E\xB5 Pop")] = {
        {"Hit FM (Ukraine) - 128kb/s", "http://195.95.206.17/HitFM"},
        {"RMF FM", "http://195.150.20.9/RMFFM48"},
        {"Radio Caroline", "http://78.129.202.200:8040/;"},
        {"Radio Navahang", "https://navairan.com/;stream.nsv"},
        {"EuroDance 90 radio", "https://stream-eurodance90.fr/radio/8000/128.mp3?1627933323"},
        {"RTL2", "http://streaming.radio.rtl2.fr/rtl2-1-44-128"},
        {"Capital FM London", "http://media-ice.musicradio.com/CapitalMP3"},
        {"Radio 105 Network", "http://icecast.unitedradio.it/Radio105.mp3"},
    };

    s[QString::fromUtf8("\xF0\x9F\x8E\xB9 Jazz")] = {
        {"Classic Vinyl HD", "https://icecast.walmradio.com:8443/classic"},
        {"Adroit Jazz Underground", "https://icecast.walmradio.com:8443/jazz"},
        {"101 SMOOTH JAZZ", "http://jking.cdnstream1.com/b22139_128mp3"},
        {"Jazz Radio Blues", "http://jazzblues.ice.infomaniak.ch/jazzblues-high.mp3"},
        {"Jazz Radio", "http://jazzradio.ice.infomaniak.ch/jazzradio-high.mp3"},
        {"SomaFM Secret Agent (128k MP3)", "https://ice6.somafm.com/secretagent-128-mp3"},
    };

    s[QString::fromUtf8("\xF0\x9F\x8E\xBB Classical")] = {
        {"Classic FM UK", "http://ice-the.musicradio.com/ClassicFMMP3"},
        {"Your Classical - Relax", "http://relax.stream.publicradio.org/relax.mp3"},
        {"Jazz Radio Classic Jazz", "http://jazz-wr01.ice.infomaniak.ch/jazz-wr01-128.mp3"},
        {"Rai Radio 3", "http://icestreaming.rai.it/3.mp3"},
    };

    s[QString::fromUtf8("\xF0\x9F\x92\x83 Dance")] = {
        {"Dance Wave!", "https://dancewave.online/dance.mp3"},
        {"Dance Wave Retro!", "https://retro.dancewave.online/retrodance.mp3"},
        {"Intense Radio - We love Dance 256k", "http://intenseradio.live-streams.nl:8000/main"},
        {"EuroDance 90 radio", "https://stream-eurodance90.fr/radio/8000/128.mp3?1627933323"},
        {"Ibiza Global Radio", "http://ibizaglobalradio.streaming-pro.com:8024/"},
        {"1000 HITS 80s", "http://c2.auracast.net:8048/stream"},
    };

    s[QString::fromUtf8("\xF0\x9F\x8C\x80 Trance")] = {
        {"Dance Wave!", "https://dancewave.online/dance.mp3"},
        {"TranceBase.FM - AAC HD 256k", "http://listen.trancebase.fm/tunein-aac-hd-pls"},
        {"1.FM - Amsterdam Trance Radio", "http://strm112.1.fm/atr_mobile_mp3"},
        {"Sunshine Live", "http://stream.sunshine-live.de/live/mp3-192/stream.sunshine-live.de/"},
        {"Trance Athena", "http://cast.streams.ovh:8008/stream"},
    };

    s[QString::fromUtf8("\xF0\x9F\x9B\xB8 Electronic")] = {
        {"Dance Wave!", "https://dancewave.online/dance.mp3"},
        {"Deep House Lounge", "http://198.15.94.34:8006/stream"},
        {"Frisky", "http://stream2.friskyradio.com/frisky_mp3_hi"},
        {"Radio Meuh", "http://radiomeuh.ice.infomaniak.ch/radiomeuh-128.mp3"},
        {"SomaFM Space Station Soma (128k AAC)", "https://ice5.somafm.com/spacestation-128-aac"},
    };

    s[QString::fromUtf8("\xE2\x9D\x84\xEF\xB8\x8F Chillout")] = {
        {"SomaFM Groove Salad (128k MP3)", "https://ice5.somafm.com/groovesalad-128-mp3"},
        {"ABC Lounge Radio", "https://eu1.fastcast4u.com/proxy/kpmxz?mp=/1"},
        {"Antenne Bayern - Chillout", "http://mp3channels.webradio.antenne.de/chillout"},
        {"1.FM - Chillout Lounge Radio", "http://strm112.1.fm/chilloutlounge_mobile_mp3"},
        {"Chilltrax", "http://server1.chilltrax.com:9000/"},
    };

    s[QString::fromUtf8("\xF0\x9F\x8C\x8D World Music")] = {
        {"RFI Monde", "http://live02.rfi.fr/rfimonde-64.mp3"},
        {"Radio Nova", "http://novazz.ice.infomaniak.ch/novazz-128.mp3"},
        {"1.FM - Cafe Radio", "http://strm112.1.fm/caferadio_mobile_mp3"},
        {"WDR COSMO", "http://wdr-cosmo-live.icecast.wdr.de/wdr/cosmo/live/mp3/128/stream.mp3"},
    };

    s[QString::fromUtf8("\xF0\x9F\x93\xB0 News & Talk")] = {
        {"BBC World Service", "http://stream.live.vc.bbcmedia.co.uk/bbc_world_service"},
        {"RFI Afrique", "http://live02.rfi.fr/rfiafrique-64.mp3"},
        {"Rai Radio 1", "http://icestreaming.rai.it/1.mp3"},
    };

    s[QString::fromUtf8("\xF0\x9F\x8E\xAC Soundtracks")] = {
        {"1.FM - Movie Soundtrack", "http://strm112.1.fm/moviesoundtracks_mobile_mp3"},
        {"Cinemix", "http://94.23.51.96:8001"},
        {"StreamingSoundtracks.com Hi", "http://hi5.streamingsoundtracks.com/"},
    };

    s[QString::fromUtf8("\xF0\x9F\x95\xBA House")] = {
        {"Dance Wave!", "https://dancewave.online/dance.mp3"},
        {"Deep House Lounge", "http://198.15.94.34:8006/stream"},
        {"1.FM - Deep House Radio", "http://strm112.1.fm/deephouse_mobile_mp3"},
        {"Los 40 Dance", "http://playerservices.streamtheworld.com/api/livestream-redirect/LOS40_DANCE_SC"},
    };

    s[QString::fromUtf8("\xF0\x9F\x8C\xBF Ambient")] = {
        {"Ambient Sleeping Pill", "http://radio.stereoscenic.com/asp-h"},
        {"SomaFM Groove Salad (128k MP3)", "https://ice5.somafm.com/groovesalad-128-mp3"},
        {"SomaFM Drone Zone (128k MP3)", "https://ice4.somafm.com/dronezone-128-mp3"},
    };

    s[QString::fromUtf8("\xF0\x9F\x8F\x86 Top 40")] = {
        {".977 Hitz", "http://18863.live.streamtheworld.com/977_HITS_SC"},
        {"Radio 105 Network", "http://icecast.unitedradio.it/Radio105.mp3"},
        {"1LIVE", "http://wdr-1live-live.icecast.wdr.de/wdr/1live/live/mp3/128/stream.mp3"},
        {"Antenne Bayern", "http://mp3channels.webradio.antenne.de/antenne"},
    };

    s[QString::fromUtf8("\xF0\x9F\xA4\x98 Metal")] = {
        {"Big R Radio - 80s Metal FM", "http://bigrradio.cdnstream1.com/5186_128"},
        {"Hard Rock Heaven", "http://hydra.cdnstream.com/1521_128"},
        {"Rock Antenne - Heavy Metal", "http://mp3channels.webradio.rockantenne.de/heavy-metal"},
        {"SomaFM Metal Detector (128k AAC)", "https://ice4.somafm.com/metal-128-aac"},
    };

    s[QString::fromUtf8("\xF0\x9F\x8E\xB7 Blues")] = {
        {"Jazz Radio Blues", "http://jazzblues.ice.infomaniak.ch/jazzblues-high.mp3"},
        {"Blues Radio", "http://cast3.radiohost.ovh:8352/"},
        {"1.FM - Blues Radio", "http://strm112.1.fm/blues_mobile_mp3"},
    };

    s[QString::fromUtf8("\xF0\x9F\xA4\xA0 Country")] = {
        {".977 Country", "http://26343.live.streamtheworld.com/977_COUNTRY_SC"},
        {"181.FM - Highway 181", "http://listen.181fm.com/181-highway_128k.mp3"},
        {"1.FM - Absolute Country Hits Radio", "http://strm112.1.fm/acountry_mobile_mp3"},
    };

    s[QString::fromUtf8("\xF0\x9F\x8E\xBA Reggae")] = {
        {"La Grosse Radio Reggae", "http://hd.lagrosseradio.info/lagrosseradio-reggae-192.mp3"},
        {"Reggae Radio Rastamusic.com", "http://origin-rastamusic.streamguys1.com/rastamusic.mp3"},
        {"REGGAE CHILL CAFE", "https://maggie.torontocast.com:2020/stream/reggaechillcafe"},
    };

    return s;
}
