#include "app.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimeZone>
#include <QtConcurrent>

#include "platform.h"

namespace {

QJsonDocument readJson(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()) : QJsonDocument();
}

bool writeFile(const QString &path, const char *data, qint64 size) {
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile f(path);
    f.setDirectWriteFallback(false);
    return f.open(QIODevice::WriteOnly) && f.write(data, size) == size && f.commit();
}

bool writeJson(const QString &path, const QJsonDocument &doc) {
    const QByteArray b = doc.toJson();
    return writeFile(path, b.constData(), b.size());
}

// A name that is legal on every file system, the FAT cards of handhelds included.
QString safeName(QString s) {
    static const QRegularExpression bad(QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1f]+"));
    s.replace(QStringLiteral(": "), QStringLiteral(" - ")).replace(bad, QStringLiteral("_"));
    s = s.simplified().left(120);
    while (s.endsWith('.') || s.endsWith(' ')) s.chop(1);
    while (s.startsWith('.')) s.remove(0, 1);
    return s.isEmpty() ? QStringLiteral("Untitled") : s;
}

QString local(const QUrl &u) { return platform::pathOf(u); }

const QHash<QString, QString> kPlatformNames{{"snes", "Super Nintendo"}, {"n64", "Nintendo 64"}, {"nes", "NES"}, {"gb", "Game Boy"},
                                             {"gba", "Game Boy Advance"}, {"genesis", "Genesis"}, {"other", "Other"}};

// Text from a site's API, without its markup.
QString plain(QString s) {
    static const QRegularExpression br(QStringLiteral("(?i)<br\\s*/?>\\s*|</p>|</li>")), tag(QStringLiteral("<[^>]+>")), gaps(QStringLiteral("\\s*\\n\\s*\\n\\s*"));
    s.replace(br, "\n").remove(tag).remove('\r').replace(gaps, "\n\n");
    for (const auto &[a, b] : {std::pair{"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&#039;", "'"}, {"&nbsp;", " "}, {"&amp;", "&"}}) s.replace(a, b);
    return s.trimmed().left(1500);
}

} // namespace

App::Paths App::defaultPaths() {
    using S = QStandardPaths;
    return {QStringLiteral(":/catalog.json.gz"), QStringLiteral(":/games.json"),
            S::writableLocation(S::AppConfigLocation), S::writableLocation(S::AppDataLocation), S::writableLocation(S::CacheLocation),
#ifdef Q_OS_ANDROID
            platform::storageRoot() + "/Download", platform::storageRoot()};
#else
            S::writableLocation(S::DownloadLocation), QDir::homePath()};
#endif
}

App::App(const Paths &paths, QObject *parent)
    : QObject(parent), m_paths(paths), m_roms(paths.data + "/roms.json"), m_fetcher(paths.cache, this), m_browse(&m_catalog, this) {
    m_config = readJson(m_paths.config + "/config.json").object();
    m_catalog.load(m_paths.catalog, m_paths.looks, m_paths.data + "/new-hacks.json");
    m_fetcher.setArchive(m_catalog.archive);
    loadCustomGames();
    for (const auto &v : readJson(m_paths.data + "/library.json").array()) m_library << v.toObject();
    m_browse.refresh();

    m_rescanSoon.setSingleShot(true);
    m_rescanSoon.setInterval(1200);
    connect(&m_rescanSoon, &QTimer::timeout, this, &App::rescan);
    connect(&m_romWatch, &QFileSystemWatcher::directoryChanged, &m_rescanSoon, qOverload<>(&QTimer::start));
    // A finished download is a file whose size holds still between two looks.
    m_downloadSettle.setSingleShot(true);
    m_downloadSettle.setInterval(900);
    connect(&m_downloadSettle, &QTimer::timeout, this, &App::lookInDownloads);
    connect(&m_downloadWatch, &QFileSystemWatcher::directoryChanged, &m_downloadSettle, qOverload<>(&QTimer::start));
    // Make the usual ROM folder, so there is somewhere to drop the first one
    // and something to watch. A folder the user chose is theirs to make.
    m_storage = platform::hasStorage();
    if (m_storage && !m_config.contains("romFolder")) QDir().mkpath(romFolder());
    rescan();
    if (auto *gui = qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        connect(gui, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) { if (s == Qt::ApplicationActive) cameBack(); });
}

bool App::phone() {
#ifdef Q_OS_ANDROID
    return true;
#else
    return false;
#endif
}

void App::askForStorage() { platform::askForStorage(); }

// Android stops an app the user has left, folder watching included. So look
// again on return: for the file permission, and for a finished download.
void App::cameBack() {
    if (!phone()) return;
    const bool storage = platform::hasStorage();
    if (storage != m_storage) {
        m_storage = storage;
        if (storage && !m_config.contains("romFolder")) QDir().mkpath(romFolder());
        emit storageChanged();
        rescan();
    }
    if (!m_waiting.isEmpty()) m_downloadSettle.start();
}

