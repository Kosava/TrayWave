#pragma once
// Klijent za radio-browser.info (javna baza od ~50.000 stanica, bez API kljuca).
#include <QObject>
#include <QList>
#include <QStringList>
#include <QPointer>
#include <QUrlQuery>
#include <QNetworkReply>
#include <functional>

class QNetworkAccessManager;

struct RadioBrowserStation {
    QString uuid;
    QString name;
    QString url;          // url_resolved ako postoji, inace url
    QString country;
    QString countryCode;
    QString codec;
    int bitrate = 0;
    QStringList tags;
    int votes = 0;
    int clickCount = 0;
};

struct RadioBrowserTag {
    QString name;
    int stationCount = 0;
};

struct RadioBrowserCountry {
    QString code;         // "RS"
    QString name;         // "Serbia"
    int stationCount = 0;
};

struct RadioBrowserQuery {
    QString name;         // deo imena (prazno = bilo koje)
    QString tag;          // tacan zanr, npr. "jazz" (prazno = bilo koji)
    QString countryCode;  // "RS" (prazno = bilo koja)
    int limit = 300;
    bool isEmpty() const { return name.isEmpty() && tag.isEmpty() && countryCode.isEmpty(); }
};

class RadioBrowserClient : public QObject
{
    Q_OBJECT
public:
    explicit RadioBrowserClient(QObject *parent = nullptr);

    void search(const RadioBrowserQuery &query);
    void cancelSearch();
    // Liste za padajuce menije (sortirane po broju stanica)
    void fetchTags(int limit = 250);
    void fetchCountries();
    // "Klik" povecava popularnost stanice u bazi (lepo ponasanje prema servisu)
    void registerClick(const QString &stationUuid);

signals:
    void searchFinished(const QList<RadioBrowserStation> &stations);
    void searchFailed(const QString &message);
    void tagsLoaded(const QList<RadioBrowserTag> &tags);
    void countriesLoaded(const QList<RadioBrowserCountry> &countries);

private:
    using OkFn = std::function<void(const QByteArray &)>;
    using FailFn = std::function<void(const QString &)>;

    QNetworkAccessManager *m_nam;
    QStringList m_servers;        // npr. "https://de1.api.radio-browser.info"
    int m_serverIndex = 0;
    bool m_discovering = false;
    QList<std::function<void()>> m_pending;   // zahtevi koji cekaju listu servera
    QPointer<QNetworkReply> m_searchReply;
    quint64 m_searchSeq = 0;

    void discoverServers();
    void whenReady(std::function<void()> fn);
    // GET sa automatskim prelaskom na sledeci server kad jedan ne odgovara
    QNetworkReply *get(const QString &path, const QUrlQuery &query,
                       const OkFn &ok, const FailFn &fail, int attempt = 0);
    QString currentServer() const;

    static QList<RadioBrowserStation> parseStations(const QByteArray &json);
};
