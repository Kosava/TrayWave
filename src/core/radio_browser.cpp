#include "radio_browser.h"
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QDnsLookup>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QCoreApplication>
#include <QRandomGenerator>
#include <QLoggingCategory>
#include <algorithm>
#include <QRegularExpression>
#include "text_sanitize.h"

Q_LOGGING_CATEGORY(lcRadioBrowser, "traywave.radiobrowser")

namespace {
// Rezerva ako SRV lookup ne uspe (radio-browser povremeno menja servere)
const QStringList kFallbackServers = {
    QStringLiteral("https://de1.api.radio-browser.info"),
    QStringLiteral("https://de2.api.radio-browser.info"),
    QStringLiteral("https://fi1.api.radio-browser.info"),
    QStringLiteral("https://nl1.api.radio-browser.info"),
    QStringLiteral("https://at1.api.radio-browser.info"),
};

// Najveci prihvatljiv odgovor (300 stanica je ~300 KB; liste zanrova/drzava manje)
constexpr qint64 kMaxResponseBytes = 16 * 1024 * 1024;

// SRV odgovor moze biti lazan (DNS spoofing) -> prihvatamo samo njihove servere
bool isTrustedApiHost(const QString &host)
{
    return host.endsWith(QLatin1String(".radio-browser.info"), Qt::CaseInsensitive)
           && !host.contains(QLatin1Char('/')) && !host.contains(QLatin1Char('@'));
}

QByteArray userAgent()
{
    // radio-browser trazi opisni User-Agent
    return QStringLiteral("TrayWave/%1").arg(QCoreApplication::applicationVersion()).toUtf8();
}
}

RadioBrowserClient::RadioBrowserClient(QObject *parent)
    : QObject(parent), m_nam(new QNetworkAccessManager(this))
{
    // Za testiranje / sopstveni server (lista odvojena zarezom, redom):
    // TRAYWAVE_RADIOBROWSER_URL=http://localhost:8080
    const QString override = qEnvironmentVariable("TRAYWAVE_RADIOBROWSER_URL");
    if (!override.isEmpty())
        m_servers = override.split(QLatin1Char(','), Qt::SkipEmptyParts);
}

QString RadioBrowserClient::currentServer() const
{
    return m_servers.isEmpty() ? QString() : m_servers.at(m_serverIndex % m_servers.size());
}

// ============ Pronalazenje servera ============

void RadioBrowserClient::whenReady(std::function<void()> fn)
{
    if (!m_servers.isEmpty()) {
        fn();
        return;
    }
    m_pending.append(std::move(fn));
    discoverServers();
}

void RadioBrowserClient::discoverServers()
{
    if (m_discovering)
        return;
    m_discovering = true;

    auto *dns = new QDnsLookup(QDnsLookup::SRV, QStringLiteral("_api._tcp.radio-browser.info"), this);
    connect(dns, &QDnsLookup::finished, this, [this, dns]() {
        dns->deleteLater();
        m_discovering = false;

        QStringList found;
        if (dns->error() == QDnsLookup::NoError) {
            for (const auto &rec : dns->serviceRecords()) {
                QString host = rec.target();
                if (host.endsWith(QLatin1Char('.')))
                    host.chop(1);
                if (isTrustedApiHost(host))
                    found << QStringLiteral("https://") + host;
                else
                    qCWarning(lcRadioBrowser) << "Ignoring untrusted SRV target" << host;
            }
        }
        if (found.isEmpty()) {
            qCDebug(lcRadioBrowser) << "SRV lookup failed (" << dns->errorString() << "), using fallback list";
            found = kFallbackServers;
        }
        // Nasumican redosled rasporedjuje opterecenje (preporuka radio-browser-a)
        std::shuffle(found.begin(), found.end(), *QRandomGenerator::global());
        m_servers = found;
        m_serverIndex = 0;
        qCDebug(lcRadioBrowser) << "Servers:" << m_servers;

        const auto pending = std::exchange(m_pending, {});
        for (const auto &fn : pending)
            fn();
    });
    dns->lookup();
}