// A path for a picked file. Files from other apps don't have one on Android,
// so a ROM is copied next to the others and a patch to the cache.
QString App::bringIn(const QUrl &file, bool rom) {
    const QString path = local(file);
    if (!path.isEmpty()) return path;
    QFile in(file.toString());
    const QString name = safeName(QFileInfo(file.toString()).fileName());
    const QString to = (rom ? romFolder() : m_paths.cache + "/picked") + '/' + name;
    if (!in.open(QIODevice::ReadOnly) || in.size() > (256ll << 20)) return {};
    const QByteArray data = in.readAll();
    if (QFile::exists(to) && rom) {
        QFile have(to);
        if (have.open(QIODevice::ReadOnly) && have.readAll() == data) return to;
        emit said(QStringLiteral("Your ROM folder already has a different file called %1.").arg(name), true);
        return {};
    }
    return writeFile(to, data.constData(), data.size()) ? to : QString();
}

// ------------------------------------------------------------------ what is shown

QVariantMap App::brief(const Hack &h) const {
    const Game &g = m_catalog.games[h.game];
    return {{"id", h.id}, {"title", h.title}, {"author", h.author}, {"difficulty", h.difficulty}, {"kind", h.type}, {"rating", h.rating},
            {"downloads", h.downloads}, {"date", h.date}, {"gameId", g.id}, {"game", g.shortTitle}, {"from", g.from}, {"to", g.to},
            {"hasShot", !h.shots.isEmpty()}, {"web", !h.oneClick()}, {"best", h.best}};
}

QVariantMap App::hack(const QString &id) const {
    const Hack *h = m_catalog.hack(id);
    if (!h) return {};
    QVariantMap m = brief(*h);
    const Game &g = m_catalog.games[h->game];
    static const QHash<QString, QString> sources{{"smwc", "SMW Central"}, {"rhdc", "Romhacking.com"}, {"hylian", "Hylian Modding"},
                                                 {"metroid", "Metroid Construction"}, {"rhdn", "ROMhacking.net"}};
    QVariantList files;
    for (const Ref &r : h->files) files << QVariantMap{{"name", r.name}, {"web", r.web}, {"archived", r.isSlice()}};
    const bool archived = h->oneClick() && h->files.first().isSlice();
    m.insert({{"text", h->text}, {"tags", h->tags}, {"length", h->length}, {"warnings", h->warnings}, {"page", h->page}, {"votes", h->votes},
              {"version", archived && !h->archived.isEmpty() ? h->archived : h->version}, {"demo", h->demo}, {"files", files}, {"shots", h->shots.size()}, {"gameTitle", g.title},
              {"platform", kPlatformNames.value(g.platform)}, {"source", sources.value(h->id.section(':', 0, 0))}, {"archived", archived},
              {"romReady", !m_roms.romsFor(g.id).isEmpty()}});
    return m;
}

QVariantList App::games() const {
    QVariantList out;
    for (const Game &g : m_catalog.games) {
        const auto roms = m_roms.romsFor(g.id);
        int installed = 0;
        for (const auto &o : m_library) installed += o["gameId"].toString() == g.id;
        out << QVariantMap{{"id", g.id}, {"title", g.title}, {"short", g.shortTitle}, {"platform", g.platform}, {"platformName", kPlatformNames.value(g.platform)},
                           {"icon", g.icon}, {"from", g.from}, {"to", g.to}, {"count", g.count}, {"custom", g.custom}, {"ready", !roms.isEmpty()},
                           {"rom", roms.isEmpty() ? QString() : roms.first().name}, {"installed", installed}, {"featured", g.rank < 1000}};
    }
    return out;
}

QVariantList App::neededRoms(const QString &gameId) const {
    QVariantList out;
    if (const Game *g = m_catalog.game(gameId))
        for (const KnownRom &r : g->roms.mid(0, 4)) out << QVariantMap{{"name", r.name}, {"crc", r.crc.toUpper()}, {"size", QLocale().formattedDataSize(r.size)}};
    return out;
}

QVariantList App::roms() const {
    QVariantList out;
    for (const FoundRom &r : m_roms.all()) {
        const Game *g = m_catalog.game(r.gameId);
        out << QVariantMap{{"name", r.name}, {"path", r.path}, {"crc", r.crc.toUpper()}, {"known", r.exact}, {"game", g ? g->shortTitle : QString()},
                           {"platform", kPlatformNames.value(r.platform)}};
    }
    return out;
}

QVariantList App::library() const {
    QVariantList out;
    for (const QJsonObject &o : m_library) {
        QVariantMap m = o.toVariantMap();
        const Hack *h = m_catalog.hack(o["id"].toString());
        const Game *g = m_catalog.game(o["gameId"].toString());
        m["game"] = g ? g->shortTitle : o["gameId"].toString();
        m["from"] = g ? g->from : QStringLiteral("#666");
        m["to"] = g ? g->to : QStringLiteral("#333");
        m["icon"] = g ? g->icon : QString();
        m["hasShot"] = h && !h->shots.isEmpty();
        m["missing"] = !QFile::exists(o["path"].toString());
        // Only the hack's own page changing counts, so archived copies stay put.
        m["update"] = h && h->oneClick() && h->files.first().key() != o["file"].toString() && !o["file"].toString().isEmpty() && o["fileIndex"].toInt() == 0;
        out << m;
    }
    return out;
}

