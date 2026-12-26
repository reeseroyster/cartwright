#include "patcher.h"

#include <QFileInfo>
#include <QRegularExpression>

#include "unpack.h"

namespace {

QString hex(uint32_t crc) { return QStringLiteral("%1").arg(crc, 8, 16, QLatin1Char('0')); }

void collect(const QByteArray &data, const QString &name, int depth, QVector<Candidate> *out, QString *error) {
    if (looksLikeArchive(data)) {
        if (depth > 2) return;
        bool ok;
        const auto files = readArchive(data, &ok);
        if (!ok && files.isEmpty()) *error = QStringLiteral("The download is damaged or in a format that can't be opened.");
        for (const ArchiveFile &f : files) {
            if (f.name.startsWith("__MACOSX")) continue;
            collect(f.data, f.name, depth + 1, out, error);
        }
        return;
    }
    Candidate c;
    c.data.assign(data.begin(), data.end());
    const patch::Info info = patch::inspect(c.data);
    if (info.format == patch::Format::Unknown) return;
    if (!info.intact) { *error = QStringLiteral("The patch file is damaged. Download it again."); return; }
    c.name = name;
    c.format = QString::fromLatin1(patch::name(info.format));
    if (info.sourceCrc) c.sourceCrc = hex(*info.sourceCrc);
    *out << c;
}

bool saysNoHeader(const QString &n) {
    static const QRegularExpression re(QStringLiteral("(un|non?)[-_ ]?header|header[-_ ]?less|without[-_ ]header|[(\\[]nh[)\\]]"), QRegularExpression::CaseInsensitiveOption);
    return re.match(n).hasMatch();
}
bool saysHeader(const QString &n) {
    return (n.contains(QStringLiteral("header"), Qt::CaseInsensitive) || n.contains(QStringLiteral("(H)"))) && !saysNoHeader(n);
}

} // namespace

QVector<Candidate> findPatches(const QByteArray &download, const QString &name, QString *error) {
    QVector<Candidate> all;
    collect(download, name, 0, &all, error);
    return all;
}

PatchOutcome runPatch(const PatchJob &job) {
    PatchOutcome out;
    const auto fail = [&](const QString &why) { out.state = PatchOutcome::Failed; out.error = why; return out; };

    QString trouble;
    QVector<Candidate> all = findPatches(job.download, job.downloadName, &trouble);
    if (all.isEmpty()) return fail(trouble.isEmpty() ? QStringLiteral("There is no patch in this download.") : trouble);

    QVector<FoundRom> every = job.roms + job.others;
    for (Candidate &c : all) {
        if (c.sourceCrc.isEmpty()) continue;
        for (const FoundRom &r : every) c.matches |= r.crc == c.sourceCrc;
        c.mismatch = !c.matches;
    }

    int chosen = -1;
    if (!job.pick.isEmpty()) {
        for (int i = 0; i < all.size(); ++i) if (all[i].name == job.pick) chosen = i;
    } else if (all.size() == 1) {
        chosen = 0;
    } else {
        // Headered and unheadered copies of one patch make the same game.
        QVector<Candidate> kept;
        bool anyPlain = false;
        for (const Candidate &c : all) anyPlain |= saysNoHeader(c.name);
        for (const Candidate &c : all) if (!(anyPlain && saysHeader(c.name))) kept << c;
        // A patch for a ROM that isn't here can't be the one, if another fits.
        bool anyMatch = false;
        for (const Candidate &c : kept) anyMatch |= c.matches;
        if (anyMatch) kept.removeIf([](const Candidate &c) { return c.mismatch; });
        all = kept;
        if (all.size() == 1) chosen = 0;
    }
    if (chosen < 0) {
        out.state = PatchOutcome::Choose;
        // Suggest the least decorated name: extras tend to add words to it.
        int best = 0;
        for (int i = 1; i < all.size(); ++i) if (all[i].name.size() < all[best].name.size()) best = i;
        all[best].recommended = true;
        for (Candidate &c : all) c.data.clear();
        out.choices = all;
        return out;
    }

    const Candidate &c = all[chosen];
    out.patchName = c.name;
    out.format = c.format;
    rom::Header header = job.header;
    if (header == rom::Header::Auto && saysNoHeader(c.name)) header = rom::Header::No;
    if (header == rom::Header::Auto && saysHeader(c.name)) header = rom::Header::Yes;

    // A patch that names its ROM gets that one, whichever game it belongs to.
    QVector<FoundRom> tries;
    if (c.matches) { for (const FoundRom &r : every) if (r.crc == c.sourceCrc) { tries << r; break; } }
    else tries = job.roms;
    if (tries.isEmpty()) { out.neededCrc = c.sourceCrc; return fail(QStringLiteral("There is no ROM for this game yet.")); }

    QString why;
    for (const FoundRom &r : tries) {
        rom::Rom source;
        if (!RomLibrary::read(r, &source)) { why = QStringLiteral("%1 can't be read.").arg(r.path); continue; }
        rom::HeaderGuess guess;
        patch::Result result = rom::apply(c.data, source, header, &guess);
        if (!result.ok()) { if (why.isEmpty()) why = QString::fromStdString(result.error); continue; }
        out.state = PatchOutcome::Done;
        out.rom = std::move(result.data);
        out.verified = result.verified;
        out.headered = guess.headered;
        out.headerSure = guess.sure;
        out.romName = r.name;
        out.romCrc = r.crc;
        out.platform = source.platform;
        return out;
    }
    out.neededCrc = c.sourceCrc;
    return fail(why);
}
