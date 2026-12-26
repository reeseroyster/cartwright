#include "romlibrary.h"

#include <QDateTime>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

#include <algorithm>

#include "unpack.h"

namespace {

patch::Bytes bytes(const QByteArray &a) { return patch::Bytes(a.begin(), a.end()); }

rom::Platform platformOf(const QString &name) { return rom::fromExtension(QFileInfo(name).suffix().toStdString()); }

QByteArray readFile(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > (256ll << 20)) return {};
    return f.readAll();
}

QString hex(uint32_t crc) { return QStringLiteral("%1").arg(crc, 8, 16, QLatin1Char('0')); }

void fill(FoundRom *r, const QByteArray &data, rom::Platform platform) {
    const rom::Rom n = rom::normalize(bytes(data), platform);
    r->platform = QString::fromLatin1(rom::id(platform));
    r->crc = hex(patch::crc32(n.data));
}

} // namespace

bool RomLibrary::inspect(const QString &path, FoundRom *out) {
    const QFileInfo info(path);
    out->path = info.absoluteFilePath();
    out->size = info.size();
    out->modified = info.lastModified().toMSecsSinceEpoch();
    const QByteArray data = readFile(path);
    if (data.isEmpty()) return false;
    if (looksLikeArchive(data)) {
        bool ok;
        for (const ArchiveFile &f : readArchive(data, &ok)) {
            const rom::Platform p = platformOf(f.name);
            if (p == rom::Platform::Unknown) continue;
            out->member = f.name;
            fill(out, f.data, p);
            return true;
        }
        return false;
    }
    fill(out, data, platformOf(path));
    return true;
}

bool RomLibrary::read(const FoundRom &r, rom::Rom *out) {
    QByteArray data = readFile(r.path);
    if (data.isEmpty()) return false;
    if (!r.member.isEmpty()) {
        bool ok;
        QByteArray inner;
        for (const ArchiveFile &f : readArchive(data, &ok)) if (f.name == r.member) inner = f.data;
        if (inner.isEmpty()) return false;
        data = inner;
    }
    *out = rom::normalize(bytes(data), rom::fromId(r.platform.toStdString()));
    return true;
}

QVector<FoundRom> RomLibrary::scan(const QString &folder, const QString &skip, const QString &cacheFile) {
    QHash<QString, QJsonObject> known;
    QFile cf(cacheFile);
    if (cf.open(QIODevice::ReadOnly))
        for (const auto &v : QJsonDocument::fromJson(cf.readAll()).array()) { const QJsonObject o = v.toObject(); known.insert(o["path"].toString(), o); }

    QVector<FoundRom> found;
    QJsonArray save;
    if (!folder.isEmpty()) {
        QDirIterator it(folder, QDir::Files, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (it.hasNext()) {
            const QFileInfo info = it.nextFileInfo();
            const QString path = info.absoluteFilePath(), ext = info.suffix().toLower();
            // The finished games are ROMs too, but not ones to patch.
            if (!skip.isEmpty() && path.startsWith(skip + '/')) continue;
            const bool archive = ext == "zip" || ext == "7z";
            if (!archive && platformOf(path) == rom::Platform::Unknown) continue;
            FoundRom r;
            const QJsonObject o = known.value(path);
            if (!o.isEmpty() && o["size"].toInteger() == info.size() && o["modified"].toInteger() == info.lastModified().toMSecsSinceEpoch()) {
                r = {path, o["member"].toString(), o["crc"].toString(), {}, {}, o["platform"].toString(), info.size(), o["modified"].toInteger(), false};
            } else if (!inspect(path, &r)) {
                r = {path, {}, {}, {}, {}, {}, info.size(), info.lastModified().toMSecsSinceEpoch(), false};
            }
            save << QJsonObject{{"path", r.path}, {"member", r.member}, {"crc", r.crc}, {"platform", r.platform}, {"size", r.size}, {"modified", r.modified}};
            if (!r.crc.isEmpty()) found << r;
        }
    }
    QSaveFile sf(cacheFile);
    if (sf.open(QIODevice::WriteOnly)) { sf.write(QJsonDocument(save).toJson(QJsonDocument::Compact)); sf.commit(); }
    return found;
}

void RomLibrary::setFound(QVector<FoundRom> found, const Catalog &catalog) {
    for (FoundRom &r : found) {
        const auto [game, name] = catalog.identify(r.crc);
        r.gameId = game;
        r.name = name.isEmpty() ? QFileInfo(r.path).completeBaseName() : name;
        r.exact = !game.isEmpty();
    }
    std::sort(found.begin(), found.end(), [](const FoundRom &a, const FoundRom &b) { return a.name.localeAwareCompare(b.name) < 0; });
    m_found = std::move(found);
}

void RomLibrary::assign(const QString &gameId, const FoundRom &rom) {
    if (rom.path.isEmpty()) m_assigned.remove(gameId);
    else m_assigned.insert(gameId, rom);
}

QVector<FoundRom> RomLibrary::romsFor(const QString &gameId, const QString &crc) const {
    QVector<FoundRom> out;
    if (const auto it = m_assigned.constFind(gameId); it != m_assigned.constEnd()) out << *it;
    for (const FoundRom &r : m_found) if (r.gameId == gameId) out << r;
    if (!crc.isEmpty())
        std::stable_partition(out.begin(), out.end(), [&](const FoundRom &r) { return r.crc == crc; });
    return out;
}

const FoundRom *RomLibrary::byCrc(const QString &crc) const {
    for (const FoundRom &r : m_found) if (r.crc == crc) return &r;
    for (const FoundRom &r : m_assigned) if (r.crc == crc) return &r;
    return nullptr;
}
