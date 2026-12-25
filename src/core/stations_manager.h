#pragma once
#include <QObject>
#include <QString>
#include <QMap>
#include <QList>
#include <QPair>

using Station = QPair<QString, QString>; // name, url
using StationList = QList<Station>;
using StationMap = QMap<QString, StationList>;

class StationsManager : public QObject
{
    Q_OBJECT
public:
    explicit StationsManager(QObject *parent = nullptr);

    bool loadStations();
    bool saveStations();

    QStringList getCategories() const;
    StationList getStationsInCategory(const QString &category) const;
    StationMap getAllStations() const;

    bool addCategory(const QString &name);
    bool removeCategory(const QString &name);
    bool addStation(const QString &category, const QString &name, const QString &url);
    bool removeStation(const QString &category, int index);
    bool removeStationByName(const QString &category, const QString &name);
    bool updateStation(const QString &category, int index, const QString &name, const QString &url);
    // Premesta stanicu (po indeksu) u drugu kategoriju; vraca novi indeks ili -1
    int moveStation(const QString &fromCategory, int index, const QString &toCategory,
                    const QString &name, const QString &url);

    StationMap stations;

signals:
    void stationsChanged();

private:
    QString m_stationsFile;
    StationMap m_saved;
    bool m_writable = true;
    StationMap getDefaultStations() const;
};
