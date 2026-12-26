// Whole installs, from one click to a finished file, against a small web server
// in this process and ROMs made up on the spot. Nothing here touches the
// internet or the user's own files.
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

#include <zlib.h>

#include "app.h"

static QByteArray crcHex(const QByteArray &d) {
    return QByteArray::number(quint32(crc32(0, reinterpret_cast<const Bytef *>(d.constData()), uInt(d.size()))), 16).rightJustified(8, '0');
}
static void le32(QByteArray &b, quint32 v) { for (int i = 0; i < 4; ++i) b.append(char(v >> (8 * i))); }
static quint32 crc(const QByteArray &d) { return quint32(crc32(0, reinterpret_cast<const Bytef *>(d.constData()), uInt(d.size()))); }
static void vlq(QByteArray &b, quint64 v) {
    while (true) { const char x = char(v & 0x7f); v >>= 7; if (!v) { b.append(char(x | 0x80)); return; } b.append(x); --v; }
}

static QByteArray makeRom(int seed, int size = 0x40000) {
    QByteArray d(size, 0);
    QRandomGenerator r(static_cast<quint32>(seed));
    for (char &c : d) c = char(r.generate());
    d.replace(0x7fc0, 21, "CARTWRIGHT TEST ROM  ");
    d[0x7fd5] = 0x20; d[0x7ffc] = 0; d[0x7ffd] = char(0x80);
    d[0x7fdc] = 0x34; d[0x7fdd] = 0x12; d[0x7fde] = char(0xcb); d[0x7fdf] = char(0xed);
    return d;
}
// The whole target as one literal run: the simplest valid BPS there is.
static QByteArray bps(const QByteArray &from, const QByteArray &to) {
    QByteArray p = "BPS1";
    vlq(p, quint64(from.size())); vlq(p, quint64(to.size())); vlq(p, 0);
    vlq(p, quint64(to.size() - 1) << 2 | 1);
    p += to;
    le32(p, crc(from)); le32(p, crc(to)); le32(p, crc(p));
    return p;
}
static QByteArray ips(int offset, const QByteArray &data) {
    QByteArray p = "PATCH";
    p.append(char(offset >> 16)).append(char(offset >> 8)).append(char(offset)).append(char(data.size() >> 8)).append(char(data.size()));
    return p + data + "EOF";
}
// A stored ZIP. `at` receives where each file's local header starts.
static QByteArray zip(const QList<QPair<QByteArray, QByteArray>> &files, QList<int> *at = nullptr) {
    QByteArray out, dir;
    for (const auto &[name, data] : files) {
        const int offset = int(out.size());
        if (at) *at << offset;
        QByteArray h;
        h.append(QByteArray::fromHex("14000000000000000000"));
        le32(h, crc(data)); le32(h, quint32(data.size())); le32(h, quint32(data.size()));
        h.append(char(name.size())).append(char(0)).append(char(0)).append(char(0));
        out += QByteArray("PK\x03\x04", 4) + h + name + data;
        dir += QByteArray("PK\x01\x02", 4) + QByteArray::fromHex("1400") + h + QByteArray(10, 0);
        le32(dir, quint32(offset));
        dir += name;
    }
    const int start = int(out.size());
    out += dir + QByteArray("PK\x05\x06\0\0\0\0", 8);
    for (int i = 0; i < 2; ++i) out.append(char(files.size())).append(char(0));
    le32(out, quint32(dir.size())); le32(out, quint32(start));
    return out + QByteArray(2, 0);
}