QVariantMap App::installed() const {
    QVariantMap m;
    for (const QJsonObject &o : m_library) m.insert(o["id"].toString(), true);
    return m;
}

QVariantList App::shelf(const QString &kind, const QString &gameId, int count) const {
    QVector<int> rows;
    const int game = m_catalog.gameIndex(gameId);
    for (int i = 0; i < m_catalog.hacks.size(); ++i) {
        const Hack &h = m_catalog.hacks[i];
        if (!gameId.isEmpty() && h.game != game) continue;
        if (h.shots.isEmpty() || !h.oneClick() || (kind != "new" && h.demo)) continue;
        if (kind == "best" && !h.best) continue;
        rows << i;
    }
    sortHacks(m_catalog, &rows, kind == "best" ? QStringLiteral("new") : kind);
    QVariantList out;
    for (int i : rows.mid(0, count)) out << brief(m_catalog.hacks[i]);
    return out;
}

// ------------------------------------------------------------------ installing

void App::job(const QString &id, const QString &phase, double progress, const QString &text, const QVariantMap &extra) {
    QVariantMap m{{"phase", phase}, {"progress", progress}, {"text", text}};
    m.insert(extra);
    m_jobs[id] = m;
    emit jobsChanged();
}

void App::endJob(const QString &id) { m_jobs.remove(id); emit jobsChanged(); }

void App::dismiss(const QString &id) {
    if (m_waiting == id) stopWaiting();
    const QString phase = m_jobs.value(id).toMap()["phase"].toString();
    if (phase == "failed" || phase == "choose" || phase == "norom" || phase == "browser") endJob(id);
}

void App::failed(const QString &id, const QString &why, const QVariantMap &extra) {
    job(id, QStringLiteral("failed"), -1, why, extra);
    emit finished(id, false);
}

void App::install(const QString &id, int file, const QString &patch, const QString &header) {
    const Hack *h = m_catalog.hack(id);
    const QString phase = m_jobs.value(id).toMap()["phase"].toString();
    if (phase == "download" || phase == "patch") return;
    if (!m_storage) { platform::askForStorage(); return; }
    if (!h) {
        // Installed from a file earlier: the patch itself was kept.
        const int at = indexOfInstalled(id);
        if (at < 0) return;
        const QString kept = m_paths.data + "/patches/" + id.section(':', 1);
        QFile f(kept);
        if (!f.open(QIODevice::ReadOnly)) return failed(id, QStringLiteral("The patch file is gone. Add it again."));
        return downloaded({id, 0, patch, header}, f.readAll(), m_library[at]["patchFile"].toString());
    }
    const Game &g = m_catalog.games[h->game];
    // Ask for the ROM before the download, so a click never costs the site
    // anything it can't lead to a game.
    if (m_roms.romsFor(g.id).isEmpty() && (h->base.isEmpty() || !m_roms.byCrc(h->base))) {
        job(id, QStringLiteral("norom"), -1, QStringLiteral("Add your %1 ROM first.").arg(g.shortTitle));
        emit finished(id, false);
        return;
    }
    if (file < 0 || file >= h->files.size()) return;
    const Ref ref = h->files[file];
    const Request r{id, file, patch, header};
    // A page to visit rather than a file to fetch.
    if (ref.web && !ref.url.contains("download.php") && m_fetcher.cached(ref, Fetcher::File).isEmpty())
        return waitForBrowser(r, QStringLiteral("This one is downloaded from its own page."));
    job(id, QStringLiteral("download"), 0);
    m_fetcher.get(ref, Fetcher::File, [this, r, ref](const Fetcher::Reply &reply) {
        if (reply.error == Fetcher::NeedsBrowser) waitForBrowser(r, reply.message);
        else if (reply.error) failed(r.id, reply.message);
        else downloaded(r, reply.data, ref.name);
    }, [this, id](double p) { job(id, QStringLiteral("download"), p); });
}

void App::downloaded(const Request &r, const QByteArray &data, const QString &name) {
    job(r.id, QStringLiteral("patch"));
    const Hack *h = m_catalog.hack(r.id);
    const int at = indexOfInstalled(r.id);
    const QString gameId = h ? m_catalog.games[h->game].id : at >= 0 ? m_library[at]["gameId"].toString() : m_local.value(r.id)["gameId"].toString();
    PatchJob p;
    p.download = data;
    p.downloadName = name;
    p.pick = r.patch;
    p.roms = m_roms.romsFor(gameId, h ? h->base : QString());
    p.others = m_roms.all();
    const QString header = r.header == "auto" && h ? h->header : r.header;
    p.header = header == "yes" ? rom::Header::Yes : header == "no" ? rom::Header::No : rom::Header::Auto;
    QtConcurrent::run([p] { return runPatch(p); }).then(this, [this, r](const PatchOutcome &o) {
        if (o.state == PatchOutcome::Done) return save(r, o);
        if (o.state == PatchOutcome::Choose) {
            QVariantList list;
            for (const Candidate &c : o.choices)
                list << QVariantMap{{"name", c.name}, {"label", QFileInfo(c.name).completeBaseName()}, {"format", c.format}, {"mismatch", c.mismatch}, {"recommended", c.recommended}};
            job(r.id, QStringLiteral("choose"), -1, {}, {{"choices", list}, {"file", r.file}});
            return;
        }
        QString why = o.error;
        if (!o.neededCrc.isEmpty()) {
            const auto [game, name] = m_catalog.identify(o.neededCrc);
            why = name.isEmpty() ? QStringLiteral("This patch needs a different ROM, with CRC32 %1.").arg(o.neededCrc.toUpper())
                                 : QStringLiteral("This patch needs the ROM “%1”.").arg(name);
        }
        failed(r.id, why);
    });
}

