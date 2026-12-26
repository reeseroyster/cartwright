// The user's own ROMs: finds them, works out which game each one is, and hands
// out clean copies to patch. It never writes to them.
#pragma once
#include <QHash>
#include <QObject>
#include <QVector>

#include "catalog.h"
#include "core/rom.h"

struct FoundRom {
    QString path, member, crc, gameId, name;   // `member` is the file inside a ZIP or 7z.
    QString platform;
    qint64 size = 0, modified = 0;
    bool exact = false;                        // Matches a known cartridge dump.
};

class RomLibrary {
public:
    explicit RomLibrary(const QString &cacheFile) : m_cacheFile(cacheFile) {}

    // Reads every ROM under `folder`. Slow the first time; files that have not
    // changed since are remembered. Safe to call from a worker thread.
    static QVector<FoundRom> scan(const QString &folder, const QString &skip, const QString &cacheFile);
    void setFound(QVector<FoundRom> found, const Catalog &catalog);
    // A ROM the user picked by hand for a game, known dump or not.
    void assign(const QString &gameId, const FoundRom &rom);

    // The ROMs to try for a game, best first. `crc` puts an exact match on top.
    QVector<FoundRom> romsFor(const QString &gameId, const QString &crc = {}) const;
    const FoundRom *byCrc(const QString &crc) const;
    const QVector<FoundRom> &all() const { return m_found; }

    static bool read(const FoundRom &rom, rom::Rom *out);
    static bool inspect(const QString &path, FoundRom *out);

private:
    QString m_cacheFile;
    QVector<FoundRom> m_found;
    QHash<QString, FoundRom> m_assigned;
};
