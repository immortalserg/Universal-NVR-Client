#include "core/Database.h"

#include <QTemporaryDir>
#include <QSqlQuery>
#include <QtTest>

using namespace rl;

class TestDatabase : public QObject
{
    Q_OBJECT

    // Current schema version; bump alongside new migrations in Database.cpp.
    static constexpr int kSchemaVersion = 4;

private slots:
    void migratesToCurrent()
    {
        QTemporaryDir dir;
        Database db(dir.filePath("t.db"), QStringLiteral("test_migrate"));
        QVERIFY2(db.open(), qPrintable(db.lastError()));
        QCOMPARE(db.schemaVersion(), kSchemaVersion);
    }

    void openIsIdempotent()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("t.db");
        {
            Database db(path, QStringLiteral("test_idem_1"));
            QVERIFY(db.open());
        }
        Database db2(path, QStringLiteral("test_idem_2"));
        QVERIFY(db2.open());
        QCOMPARE(db2.schemaVersion(), kSchemaVersion);
    }

    void eventCrud()
    {
        QTemporaryDir dir;
        Database db(dir.filePath("t.db"), QStringLiteral("test_events"));
        QVERIFY(db.open());
        EventRecord e;
        e.hostId = 7;
        e.timestamp = 1700000000;
        e.type = QStringLiteral("person");
        e.camera = QStringLiteral("Front Door");
        QVERIFY(db.addEvent(e) > 0);
        e.timestamp = 1700000100;
        e.type = QStringLiteral("vehicle");
        QVERIFY(db.addEvent(e) > 0);

        const QVector<EventRecord> evs = db.recentEvents(10);
        QCOMPARE(evs.size(), 2);
        QCOMPARE(evs[0].type, QStringLiteral("vehicle")); // newest first
        QCOMPARE(evs[1].type, QStringLiteral("person"));
        QVERIFY(db.clearEvents());
        QCOMPARE(db.recentEvents(10).size(), 0);
    }

    void deleteEventsBeforeCutoff()
    {
        QTemporaryDir dir;
        Database db(dir.filePath("t.db"), QStringLiteral("test_event_age"));
        QVERIFY(db.open());
        EventRecord e;
        e.hostId = 7;
        e.type = QStringLiteral("motion");
        e.timestamp = 1000; // old, with a snapshot
        const qint64 oldId = db.addEvent(e);
        QVERIFY(db.setEventThumbnail(oldId, QStringLiteral("/tmp/event_old.jpg")));
        e.timestamp = 1500; // old, no snapshot
        QVERIFY(db.addEvent(e) > 0);
        e.timestamp = 5000; // recent
        e.type = QStringLiteral("person");
        QVERIFY(db.addEvent(e) > 0);

        const QStringList thumbs = db.deleteEventsBefore(2000);
        QCOMPARE(thumbs, QStringList{QStringLiteral("/tmp/event_old.jpg")});
        const QVector<EventRecord> left = db.recentEvents(10);
        QCOMPARE(left.size(), 1);
        QCOMPARE(left[0].type, QStringLiteral("person"));
        QVERIFY(db.deleteEventsBefore(2000).isEmpty()); // nothing more to remove
    }


    void tendaP2pCrud()
    {
        QTemporaryDir dir;
        Database db(dir.filePath("t.db"),
                    QStringLiteral("test_tenda_p2p"));
        QVERIFY(db.open());

        HostRecord rec;
        rec.kind = QStringLiteral("nvr");
        rec.provider = QStringLiteral("tenda");
        rec.connectionMode = QStringLiteral("uid");
        rec.transport = QStringLiteral("xp2p");
        rec.uid = QStringLiteral("LB_TEST_DEVICE");
        rec.name = QStringLiteral("Tenda NVR");
        rec.model = QStringLiteral("N3L-8H");
        rec.username = QStringLiteral("admin");
        rec.port = 0;
        rec.https = false;

        const qint64 id = db.addHost(rec);
        QVERIFY2(id > 0, qPrintable(db.lastError()));

        auto hosts = db.hosts();
        QCOMPARE(hosts.size(), 1);
        QCOMPARE(hosts[0].provider, QStringLiteral("tenda"));
        QCOMPARE(hosts[0].connectionMode, QStringLiteral("uid"));
        QCOMPARE(hosts[0].transport, QStringLiteral("xp2p"));
        QCOMPARE(hosts[0].uid, QStringLiteral("LB_TEST_DEVICE"));
        QVERIFY(hosts[0].addr.isEmpty());

        hosts[0].uid = QStringLiteral("LB_UPDATED_DEVICE");
        QVERIFY(db.updateHost(hosts[0]));
        QCOMPARE(db.hosts()[0].uid,
                 QStringLiteral("LB_UPDATED_DEVICE"));

        QVERIFY(db.removeHost(id));
        QVERIFY(db.hosts().isEmpty());
    }

    void genericStreamProvider()
    {
        QTemporaryDir dir;
        Database db(dir.filePath("t.db"),
                    QStringLiteral("test_generic_stream"));
        QVERIFY(db.open());

        HostRecord rec;
        rec.kind = QStringLiteral("stream");
        rec.name = QStringLiteral("Test stream");
        rec.addr = QStringLiteral("rtsp://127.0.0.1/test");

        QVERIFY(db.addHost(rec) > 0);

        const auto hosts = db.hosts();
        QCOMPARE(hosts.size(), 1);
        QCOMPARE(hosts[0].provider, QStringLiteral("generic"));
        QCOMPARE(hosts[0].connectionMode, QStringLiteral("url"));
    }


    void migrateExistingV3()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("legacy.db");
        const QString connection = QStringLiteral("legacy_v3");

        {
            auto sql = QSqlDatabase::addDatabase(
                QStringLiteral("QSQLITE"), connection);
            sql.setDatabaseName(path);
            QVERIFY(sql.open());

            QSqlQuery q(sql);

            QVERIFY(q.exec("CREATE TABLE schema_version "
                           "(version INTEGER NOT NULL)"));

            QVERIFY(q.exec("INSERT INTO schema_version VALUES (3)"));

            QVERIFY(q.exec(
                "CREATE TABLE hosts ("
                "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "kind TEXT NOT NULL,"
                "name TEXT NOT NULL,"
                "addr TEXT NOT NULL,"
                "port INTEGER NOT NULL DEFAULT 443,"
                "https INTEGER NOT NULL DEFAULT 1,"
                "username TEXT NOT NULL DEFAULT '',"
                "model TEXT NOT NULL DEFAULT '',"
                "created_at TEXT NOT NULL DEFAULT (datetime('now')),"
                "transport TEXT NOT NULL DEFAULT 'http')"
            ));

            QVERIFY(q.exec(
                "INSERT INTO hosts "
                "(kind,name,addr,transport) VALUES "
                "('camera','Legacy camera','192.168.1.20','baichuan'),"
                "('stream','Legacy stream','rtsp://localhost/test','http')"
            ));
        }

        QSqlDatabase::removeDatabase(connection);

        Database db(path, QStringLiteral("migrated_v4"));
        QVERIFY2(db.open(), qPrintable(db.lastError()));
        QCOMPARE(db.schemaVersion(), 4);

        const auto hosts = db.hosts();

        QCOMPARE(hosts.size(), 2);

        QCOMPARE(hosts[0].name, QStringLiteral("Legacy camera"));
        QCOMPARE(hosts[0].provider, QStringLiteral("reolink"));
        QCOMPARE(hosts[0].connectionMode, QStringLiteral("ip"));
        QCOMPARE(hosts[0].transport, QStringLiteral("baichuan"));

        QCOMPARE(hosts[1].name, QStringLiteral("Legacy stream"));
        QCOMPARE(hosts[1].provider, QStringLiteral("generic"));
        QCOMPARE(hosts[1].connectionMode, QStringLiteral("url"));

        QVERIFY(hosts[0].uid.isEmpty());
        QVERIFY(hosts[1].uid.isEmpty());
    }

    void hostCrud()
    {
        QTemporaryDir dir;
        Database db(dir.filePath("t.db"), QStringLiteral("test_crud"));
        QVERIFY(db.open());

        HostRecord rec;
        rec.kind = QStringLiteral("camera");
        rec.name = QStringLiteral("Front Door");
        rec.addr = QStringLiteral("192.168.1.20");
        rec.port = 443;
        rec.https = true;
        rec.username = QStringLiteral("admin");
        const qint64 id = db.addHost(rec);
        QVERIFY2(id > 0, qPrintable(db.lastError()));

        QVector<HostRecord> hosts = db.hosts();
        QCOMPARE(hosts.size(), 1);
        QCOMPARE(hosts[0].name, QStringLiteral("Front Door"));
        QCOMPARE(hosts[0].https, true);
        QCOMPARE(hosts[0].transport, QStringLiteral("http"));

        hosts[0].transport = QStringLiteral("baichuan");
        QVERIFY(db.updateHost(hosts[0]));
        QCOMPARE(db.hosts()[0].transport, QStringLiteral("baichuan"));

        hosts[0].name = QStringLiteral("Back Door");
        hosts[0].model = QStringLiteral("RLC-810A");
        QVERIFY(db.updateHost(hosts[0]));
        QCOMPARE(db.hosts()[0].name, QStringLiteral("Back Door"));
        QCOMPARE(db.hosts()[0].model, QStringLiteral("RLC-810A"));

        QVERIFY(db.removeHost(id));
        QCOMPARE(db.hosts().size(), 0);
    }
};

QTEST_GUILESS_MAIN(TestDatabase)
#include "test_database.moc"