void App::save(const Request &r, const PatchOutcome &o) {
    const Hack *h = m_catalog.hack(r.id);
    const QJsonObject lo = m_local.value(r.id);
    const int at = indexOfInstalled(r.id);
    const QJsonObject old = at >= 0 ? m_library[at] : QJsonObject();
    const QString title = h ? h->title : lo.isEmpty() ? old["title"].toString() : lo["title"].toString();
    const QString gameId = h ? m_catalog.games[h->game].id : lo.isEmpty() ? old["gameId"].toString() : lo["gameId"].toString();
    const Game *g = m_catalog.game(gameId);

    // romhacking.com says what the finished game must be, down to the last bit.
    bool verified = o.verified;
    if (h && r.file < h->files.size() && !h->files[r.file].sha1.isEmpty()) {
        const QByteArrayView view(reinterpret_cast<const char *>(o.rom.data()), qsizetype(o.rom.size()));
        const bool same = QCryptographicHash::hash(view, QCryptographicHash::Sha1).toHex() == h->files[r.file].sha1.toLatin1();
        verified |= same;
        if (!same && !o.verified) return failed(r.id, QStringLiteral("The finished game does not match what the site says it should be, so it was not saved."));
    }

    const QString folder = gameFolder() + '/' + safeName(kPlatformNames.value(g ? g->platform : QStringLiteral("other"))) + '/' + safeName(g ? g->title : QStringLiteral("Other"));
    const QString extension = '.' + QString::fromLatin1(rom::extension(o.platform));
    QString path = old["path"].toString();
    if (path.isEmpty() || !path.startsWith(gameFolder() + '/')) {
        path = folder + '/' + safeName(title) + extension;
        // Two hacks can share a name; neither may overwrite the other.
        for (int n = 2; QFile::exists(path); ++n)
            path = folder + '/' + safeName(n == 2 && h && !h->author.isEmpty() ? title + " (" + h->author + ')' : title + QStringLiteral(" (%1)").arg(n)) + extension;
    }
    if (!writeFile(path, reinterpret_cast<const char *>(o.rom.data()), qint64(o.rom.size())))
        return failed(r.id, QStringLiteral("Could not write to %1.").arg(folder));

    QJsonObject e{{"id", r.id}, {"title", title}, {"gameId", gameId}, {"author", h ? h->author : QString()}, {"path", path}, {"version", h ? h->version : QString()},
                  {"file", h ? h->files[r.file].key() : QString()}, {"fileIndex", r.file}, {"patchFile", lo["patchFile"].toString(old["patchFile"].toString())},
                  {"patch", QFileInfo(o.patchName).fileName()}, {"format", o.format}, {"rom", o.romName}, {"verified", verified},
                  {"headered", o.headered}, {"headerSure", o.headerSure || verified}, {"size", qint64(o.rom.size())},
                  {"added", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}, {"played", old["played"].toString()}, {"plays", old["plays"].toInt()}};
    if (at >= 0) m_library.removeAt(at);
    m_library.prepend(e);
    m_local.remove(r.id);
    saveLibrary();
    endJob(r.id);
    emit libraryChanged();
    emit gamesChanged();
    // Keep a picture for the library even if the cache was never filled.
    if (h && !h->shots.isEmpty() && pictures() != "none") m_fetcher.get(h->shots.first(), Fetcher::Image, [](const auto &) {});
    emit said(QStringLiteral("%1 is ready to play.").arg(title), false);
    emit finished(r.id, true);
}

QString App::gameForPatch(const QUrl &file) const {
    QFile f(local(file));
    if (!f.open(QIODevice::ReadOnly)) return {};
    QString error;
    for (const Candidate &c : findPatches(f.readAll(), QFileInfo(f).fileName(), &error)) {
        if (c.sourceCrc.isEmpty()) continue;
        if (const FoundRom *r = m_roms.byCrc(c.sourceCrc); r && !r->gameId.isEmpty()) return r->gameId;
        const QString game = m_catalog.identify(c.sourceCrc).first;
        if (!game.isEmpty()) return game;
    }
    return {};
}

