// The offline index: every hack the app can show, loaded from the file the app
// ships with. Nothing in here touches the network.
#pragma once
#include <QHash>
#include <QJsonObject>
#include <QStringList>
#include <QVector>

// Where a file is. Either a plain URL, or a slice of the big ZIP on the
// Internet Archive, read with a byte range so nobody downloads gigabytes.
struct Ref {
    QString name, url, sha1;
    bool web = false;     // The site wants a real browser for this download.
    qint64 offset = -1, packed = 0;
    int method = 0, nameLength = 0;
    bool isSlice() const { return offset >= 0; }
    QString key() const { return isSlice() ? QStringLiteral("slice:%1").arg(offset) : url; }
    static Ref fromJson(const QJsonValue &v);
};

struct Hack {
    QString id, title, author, date, text, difficulty, type, length, version, warnings, page, base, header, archived;
    QStringList tags;
    double rating = 0;
    int votes = 0, downloads = 0, game = -1;
    bool demo = false, best = false;
    QVector<Ref> shots, files;
    QString hay;          // Lower case text the search looks through.
    bool oneClick() const { return !files.isEmpty() && !files.first().web; }
};

struct KnownRom { QString name, crc, sha1; qint64 size = 0; };

struct Game {
    QString id, title, shortTitle, platform, icon, from, to;
    QVector<KnownRom> roms;
    int count = 0, rank = 1000;
    bool custom = false;
};

class Catalog {
public:
    bool load(const QString &path, const QString &looksPath, const QString &updatesPath);
    void addHack(const QString &gameId, const QJsonObject &o);
    int addGame(Game g);
    void removeGame(const QString &id);
    void sortGames();

    const Hack *hack(const QString &id) const;
    int gameIndex(const QString &id) const { return m_gameById.value(id, -1); }
    const Game *game(const QString &id) const;
    // Which game a checksum belongs to, and what that dump is called.
    QPair<QString, QString> identify(const QString &crc) const;

    QVector<Hack> hacks;
    QVector<Game> games;
    QString generated, archive;

private:
    void rebuildGames();
    QHash<QString, int> m_hackById, m_gameById;
};

QByteArray gunzip(const QByteArray &data);
QByteArray inflateRaw(const QByteArray &data, qint64 expected = 0);
