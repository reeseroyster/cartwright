#include "catalog.h"

#include <QColor>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>

#include <zlib.h>

static QByteArray inflateWith(const QByteArray &data, int windowBits, qint64 expected) {
    z_stream z{};
    if (inflateInit2(&z, windowBits) != Z_OK) return {};
    QByteArray out;
    out.reserve(expected > 0 ? expected : data.size() * 4);
    char buffer[65536];
    z.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.constData()));
    z.avail_in = uInt(data.size());
    int ret;
    do {
        z.next_out = reinterpret_cast<Bytef *>(buffer);
        z.avail_out = sizeof buffer;
        ret = inflate(&z, Z_NO_FLUSH);
        if (ret != Z_OK && ret != Z_STREAM_END) { inflateEnd(&z); return {}; }
        out.append(buffer, qsizetype(sizeof buffer - z.avail_out));
    } while (ret != Z_STREAM_END);
    inflateEnd(&z);
    return out;
}

QByteArray gunzip(const QByteArray &data) { return inflateWith(data, 15 + 16, 0); }
QByteArray inflateRaw(const QByteArray &data, qint64 expected) { return inflateWith(data, -15, expected); }

Ref Ref::fromJson(const QJsonValue &v) {
    Ref r;
    if (v.isString()) { r.url = v.toString(); r.name = r.url.section('/', -1); return r; }
    const QJsonObject o = v.toObject();
    r.name = o["n"].toString();
    r.url = o["u"].toString();
    r.sha1 = o["s"].toString().toLower();
    r.web = o["web"].toBool();
    const QJsonArray z = o["z"].toArray();
    if (z.size() == 4) {
        r.offset = z[0].toInteger();
        r.packed = z[1].toInteger();
        r.method = z[2].toInt();
        r.nameLength = z[3].toInt();
    }
    return r;
}

void Catalog::addHack(const QString &gameId, const QJsonObject &o) {
    const int g = gameIndex(gameId);
    if (g < 0) return;
    Hack h;
    h.game = g;
    h.id = o["id"].toString();
    h.title = o["t"].toString();
    h.author = o["a"].toString();
    h.date = o["d"].toString();
    h.text = o["x"].toString();
    h.difficulty = o["f"].toString();
    h.type = o["y"].toString();
    h.length = o["n"].toString();
    h.version = o["e"].toString();
    h.warnings = o["w"].toString();
    h.page = o["u"].toString();
    h.base = o["b"].toString();
    h.header = o["h"].toString();
    h.archived = o["ar"].toString();
    h.rating = o["r"].toDouble();
    h.votes = o["v"].toInt();
    h.downloads = o["c"].toInt();
    h.demo = o["demo"].toBool();
    h.best = o["best"].toBool();
    for (const auto &t : o["k"].toArray()) h.tags << t.toString();
    for (const auto &r : o["i"].toArray()) h.shots << Ref::fromJson(r);
    // ROMhacking.net put the title screen first, often the unchanged original
    // one. A picture of the game says more on a card.
    if (h.shots.size() > 1 && h.shots.first().isSlice()) h.shots.move(0, 1);
    for (const auto &r : o["p"].toArray()) h.files << Ref::fromJson(r);
    h.hay = (h.title + ' ' + h.author + ' ' + h.tags.join(' ') + ' ' + h.type + ' ' + games[g].title).toLower();
    const auto known = m_hackById.constFind(h.id);
    if (known != m_hackById.constEnd()) { hacks[*known] = std::move(h); return; }
    ++games[g].count;
    m_hackById.insert(h.id, int(hacks.size()));
    hacks << std::move(h);
}