class Server : public QTcpServer {
public:
    QHash<QByteArray, QByteArray> files;
    QHash<QByteArray, QByteArray> extra;    // Extra header lines, and a status before them.
    QList<QByteArray> asked, agents;
    Server() {
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket *s = nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, this, [this, s] {
                QByteArray buffer = s->property("in").toByteArray() + s->readAll();
                if (!buffer.contains("\r\n\r\n")) { s->setProperty("in", buffer); return; }
                s->setProperty("in", QByteArray());
                const QByteArray path = buffer.split(' ').value(1);
                asked << path;
                for (const QByteArray &line : buffer.split('\n')) if (line.toLower().startsWith("user-agent:")) agents << line;
                QByteArray body = files.value(path), status = "200 OK", more;
                if (!files.contains(path)) status = "404 Not Found";
                if (extra.contains(path)) { status = extra[path].split('|')[0]; more = extra[path].split('|').value(1); body = "no"; }
                static const QRegularExpression range("Range: bytes=(\\d+)-(\\d+)", QRegularExpression::CaseInsensitiveOption);
                if (const auto m = range.match(QString::fromLatin1(buffer)); m.hasMatch() && status == "200 OK") {
                    body = body.mid(m.captured(1).toInt(), m.captured(2).toInt() - m.captured(1).toInt() + 1);
                    status = "206 Partial Content";
                }
                s->write("HTTP/1.1 " + status + "\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n" + more + "Connection: close\r\n\r\n" + body);
                s->disconnectFromHost();
            });
        });
        listen(QHostAddress::LocalHost);
    }
    QString url(const QByteArray &path) const { return QStringLiteral("http://127.0.0.1:%1").arg(serverPort()) + path; }
};

class AppTests : public QObject {
    Q_OBJECT
    QTemporaryDir *dir = nullptr;
    Server *server = nullptr;
    App *app = nullptr;
    QByteArray rom, other;
    QJsonArray hacks;

