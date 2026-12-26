// Reading ZIP, 7z and RAR files, from memory.
#pragma once
#include <QByteArray>
#include <QString>
#include <QVector>

struct ArchiveFile { QString name; QByteArray data; };

bool looksLikeArchive(const QByteArray &data);
// Every file inside, skipping ones over `maxFile` bytes. `ok` is false when
// the archive is damaged or in a format that can't be read.
QVector<ArchiveFile> readArchive(const QByteArray &data, bool *ok, qint64 maxFile = 80ll << 20);
