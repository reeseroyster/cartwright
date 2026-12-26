#include "unpack.h"

#include <archive.h>
#include <archive_entry.h>

bool looksLikeArchive(const QByteArray &d) {
    return d.startsWith("PK\x03\x04") || d.startsWith("7z\xbc\xaf\x27\x1c") || d.startsWith("Rar!\x1a\x07");
}

QVector<ArchiveFile> readArchive(const QByteArray &data, bool *ok, qint64 maxFile) {
    QVector<ArchiveFile> files;
    *ok = false;
    struct archive *a = archive_read_new();
    archive_read_support_filter_all(a);
    archive_read_support_format_zip(a);
    archive_read_support_format_7zip(a);
    archive_read_support_format_rar(a);
    archive_read_support_format_rar5(a);
    // Old archives name files in whatever code page the author's PC used.
    archive_read_set_options(a, "hdrcharset=UTF-8");
    if (archive_read_open_memory(a, data.constData(), size_t(data.size())) == ARCHIVE_OK) {
        archive_entry *e;
        qint64 total = 0;
        int r;
        while ((r = archive_read_next_header(a, &e)) == ARCHIVE_OK || r == ARCHIVE_WARN) {
            if (archive_entry_filetype(e) == AE_IFDIR) continue;
            const char *utf8 = archive_entry_pathname_utf8(e);
            const char *raw = utf8 ? utf8 : archive_entry_pathname(e);
            ArchiveFile f{raw ? (utf8 ? QString::fromUtf8(raw) : QString::fromLocal8Bit(raw)) : QStringLiteral("file"), {}};
            char buffer[65536];
            la_ssize_t n;
            bool skip = false;
            while ((n = archive_read_data(a, buffer, sizeof buffer)) > 0) {
                total += n;
                // A tiny file that unpacks to gigabytes is an attack, not a patch.
                if (f.data.size() + n > maxFile || total > (512ll << 20)) { skip = true; break; }
                f.data.append(buffer, qsizetype(n));
            }
            if (n < 0) break;
            if (!skip) files << f;
        }
        *ok = r == ARCHIVE_EOF;
    }
    archive_read_free(a);
    return files;
}