// ============ Genericki GET sa failover-om ============

QNetworkReply *RadioBrowserClient::get(const QString &path, const QUrlQuery &query,
                                       const OkFn &ok, const FailFn &fail, int attempt)
{
    QUrl url(currentServer() + path);
    url.setQuery(query);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
    req.setTransferTimeout(10000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);

    qCDebug(lcRadioBrowser) << "GET" << url.toString();
    QNetworkReply *reply = m_nam->get(req);
    // Zlonameran/pokvaren server ne sme da napuni memoriju
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
        if (received > kMaxResponseBytes) {
            reply->setProperty("tooLarge", true);
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, path, query, ok, fail, attempt]() {
        reply->deleteLater();
        if (reply->property("tooLarge").toBool()) {
            fail(QStringLiteral("Response too large"));
            return;
        }
        if (reply->error() == QNetworkReply::OperationCanceledError)
            return;   // otkazano (nova pretraga)
        if (reply->error() != QNetworkReply::NoError) {
            qCDebug(lcRadioBrowser) << "Request failed on" << currentServer() << reply->errorString();
            if (attempt + 1 < m_servers.size()) {
                ++m_serverIndex;   // probaj sledeci server
                QNetworkReply *retry = get(path, query, ok, fail, attempt + 1);
                if (m_searchReply == reply)
                    m_searchReply = retry;
                return;
            }
            fail(reply->errorString());
            return;
        }
        ok(reply->readAll());
    });
    return reply;
}

// ============ Pretraga ============

void RadioBrowserClient::cancelSearch()
{
    ++m_searchSeq;   // rezultati starih pretraga se ignorisu
    if (m_searchReply) {
        QNetworkReply *r = m_searchReply;
        m_searchReply = nullptr;
        r->abort();
    }
}

void RadioBrowserClient::search(const RadioBrowserQuery &q)
{
    cancelSearch();
    const quint64 seq = m_searchSeq;

    QUrlQuery query;
    if (!q.name.isEmpty())
        query.addQueryItem(QStringLiteral("name"), q.name);
    if (!q.tag.isEmpty()) {
        query.addQueryItem(QStringLiteral("tag"), q.tag.toLower());
        query.addQueryItem(QStringLiteral("tagExact"), QStringLiteral("true"));
    }
    if (!q.countryCode.isEmpty())
        query.addQueryItem(QStringLiteral("countrycode"), q.countryCode.toUpper());
    query.addQueryItem(QStringLiteral("limit"), QString::number(q.limit));
    query.addQueryItem(QStringLiteral("hidebroken"), QStringLiteral("true"));
    query.addQueryItem(QStringLiteral("order"), QStringLiteral("clickcount"));
    query.addQueryItem(QStringLiteral("reverse"), QStringLiteral("true"));

    whenReady([this, seq, query]() {
        if (seq != m_searchSeq)
            return;
        m_searchReply = get(QStringLiteral("/json/stations/search"), query,
            [this, seq](const QByteArray &data) {
                if (seq == m_searchSeq)
                    emit searchFinished(parseStations(data));
            },
            [this, seq](const QString &err) {
                if (seq == m_searchSeq)
                    emit searchFailed(err);
            });
    });
}