    QString path(const QString &p) const { return dir->path() + '/' + p; }
    void put(const QString &p, const QByteArray &d) {
        QDir().mkpath(QFileInfo(path(p)).path());
        QFile f(path(p));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(d);
    }
    static QByteArray slurp(const QString &p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<missing>"); }
    void addHack(const QString &id, const QJsonValue &file, QJsonObject more = {}) {
        QJsonObject o{{"id", id}, {"g", "snes-test"}, {"t", "Hack " + id}, {"a", "Someone"}, {"d", "2024-01-01"}, {"u", "https://example.org/" + id}, {"p", QJsonArray{file}}};
        for (auto it = more.begin(); it != more.end(); ++it) o[it.key()] = it.value();
        hacks << o;
    }
    QJsonObject remote(const QByteArray &p) { return {{"n", QString::fromLatin1(p.mid(1))}, {"u", server->url(p)}}; }
    void start(bool withRom = true) {
        if (withRom) put("home/Games/ROMs/some name.sfc", rom);
        const QByteArray sha = QCryptographicHash::hash(rom, QCryptographicHash::Sha1).toHex();
        const QJsonObject root{{"version", 1}, {"generated", "2024-01-01"}, {"archive", server->url("/archive.zip")},
            {"games", QJsonArray{QJsonObject{{"id", "snes-test"}, {"t", "Test Game"}, {"m", "snes"}, {"roms", QJsonArray{QJsonObject{{"n", "Test Game (USA)"}, {"c", QString(crcHex(rom))}, {"s", QString(sha)}, {"z", rom.size()}}}}}}},
            {"hacks", hacks}};
        const QByteArray json = QJsonDocument(root).toJson();
        put("catalog.gz", json);
        gzFile gz = gzopen(path("catalog.gz").toLocal8Bit().constData(), "wb");
        gzwrite(gz, json.constData(), unsigned(json.size()));
        gzclose(gz);
        app = new App({path("catalog.gz"), path("none"), path("config"), path("data"), path("cache"), path("home/Downloads"), path("home")});
        QTRY_VERIFY(!app->scanning());
    }
    QVariantMap job(const QString &id) { return app->jobs().value(id).toMap(); }
    QVariantMap entry() { return app->library().value(0).toMap(); }
    bool install(const QString &id) {
        QSignalSpy done(app, &App::finished);
        app->install(id);
        return (done.count() || done.wait(8000)) && done.first().at(1).toBool();
    }

private slots:
    void init() {
        dir = new QTemporaryDir;
        server = new Server;
        // Removed games go to the trash; not to the trash of whoever runs this.
        qputenv("XDG_DATA_HOME", dir->path().toLocal8Bit());
        rom = makeRom(1);
        other = makeRom(2);
        hacks = {};
        QDir().mkpath(path("home/Downloads"));
    }
    void cleanup() { delete app; app = nullptr; delete server; delete dir; }

    void oneClickFromZipToGame() {
        QByteArray want = rom; want.replace(0x9000, 5, "HELLO");
        server->files["/a.zip"] = zip({{"readme.txt", "hi"}, {"sub/My Hack.bps", bps(rom, want)}});
        addHack("smwc:1", remote("/a.zip"));
        start();
        QVERIFY(app->games().first().toMap()["ready"].toBool());
        QVERIFY(install("smwc:1"));
        QCOMPARE(entry()["path"].toString(), path("home/Games/Cartwright/Super Nintendo/Test Game/Hack smwc_1.sfc"));
        QCOMPARE(slurp(entry()["path"].toString()), want);
        QVERIFY(entry()["verified"].toBool());
        QCOMPARE(slurp(path("home/Games/ROMs/some name.sfc")), rom);
        QVERIFY(server->agents.first().contains("Cartwright/"));
        // Again: from the cache, onto the same file.
        const int asked = int(server->asked.size());
        QVERIFY(install("smwc:1"));
        QCOMPARE(int(server->asked.size()), asked);
        QCOMPARE(app->library().size(), 1);
        // The library survives a restart.
        delete app;
        start();
        QCOMPARE(app->library().size(), 1);
    }

    void withoutTheRomNothingIsDownloaded() {
        server->files["/a.bps"] = bps(rom, other);
        addHack("smwc:1", remote("/a.bps"));
        start(false);
        QVERIFY(!install("smwc:1"));
        QCOMPARE(job("smwc:1")["phase"].toString(), QString("norom"));
        QVERIFY(server->asked.isEmpty());
        // Dropping the ROM in the folder is enough; so is a ZIP of it.
        put("home/Games/ROMs/zipped.zip", zip({{"x.smc", QByteArray(512, 0) + rom}}));
        app->rescan();
        QTRY_VERIFY(app->games().first().toMap()["ready"].toBool());
        QVERIFY(install("smwc:1"));
        QCOMPARE(slurp(entry()["path"].toString()), other);
    }

    void aSliceOfTheBigArchive() {
        QList<int> at;
        QByteArray want = rom; want[0x9000] = char(want[0x9000] + 1);
        const QByteArray patch = bps(rom, want);
        server->files["/archive.zip"] = zip({{"junk", QByteArray(50000, 'j')}, {"p.bps", patch}, {"after", "x"}}, &at);
        addHack("rhdn:1", QJsonObject{{"n", "p.bps"}, {"z", QJsonArray{at[1], patch.size(), 0, 5}}});
        start();
        QVERIFY(install("rhdn:1"));
        QCOMPARE(slurp(entry()["path"].toString()), want);
    }

    void severalPatchesAsk() {
        QByteArray one = rom, two = rom; one.replace(0x9000, 3, "one"); two.replace(0x9000, 3, "two");
        server->files["/m.zip"] = zip({{"Game.bps", bps(rom, one)}, {"Game with extras.bps", bps(rom, two)}, {"For another ROM.bps", bps(other, two)}});
        addHack("smwc:1", remote("/m.zip"));
        start();
        app->install("smwc:1");
        QTRY_COMPARE(job("smwc:1")["phase"].toString(), QString("choose"));
        const QVariantList choices = job("smwc:1")["choices"].toList();
        QCOMPARE(choices.size(), 2);   // The one for a ROM that isn't here is left out.
        QVERIFY(choices[0].toMap()["recommended"].toBool());
        app->install("smwc:1", 0, choices[1].toMap()["name"].toString());
        QTRY_COMPARE(app->library().size(), 1);
        QCOMPARE(slurp(entry()["path"].toString()), two);
    }

    void headerAdviceFromTheCatalog() {
        // Too small to say anything about itself, so the catalog decides.
        QByteArray want = rom; want.replace(0x9000, 3, "abc");
        server->files["/h.ips"] = ips(0x9200, "abc");
        addHack("rhdn:1", remote("/h.ips"), {{"h", "yes"}});
        addHack("rhdn:2", remote("/h.ips"));
        start();
        QVERIFY(install("rhdn:1"));
        QCOMPARE(slurp(entry()["path"].toString()), want);
        QVERIFY(entry()["headerSure"].toBool());
        // Without advice it says so, and the other way is one press away.
        QVERIFY(install("rhdn:2"));
        QVERIFY(!entry()["headerSure"].toBool());
        QSignalSpy done(app, &App::finished);
        app->install("rhdn:2", 0, {}, "yes");
        QVERIFY(done.wait());
        QCOMPARE(slurp(entry()["path"].toString()), want);
    }

    void aWrongResultIsNeverSaved() {
        server->files["/w.ips"] = ips(0x9000, "abc");
        QJsonObject file = remote("/w.ips");
        file["s"] = QString(40, '0');
        addHack("rhdc:1", file);
        server->files["/o.bps"] = bps(other, rom);
        addHack("smwc:2", remote("/o.bps"));
        server->files["/t.txt"] = "hello";
        addHack("smwc:3", remote("/t.txt"));
        QByteArray damaged = bps(rom, other); damaged[99] = char(damaged[99] + 1);
        server->files["/d.bps"] = damaged;
        addHack("smwc:4", remote("/d.bps"));
        addHack("smwc:5", remote("/gone.zip"));
        start();
        for (const char *id : {"rhdc:1", "smwc:2", "smwc:3", "smwc:4", "smwc:5"}) {
            QVERIFY2(!install(id), id);
            QCOMPARE(job(id)["phase"].toString(), QString("failed"));
            QVERIFY(!job(id)["text"].toString().isEmpty());
        }
        QVERIFY(job("smwc:2")["text"].toString().contains(crcHex(other).toUpper()));
        QVERIFY(app->library().isEmpty());
        QVERIFY(!QDir(path("home/Games/Cartwright")).exists());
    }

    void aSiteThatWantsABrowserGetsOne() {
        server->extra["/download.php"] = "403 Forbidden|cf-mitigated: challenge\r\n";
        QJsonObject file = remote("/download.php");
        file["web"] = true;
        addHack("metroid:1", file);
        start();
        put("home/Downloads/old.bps", bps(rom, other));
        app->install("metroid:1");
        QTRY_COMPARE(job("metroid:1")["phase"].toString(), QString("browser"));
        QCOMPARE(server->asked.size(), 1);   // Asked once, took no for an answer.
        // An unrelated download is ignored, and so is the file from before.
        put("home/Downloads/holiday.zip", zip({{"photo.jpg", "not a patch"}}));
        QTest::qWait(2500);
        QCOMPARE(job("metroid:1")["phase"].toString(), QString("browser"));
        QByteArray want = rom; want.replace(0x9000, 3, "web");
        put("home/Downloads/Hack.zip", zip({{"hack.bps", bps(rom, want)}}));
        QTRY_COMPARE_WITH_TIMEOUT(app->library().size(), 1, 9000);
        QCOMPARE(slurp(entry()["path"].toString()), want);
        QVERIFY(app->waitingFor().isEmpty());
    }

    void aGameOfYourOwn() {
        start();
        put("mine.sfc", other);
        put("cool_patch.ips", ips(0x9000, "mine"));
        QByteArray want = other; want.replace(0x9000, 4, "mine");
        const QString id = app->addGame("My Game", "snes", QUrl::fromLocalFile(path("mine.sfc")), "#ff0000", "#0000ff");
        QVERIFY(!id.isEmpty());
        QTRY_VERIFY(!app->scanning());
        QVERIFY(app->gameForPatch(QUrl::fromLocalFile(path("cool_patch.ips"))).isEmpty());
        app->installFile(QUrl::fromLocalFile(path("cool_patch.ips")), id);
        QTRY_COMPARE(app->library().size(), 1);
        QCOMPARE(entry()["title"].toString(), QString("cool patch"));
        QCOMPARE(slurp(entry()["path"].toString()), want);
        app->removeGame(id);
        QCOMPARE(app->games().size(), 2);    // Not while something is installed.
        // Its own patch was kept, so it can be made again after a restart.
        const QString local = entry()["id"].toString();
        QFile::remove(path("cool_patch.ips"));
        delete app;
        start();
        QTRY_VERIFY(!app->scanning());
        QVERIFY(install(local));
        QCOMPARE(slurp(entry()["path"].toString()), want);
    }

    void aPatchThatNamesItsRomFindsItsGame() {
        put("p.bps", bps(rom, other));
        start();
        QCOMPARE(app->gameForPatch(QUrl::fromLocalFile(path("p.bps"))), QString("snes-test"));
    }

    void sameNameTwice() {
        server->files["/a.bps"] = bps(rom, other);
        server->files["/b.bps"] = bps(rom, rom);
        addHack("smwc:1", remote("/a.bps"), {{"t", "Twin: A/B?"}});
        addHack("smwc:2", remote("/b.bps"), {{"t", "Twin: A/B?"}});
        start();
        QVERIFY(install("smwc:1"));
        const QString first = entry()["path"].toString();
        QVERIFY(install("smwc:2"));
        QVERIFY(first != entry()["path"].toString());
        QCOMPARE(slurp(first), other);
        QCOMPARE(QFileInfo(first).fileName(), QString("Twin - A_B_.sfc"));
    }

    void playAndRemove() {
        server->files["/a.bps"] = bps(rom, other);
        addHack("smwc:1", remote("/a.bps"));
        start();
        QVERIFY(install("smwc:1"));
        const QString game = entry()["path"].toString();
        app->setEmulator("snes", "cp %1 \"" + path("played by.txt") + "\"");
        app->play("smwc:1");
        QTRY_COMPARE(slurp(path("played by.txt")), other);
        QCOMPARE(entry()["plays"].toInt(), 1);
        app->uninstall("smwc:1");
        QVERIFY(!QFile::exists(game));
        QVERIFY(app->library().isEmpty());
    }

    void searching() {
        addHack("smwc:1", remote("/a"), {{"t", "Star Quest"}, {"k", QJsonArray{"kaizo"}}, {"c", 5}, {"r", 5}, {"v", 1}});
        addHack("smwc:2", remote("/b"), {{"t", "Moon Quest"}, {"c", 50}, {"r", 4.8}, {"v", 200}, {"f", "Expert"}, {"demo", true}});
        start();
        HackModel *m = app->browse();
        const auto ask = [&](const char *key, const QVariant &v) { m->setProperty(key, v); m->refresh(); return m->count(); };
        QCOMPARE(m->idAt(0), QString("smwc:2"));
        QCOMPARE(ask("sort", "rated"), 2);
        QCOMPARE(m->idAt(0), QString("smwc:2"));    // 200 votes beat one.
        QCOMPARE(ask("query", "QUEST  kaizo"), 1);
        QCOMPARE(m->idAt(0), QString("smwc:1"));
        QCOMPARE(ask("query", "someone"), 2);
        QCOMPARE(ask("difficulty", "Expert"), 1);
        QCOMPARE(ask("finishedOnly", true), 0);
    }
};

QTEST_GUILESS_MAIN(AppTests)
#include "app_tests.moc"
