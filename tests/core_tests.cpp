#include "config_manager.h"
#include "stations_manager.h"
#include "text_sanitize.h"
#include <QtTest>

class CoreTests : public QObject
{
    Q_OBJECT
    QTemporaryDir home;
    QString path;

    static void write(const QString &name, const QByteArray &data)
    {
        QFile file(name);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(data), data.size());
    }

    static QByteArray read(const QString &name)
    {
        QFile file(name);
        if (!file.open(QIODevice::ReadOnly)) return {};
        return file.readAll();
    }

private slots:
    void initTestCase()
    {
        QVERIFY(home.isValid());
        QVERIFY(qputenv("HOME", home.path().toUtf8()));
        QVERIFY(qputenv("XDG_CONFIG_HOME", home.path().toUtf8()));
        QCOMPARE(ConfigManager::configDir(), home.filePath("traywave"));
        path = home.filePath("traywave/stations.json");
    }

    void init()
    {
        QDir dir(home.filePath("traywave"));
        for (const auto &name : dir.entryList(QDir::Files))
            QVERIFY(dir.remove(name));
        write(path, "{}");
    }

    void roundTrip()
    {
        StationsManager manager;
        QSignalSpy changes(&manager, &StationsManager::stationsChanged);
        QVERIFY(manager.addCategory("Prazna"));
        QVERIFY(!manager.addCategory("Prazna"));
        QVERIFY(manager.addStation("🎵", "Šum", "https://example.org"));
        QVERIFY(manager.saveStations());
        QCOMPARE(changes.count(), 1);
        QCOMPARE(StationsManager().stations, manager.stations);
        QVERIFY(!(QFile::permissions(path) & (QFileDevice::ReadGroup | QFileDevice::ReadOther)));
    }

    void duplicateNames()
    {
        StationsManager m;
        m.addStation("A", "Radio", "one");
        m.addStation("A", "Radio", "two");
        QCOMPARE(m.moveStation("A", 1, "B", "Radio", "two"), 0);
        QCOMPARE(m.stations["A"].first().second, "one");
        QCOMPARE(m.stations["B"].first().second, "two");
        QCOMPARE(m.moveStation("A", 9, "C", "Radio", "three"), -1);
        QVERIFY(!m.stations.contains("C"));
    }

    void repeatedCorruption()
    {
        write(path + ".corrupt", "first");
        write(path, "{second");
        StationsManager m;
        QCOMPARE(read(path + ".corrupt"), "first");
        const auto copies = QDir(ConfigManager::configDir()).entryList({"stations.json.corrupt.*"});
        QCOMPARE(copies.size(), 1);
        QCOMPARE(read(ConfigManager::configDir() + "/" + copies.first()), "{second");
        QVERIFY(!m.stations.isEmpty());
        QCOMPARE(StationsManager().stations, m.stations);
    }

    void partialRecovery()
    {
        const QByteArray raw = R"({"A":[null,{"name":"Radio","url":"https://example.org"}],"B":5})";
        write(path, raw);
        StationsManager m;
        QCOMPARE(m.stations["A"].size(), 1);
        QCOMPARE(read(path + ".corrupt"), raw);
    }

    void failedWriteRollsBack()
    {
        StationsManager m;
        QSignalSpy changes(&m, &StationsManager::stationsChanged);
        m.addCategory("Saved");
        QVERIFY(m.saveStations());
        QVERIFY(QFile::remove(path));
        QVERIFY(QDir().mkdir(path));
        m.removeCategory("Saved");
        QVERIFY(!m.saveStations());
        QVERIFY(m.stations.contains("Saved"));
        QCOMPARE(changes.count(), 1);
        QVERIFY(QDir().rmdir(path));
    }

    void damagedConfig()
    {
        const auto file = home.filePath("traywave/config.json");
        write(file, "[]");
        ConfigManager config;
        QCOMPARE(config.get("volume").toInt(), 50);
        config.set("volume", 33);
        QCOMPARE(read(file + ".corrupt"), "[]");
        QCOMPARE(ConfigManager().get("volume").toInt(), 33);
    }

    void metadata()
    {
        QCOMPARE(TextSanitize::clean("  A\n\tB\u202e!  "), "A B!");
        QCOMPARE(TextSanitize::elide("🎵abc", 2), "🎵…");
        QCOMPARE(TextSanitize::richSafe("<b>Hi</b>"), "<qt>&lt;b&gt;Hi&lt;/b&gt;</qt>");
    }
};

QTEST_GUILESS_MAIN(CoreTests)
#include "core_tests.moc"