QList<RadioBrowserStation> RadioBrowserClient::parseStations(const QByteArray &json)
{
    QList<RadioBrowserStation> result;
    const QJsonArray arr = QJsonDocument::fromJson(json).array();
    result.reserve(arr.size());

    for (const auto &v : arr) {
        const QJsonObject o = v.toObject();
        RadioBrowserStation s;
        // Sve sto stize sa servera se cisti i ogranicava po duzini
        static const QRegularExpression uuidRx(QStringLiteral("^[0-9a-fA-F-]{8,64}$"));
        s.uuid = o.value("stationuuid").toString();
        if (!uuidRx.match(s.uuid).hasMatch())
            s.uuid.clear();   // koristi se u putanji /json/url/<uuid>
        s.name = TextSanitize::clean(o.value("name").toString(), 120);
        s.url = o.value("url_resolved").toString().trimmed();
        if (s.url.isEmpty())
            s.url = o.value("url").toString().trimmed();
        if (s.url.size() > 2048 || s.url.contains(QRegularExpression(QStringLiteral("[\\s\\x00-\\x1f]"))))
            continue;
        s.country = TextSanitize::clean(o.value("country").toString(), 60);
        s.countryCode = o.value("countrycode").toString().trimmed().toUpper();
        if (s.countryCode.size() != 2 || !s.countryCode.at(0).isLetter() || !s.countryCode.at(1).isLetter())
            s.countryCode.clear();
        s.codec = TextSanitize::clean(o.value("codec").toString(), 12);
        s.bitrate = o.value("bitrate").toInt();
        s.votes = o.value("votes").toInt();
        s.clickCount = o.value("clickcount").toInt();
        for (const auto &t : o.value("tags").toString().split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            const QString tag = TextSanitize::clean(t, 30);
            if (!tag.isEmpty() && s.tags.size() < 12)
                s.tags << tag;
        }

        // Samo ono sto TrayWave moze da pusti
        if (s.name.isEmpty() || !(s.url.startsWith(QLatin1String("http://"))
                                  || s.url.startsWith(QLatin1String("https://"))))
            continue;
        result.append(s);
    }
    return result;
}

// ============ Liste za padajuce menije ============

void RadioBrowserClient::fetchTags(int limit)
{
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("order"), QStringLiteral("stationcount"));
    query.addQueryItem(QStringLiteral("reverse"), QStringLiteral("true"));
    query.addQueryItem(QStringLiteral("hidebroken"), QStringLiteral("true"));
    query.addQueryItem(QStringLiteral("limit"), QString::number(limit));

    whenReady([this, query]() {
        get(QStringLiteral("/json/tags"), query,
            [this](const QByteArray &data) {
                QList<RadioBrowserTag> tags;
                for (const auto &v : QJsonDocument::fromJson(data).array()) {
                    const QJsonObject o = v.toObject();
                    const QString name = TextSanitize::clean(o.value("name").toString(), 40).toLower();
                    const int count = o.value("stationcount").toInt();
                    // izbaci smece: predugacke tagove i one sa par stanica
                    if (name.isEmpty() || name.size() > 30 || count < 5)
                        continue;
                    tags.append({name, count});
                }
                emit tagsLoaded(tags);
            },
            [](const QString &) {});   // tiho: UI ima ugradjenu rezervnu listu
    });
}

void RadioBrowserClient::fetchCountries()
{
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("order"), QStringLiteral("stationcount"));
    query.addQueryItem(QStringLiteral("reverse"), QStringLiteral("true"));
    query.addQueryItem(QStringLiteral("hidebroken"), QStringLiteral("true"));

    whenReady([this, query]() {
        get(QStringLiteral("/json/countries"), query,
            [this](const QByteArray &data) {
                QList<RadioBrowserCountry> countries;
                for (const auto &v : QJsonDocument::fromJson(data).array()) {
                    const QJsonObject o = v.toObject();
                    RadioBrowserCountry c;
                    c.name = TextSanitize::clean(o.value("name").toString(), 60);
                    c.code = o.value("iso_3166_1").toString().trimmed().toUpper();
                    c.stationCount = o.value("stationcount").toInt();
                    if (c.name.isEmpty() || c.code.size() != 2 || c.stationCount <= 0)
                        continue;
                    countries.append(c);
                }
                emit countriesLoaded(countries);
            },
            [](const QString &) {});
    });
}

void RadioBrowserClient::registerClick(const QString &stationUuid)
{
    static const QRegularExpression uuidRx(QStringLiteral("^[0-9a-fA-F-]{8,64}$"));
    if (!uuidRx.match(stationUuid).hasMatch())
        return;
    whenReady([this, stationUuid]() {
        get(QStringLiteral("/json/url/") + stationUuid, {},
            [](const QByteArray &) {}, [](const QString &) {});
    });
}