void App::installFile(const QUrl &file, const QString &gameId) {
    QFile f(bringIn(file, false));
    const QFileInfo info(f);
    if (!f.open(QIODevice::ReadOnly) || f.size() > (200ll << 20)) { emit said(QStringLiteral("%1 can't be opened.").arg(info.fileName()), true); return; }
    const QByteArray data = f.readAll();
    const QString hash = QString::fromLatin1(QCryptographicHash::hash(data + gameId.toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
    const QString id = "local:" + hash;
    QString title = info.completeBaseName();
    title.replace('_', ' ');
    m_local.insert(id, QJsonObject{{"title", title}, {"gameId", gameId}, {"patchFile", info.fileName()}});
    // Keep the patch, so the game can be made again with other options.
    writeFile(m_paths.data + "/patches/" + hash, data.constData(), data.size());
    if (m_roms.romsFor(gameId).isEmpty()) {
        const Game *g = m_catalog.game(gameId);
        emit said(QStringLiteral("Add your %1 ROM first.").arg(g ? g->shortTitle : gameId), true);
        return;
    }
    downloaded({id, 0, {}, QStringLiteral("auto")}, data, info.fileName());
}

// ------------------------------------------------------------------ downloads made in the browser

void App::waitForBrowser(const Request &r, const QString &message) {
    const Hack *h = m_catalog.hack(r.id);
    QString page = h ? h->page : QString();
    if (h && !h->files[r.file].url.contains("download.php")) page = h->files[r.file].url;
    m_waiting = r.id;
    m_waitingRequest = r;
    m_downloadsBefore.clear();
    m_downloadSizes.clear();
    for (const QFileInfo &f : QDir(m_paths.downloads).entryInfoList(QDir::Files)) m_downloadsBefore.insert(f.filePath(), f.lastModified().toMSecsSinceEpoch());
    if (QDir(m_paths.downloads).exists()) m_downloadWatch.addPath(m_paths.downloads);
    job(r.id, QStringLiteral("browser"), -1, message, {{"page", page}, {"folder", m_paths.downloads}});
    emit waitingChanged();
}

void App::stopWaiting() {
    if (m_waiting.isEmpty()) return;
    const QString id = m_waiting;
    m_waiting.clear();
    if (!m_downloadWatch.directories().isEmpty()) m_downloadWatch.removePaths(m_downloadWatch.directories());
    if (m_jobs.value(id).toMap()["phase"] == "browser") endJob(id);
    emit waitingChanged();
}

void App::lookInDownloads() {
    if (m_waiting.isEmpty()) return;
    static const QStringList kinds{"zip", "7z", "rar", "ips", "bps", "ups", "xdelta", "vcdiff", "aps", "ppf"};
    bool settling = false;
    for (const QFileInfo &f : QDir(m_paths.downloads).entryInfoList(QDir::Files, QDir::Time)) {
        if (m_downloadsBefore.value(f.filePath(), -1) == f.lastModified().toMSecsSinceEpoch()) continue;
        if (!kinds.contains(f.suffix().toLower()) || !f.size()) continue;
        if (m_downloadSizes.value(f.filePath(), -1) != f.size()) { m_downloadSizes[f.filePath()] = f.size(); settling = true; continue; }
        QFile file(f.filePath());
        if (!file.open(QIODevice::ReadOnly)) continue;
        const QByteArray data = file.readAll();
        QString error;
        // Something else the user happened to download is none of our business.
        if (findPatches(data, f.fileName(), &error).isEmpty()) { m_downloadsBefore[f.filePath()] = f.lastModified().toMSecsSinceEpoch(); continue; }
        const Request r = m_waitingRequest;
        stopWaiting();
        downloaded(r, data, f.fileName());
        return;
    }
    if (settling) m_downloadSettle.start();
}

// ------------------------------------------------------------------ the library

int App::indexOfInstalled(const QString &id) const {
    for (int i = 0; i < m_library.size(); ++i) if (m_library[i]["id"].toString() == id) return i;
    return -1;
}

void App::saveLibrary() {
    QJsonArray a;
    for (const auto &o : m_library) a << o;
    if (!writeJson(m_paths.data + "/library.json", QJsonDocument(a))) emit said(QStringLiteral("The library could not be saved."), true);
}

QString App::findEmulator(const QString &platform) const {
    const QString own = m_config["emulators"].toObject()[platform].toString();
    if (!own.isEmpty()) return own;
    static const QHash<QString, QStringList> usual{
        {"snes", {"snes9x-gtk", "snes9x", "bsnes", "mesen", "ares"}}, {"n64", {"RMG", "simple64-gui", "ares", "mupen64plus"}},
        {"nes", {"mesen", "fceux", "nestopia", "ares"}}, {"gb", {"sameboy", "mgba-qt", "mesen", "ares"}}, {"gba", {"mgba-qt", "mgba", "ares"}}, {"genesis", {"blastem", "ares"}}};
    for (const QString &name : usual.value(platform)) {
        const QString path = QStandardPaths::findExecutable(name);
        if (!path.isEmpty()) return path;
    }
    // RetroArch needs to be told which core, so look for one that is installed.
    const QString retroarch = QStandardPaths::findExecutable(QStringLiteral("retroarch"));
    static const QHash<QString, QStringList> cores{{"snes", {"snes9x", "bsnes", "bsnes_hd_beta", "mesen-s"}}, {"n64", {"mupen64plus_next", "parallel_n64"}},
        {"nes", {"mesen", "fceumm", "nestopia"}}, {"gb", {"gambatte", "sameboy", "mgba"}}, {"gba", {"mgba", "vba_next"}}, {"genesis", {"genesis_plus_gx", "picodrive"}}};
    if (!retroarch.isEmpty())
        for (const QString &core : cores.value(platform))
            for (const QString &dir : {m_paths.home + "/.config/retroarch/cores", QStringLiteral("/usr/lib/libretro")})
                if (const QString so = dir + '/' + core + "_libretro.so"; QFile::exists(so)) return retroarch + " -L \"" + so + "\" %1";
    return {};
}

void App::play(const QString &id) {
    const int at = indexOfInstalled(id);
    if (at < 0) return;
    QJsonObject &o = m_library[at];
    const QString path = o["path"].toString();
    if (!QFile::exists(path)) { emit said(QStringLiteral("The game file is gone. Install it again."), true); return; }
    const Game *g = m_catalog.game(o["gameId"].toString());
    if (!phone()) {
        const QString command = findEmulator(g ? g->platform : QString());
        if (command.isEmpty()) {
            emit said(QStringLiteral("No %1 emulator found. Choose one in Settings.").arg(kPlatformNames.value(g ? g->platform : QStringLiteral("other"))), true);
            return;
        }
        QStringList parts = QProcess::splitCommand(command);
        const QString program = parts.takeFirst();
        if (!parts.contains(QStringLiteral("%1"))) parts << QStringLiteral("%1");
        for (QString &p : parts) if (p == "%1") p = path;
        if (!QProcess::startDetached(program, parts, QFileInfo(path).path())) { emit said(QStringLiteral("%1 did not start. Check Settings.").arg(program), true); return; }
    } else if (const QString problem = platform::openInEmulator(path, g ? g->platform : QString()); !problem.isEmpty()) {
        emit said(problem, true);
        return;
    }
    o["played"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    o["plays"] = o["plays"].toInt() + 1;
    m_library.move(at, 0);
    saveLibrary();
    emit libraryChanged();
}

void App::showInFolder(const QString &id) {
    if (const int at = indexOfInstalled(id); at >= 0) openFolder(QFileInfo(m_library[at]["path"].toString()).path());
}

void App::uninstall(const QString &id) {
    const int at = indexOfInstalled(id);
    if (at < 0) return;
    const QString path = m_library[at]["path"].toString(), title = m_library[at]["title"].toString();
    // To the trash, or gone where there is none. Emulators' saves stay put.
    if (QFile::exists(path) && !(phone() ? QFile::remove(path) : QFile::moveToTrash(path))) { emit said(QStringLiteral("%1 could not be removed.").arg(path), true); return; }
    m_library.removeAt(at);
    saveLibrary();
    emit libraryChanged();
    emit gamesChanged();
    emit said((phone() ? QStringLiteral("%1 was deleted.") : QStringLiteral("%1 was moved to the trash.")).arg(title), false);
}

// ------------------------------------------------------------------ settings, ROMs and custom games

void App::saveConfig() {
    if (!writeJson(m_paths.config + "/config.json", QJsonDocument(m_config))) emit said(QStringLiteral("Settings could not be saved."), true);
    emit settingsChanged();
}

void App::setPictures(const QString &mode) { m_config["pictures"] = mode; saveConfig(); }
void App::setRomFolder(const QUrl &folder) { m_config["romFolder"] = local(folder); saveConfig(); rescan(); }
void App::setGameFolder(const QUrl &folder) { m_config["gameFolder"] = local(folder); saveConfig(); }

void App::setEmulator(const QString &platform, const QString &command) {
    QJsonObject e = m_config["emulators"].toObject();
    if (command.trimmed().isEmpty()) e.remove(platform); else e[platform] = command.trimmed();
    m_config["emulators"] = e;
    saveConfig();
}

void App::rescan() {
    if (m_scanning) { m_scanAgain = true; return; }
    m_scanning = true;
    emit scanningChanged();
    QtConcurrent::run(&RomLibrary::scan, romFolder(), gameFolder(), m_paths.data + "/roms.json").then(this, [this](const QVector<FoundRom> &found) {
        m_roms.setFound(found, m_catalog);
        const QJsonObject picked = m_config["roms"].toObject();
        for (auto it = picked.begin(); it != picked.end(); ++it) {
            FoundRom r;
            if (!RomLibrary::inspect(it.value().toString(), &r)) continue;
            const auto [game, name] = m_catalog.identify(r.crc);
            r.gameId = it.key();
            r.name = name.isEmpty() ? QFileInfo(r.path).completeBaseName() : name;
            r.exact = !game.isEmpty();
            // The file extension can be anything for a ROM picked by hand.
            if (const Game *g = m_catalog.game(it.key()); g && r.platform == "other") r.platform = g->platform;
            m_roms.assign(it.key(), r);
        }
        m_scanning = false;
        watchRoms();
        emit scanningChanged();
        emit gamesChanged();
        if (m_scanAgain) { m_scanAgain = false; rescan(); }
    });
}

void App::watchRoms() {
    if (!m_romWatch.directories().isEmpty()) m_romWatch.removePaths(m_romWatch.directories());
    if (QDir(romFolder()).exists()) m_romWatch.addPath(romFolder());
}

QVariantMap App::describeRom(const QUrl &file) const {
    FoundRom r;
    if (!RomLibrary::inspect(const_cast<App *>(this)->bringIn(file, true), &r)) return {};
    const auto [game, name] = m_catalog.identify(r.crc);
    const Game *g = m_catalog.game(game);
    return {{"crc", r.crc.toUpper()}, {"platform", r.platform}, {"name", name}, {"title", g ? g->title : QFileInfo(r.path).completeBaseName()}, {"gameId", game}};
}

void App::assignRom(const QString &gameId, const QUrl &file) {
    const Game *g = m_catalog.game(gameId);
    FoundRom r;
    if (!g || !RomLibrary::inspect(bringIn(file, true), &r)) { emit said(QStringLiteral("That file is not a ROM."), true); return; }
    const auto [game, name] = m_catalog.identify(r.crc);
    QJsonObject roms = m_config["roms"].toObject();
    roms[gameId] = r.path;
    m_config["roms"] = roms;
    saveConfig();
    rescan();
    if (game != gameId) emit said(QStringLiteral("Saved. This is not a dump Cartwright knows, so some patches may refuse it."), false);
    else emit said(QStringLiteral("%1 is ready.").arg(g->shortTitle), false);
}

void App::loadCustomGames() {
    for (const auto &v : m_config["games"].toArray()) {
        const QJsonObject o = v.toObject();
        Game g;
        g.id = o["id"].toString();
        g.title = g.shortTitle = o["title"].toString();
        g.platform = o["platform"].toString();
        g.from = o["from"].toString();
        g.to = o["to"].toString();
        g.custom = true;
        g.rank = 900;
        m_catalog.addGame(g);
    }
    m_catalog.sortGames();
}

QString App::addGame(const QString &title, const QString &platform, const QUrl &rom, const QString &from, const QString &to) {
    const QString name = title.simplified();
    FoundRom r;
    if (name.isEmpty() || !RomLibrary::inspect(bringIn(rom, true), &r)) { emit said(QStringLiteral("A game needs a name and a ROM."), true); return {}; }
    static const QRegularExpression junk(QStringLiteral("[^a-z0-9]+"));
    QString id = "custom-" + QString(name).toLower().replace(junk, "-");
    for (int n = 2; m_catalog.game(id); ++n) id = "custom-" + QString(name).toLower().replace(junk, "-") + QString::number(n);
    QJsonArray games = m_config["games"].toArray();
    games << QJsonObject{{"id", id}, {"title", name}, {"platform", platform}, {"from", from}, {"to", to}};
    m_config["games"] = games;
    QJsonObject roms = m_config["roms"].toObject();
    roms[id] = r.path;
    m_config["roms"] = roms;
    saveConfig();
    Game g;
    g.id = id; g.title = g.shortTitle = name; g.platform = platform; g.from = from; g.to = to; g.custom = true; g.rank = 900;
    m_catalog.addGame(g);
    m_catalog.sortGames();
    m_browse.refresh();
    rescan();
    emit gamesChanged();
    return id;
}

void App::removeGame(const QString &id) {
    const Game *g = m_catalog.game(id);
    if (!g || !g->custom) return;
    for (const auto &o : m_library)
        if (o["gameId"].toString() == id) { emit said(QStringLiteral("Remove its installed hacks first."), true); return; }
    QJsonArray games;
    for (const auto &v : m_config["games"].toArray()) if (v.toObject()["id"].toString() != id) games << v;
    m_config["games"] = games;
    QJsonObject roms = m_config["roms"].toObject();
    roms.remove(id);
    m_config["roms"] = roms;
    m_roms.assign(id, {});
    m_catalog.removeGame(id);
    m_browse.refresh();
    saveConfig();
    emit gamesChanged();
}

void App::openFolder(const QString &path) { QDir().mkpath(path); QDesktopServices::openUrl(QUrl::fromLocalFile(path)); }
void App::openPage(const QString &url) { if (url.startsWith("https://")) QDesktopServices::openUrl(QUrl(url)); }
QString App::cacheSize() const { return QLocale().formattedDataSize(m_fetcher.cacheSize()); }
void App::clearPictures() { m_fetcher.clearImages(); emit settingsChanged(); }

// ------------------------------------------------------------------ new hacks

// One page of each site's newest hacks, and another only while everything on
// it is news. A weekly check costs each site one request.
void App::checkForNew() {
    if (m_checking) return;
    const QDateTime last = QDateTime::fromString(lastCheck(), Qt::ISODate);
    if (last.isValid() && last.secsTo(QDateTime::currentDateTimeUtc()) < 3600) {
        emit said(QStringLiteral("Already checked within the hour."), false);
        return;
    }
    m_checking = true;
    emit checkingChanged();
    m_newHacks = readJson(m_paths.data + "/new-hacks.json").object()["hacks"].toArray();
    checkPage(QStringLiteral("smwc"), QStringLiteral("https://www.smwcentral.net/ajax.php?a=getsectionlist&s=smwhacks&n=1"), 1);
}

void App::checkPage(const QString &source, const QString &url, int page) {
    Ref ref;
    ref.url = url;
    m_fetcher.get(ref, Fetcher::Page, [this, source, page](const Fetcher::Reply &reply) {
        if (reply.error) return endCheck(reply.message);
        const QJsonObject root = QJsonDocument::fromJson(reply.data).object();
        const QJsonArray list = root[source == "smwc" ? "data" : "results"].toArray();
        int fresh = 0;
        for (const auto &v : list) {
            const QJsonObject h = v.toObject();
            QJsonObject o;
            QJsonArray shots, files, tags;
            QStringList authors;
            if (source == "smwc") {
                const QJsonObject f = h["fields"].toObject();
                for (const auto &a : h["authors"].toArray()) authors << a.toObject()["name"].toString();
                const QString id = QString::number(h["id"].toInteger()), file = h["download_url"].toString();
                files << QJsonObject{{"n", QUrl::fromPercentEncoding(file.section('/', -1).toUtf8())}, {"u", file}};
                shots = h["images"].toArray();
                tags = h["tags"].toArray();
                o = {{"g", "snes-super-mario-world"}, {"id", QString("smwc:" + id)}, {"t", h["name"]}, {"x", plain(f["description"].toString())},
                     {"d", QDateTime::fromSecsSinceEpoch(h["time"].toInteger(), QTimeZone::UTC).toString("yyyy-MM-dd")}, {"f", f["difficulty"]}, {"y", f["type"]},
                     {"n", QString(f["length"].toString().replace("(s)", "s"))}, {"r", h["rating"].toDouble()}, {"v", h["rating_count"]}, {"c", h["downloads"]}, {"e", f["version"]},
                     {"demo", f["demo"].toString() == "Yes"}, {"best", f["hof"].toString() == "Yes"}, {"w", f["warnings"]},
                     {"u", QString("https://www.smwcentral.net/?p=section&a=details&id=" + id)}};
            } else {
                const QString base = QStringLiteral("https://api.romhacking.com");
                const QJsonObject rom = h["baseRom"].toObject();
                if (h["mature"].toBool() || rom["gameCode"].toString() != "SM") continue;
                for (const auto &a : h["authors"].toArray()) authors << a.toObject()["username"].toString();
                for (const auto &x : h["versions"].toArray()) {
                    const QJsonObject d = x.toObject()["download"].toObject();
                    if (x.toObject()["approved"].toBool() && !d["secured"].toBool() && files.size() < 6)
                        files.prepend(QJsonObject{{"n", d["fileName"]}, {"u", QString(base + d["directHref"].toString())}, {"s", x.toObject()["patchedSha1"]}});
                }
                for (const auto &s : h["screenshots"].toArray()) shots << QString(base + s.toObject()["directHref"].toString());
                tags = h["tags"].toArray();
                if (files.isEmpty()) continue;
                const double level = h["difficulty"].toDouble();
                static const QStringList words{"Newcomer", "Casual", "Intermediate", "Advanced", "Expert", "Master"};
                o = {{"g", "n64-super-mario-64"}, {"id", QString("rhdc:" + h["hackId"].toString())}, {"t", h["title"]}, {"x", plain(h["description"].toString())},
                     {"d", h["uploadedDate"].toString().left(10)}, {"y", h["category"]}, {"n", h["stars"].toInt() ? QString::number(h["stars"].toInt()) + " stars" : QString()},
                     {"r", h["rating"].toDouble() / 2}, {"c", h["numDownloads"]}, {"f", level > 0 ? words[qMin(5, int(level / 10 * 6))] : QString()},
                     {"b", QStringLiteral("%1").arg(quint32(rom["crc32"].toInteger()), 8, 16, QLatin1Char('0'))}, {"u", QString("https://romhacking.com/hack/" + h["urlTitle"].toString())}};
            }
            o["a"] = authors.join(", ");
            o["i"] = shots;
            o["p"] = files;
            o["k"] = tags;
            if (m_catalog.hack(o["id"].toString())) continue;
            ++fresh;
            m_catalog.addHack(o["g"].toString(), o);
            m_newHacks << o;
        }
        const bool more = fresh == list.size() && fresh > 0 && page < 5;
        if (source == "smwc" && more)
            return checkPage(source, QStringLiteral("https://www.smwcentral.net/ajax.php?a=getsectionlist&s=smwhacks&n=%1").arg(page + 1), page + 1);
        if (source == "rhdc" && more && !root["next"].toString().isEmpty())
            return checkPage(source, "https://api.romhacking.com" + root["next"].toString(), page + 1);
        if (source == "smwc")
            return checkPage(QStringLiteral("rhdc"), QStringLiteral("https://api.romhacking.com/v4/hacks?sortBy=uploaded&sortOrder=desc&pageSize=30"), 1);
        endCheck({});
    });
}

void App::endCheck(const QString &problem) {
    const int before = int(readJson(m_paths.data + "/new-hacks.json").object()["hacks"].toArray().size());
    const int added = int(m_newHacks.size()) - before;
    writeJson(m_paths.data + "/new-hacks.json", QJsonDocument(QJsonObject{{"hacks", m_newHacks}}));
    m_checking = false;
    if (problem.isEmpty()) {
        m_config["lastCheck"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        saveConfig();
    }
    m_browse.refresh();
    emit checkingChanged();
    emit gamesChanged();
    emit said(!problem.isEmpty() ? problem : added ? QStringLiteral("%1 new hacks.").arg(added) : QStringLiteral("Nothing new since last time."), !problem.isEmpty());
}