int Catalog::addGame(Game g) {
    if (g.shortTitle.isEmpty()) g.shortTitle = QString(g.title).remove(QStringLiteral("The Legend of "));
    if (g.from.isEmpty()) {
        // A steady color of its own for every game nobody picked one for.
        const int hue = QCryptographicHash::hash(g.id.toUtf8(), QCryptographicHash::Md5).at(0) & 0xff;
        g.from = QColor::fromHsv(hue * 360 / 256, 150, 235).name();
        g.to = QColor::fromHsv((hue * 360 / 256 + 40) % 360, 200, 130).name();
    }
    m_gameById.insert(g.id, int(games.size()));
    games << std::move(g);
    return int(games.size()) - 1;
}

void Catalog::removeGame(const QString &id) {
    const int at = gameIndex(id);
    if (at < 0 || !games[at].custom) return;
    games.removeAt(at);
    for (Hack &h : hacks) if (h.game > at) --h.game;
    rebuildGames();
}

void Catalog::rebuildGames() {
    m_gameById.clear();
    for (int i = 0; i < games.size(); ++i) m_gameById.insert(games[i].id, i);
}

void Catalog::sortGames() {
    QVector<int> order(games.size()), place(games.size());
    for (int i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        const Game &x = games[a], &y = games[b];
        if (x.rank != y.rank) return x.rank < y.rank;
        return x.count > y.count;
    });
    QVector<Game> sorted;
    for (int i = 0; i < order.size(); ++i) { place[order[i]] = i; sorted << games[order[i]]; }
    games = sorted;
    for (Hack &h : hacks) h.game = place[h.game];
    rebuildGames();
}

bool Catalog::load(const QString &path, const QString &looksPath, const QString &updatesPath) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QJsonObject root = QJsonDocument::fromJson(gunzip(f.readAll())).object();
    if (root["version"].toInt() != 1) return false;
    generated = root["generated"].toString();
    archive = root["archive"].toString();

    QHash<QString, QJsonObject> looks;
    QFile lf(looksPath);
    if (lf.open(QIODevice::ReadOnly)) {
        int rank = 0;
        for (const auto &v : QJsonDocument::fromJson(lf.readAll()).array()) {
            QJsonObject o = v.toObject();
            o["rank"] = rank++;
            looks.insert(o["id"].toString(), o);
        }
    }
    for (const auto &v : root["games"].toArray()) {
        const QJsonObject o = v.toObject();
        Game g;
        g.id = o["id"].toString();
        g.title = o["t"].toString();
        g.platform = o["m"].toString();
        const QJsonObject look = looks.value(g.id);
        g.shortTitle = look["short"].toString();
        g.icon = look["icon"].toString();
        g.from = look["from"].toString();
        g.to = look["to"].toString();
        g.rank = look.isEmpty() ? 1000 : look["rank"].toInt();
        for (const auto &r : o["roms"].toArray()) {
            const QJsonObject x = r.toObject();
            g.roms << KnownRom{x["n"].toString(), x["c"].toString(), x["s"].toString(), x["z"].toInteger()};
        }
        addGame(g);
    }
    const QJsonArray all = root["hacks"].toArray();
    hacks.reserve(all.size());
    for (const auto &v : all) { const QJsonObject o = v.toObject(); addHack(o["g"].toString(), o); }
    // What "Check for new hacks" found since this catalog was built.
    QFile uf(updatesPath);
    if (uf.open(QIODevice::ReadOnly))
        for (const auto &v : QJsonDocument::fromJson(uf.readAll()).object()["hacks"].toArray()) {
            const QJsonObject o = v.toObject();
            addHack(o["g"].toString(), o);
        }
    sortGames();
    return !hacks.isEmpty();
}

const Hack *Catalog::hack(const QString &id) const {
    const auto it = m_hackById.constFind(id);
    return it == m_hackById.constEnd() ? nullptr : &hacks[*it];
}

const Game *Catalog::game(const QString &id) const {
    const int i = gameIndex(id);
    return i < 0 ? nullptr : &games[i];
}

QPair<QString, QString> Catalog::identify(const QString &crc) const {
    for (const Game &g : games)
        for (const KnownRom &r : g.roms)
            if (r.crc == crc) return {g.id, r.name};
    return {};
}
