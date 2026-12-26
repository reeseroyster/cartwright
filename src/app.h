// What the window talks to: the catalog, the user's ROMs, installs in progress
// and the library of finished games.
#pragma once
#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include "catalog.h"
#include "fetcher.h"
#include "hackmodel.h"
#include "patcher.h"
#include "romlibrary.h"

class App : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool ready READ ready NOTIFY gamesChanged)
    Q_PROPERTY(QVariantList games READ games NOTIFY gamesChanged)
    Q_PROPERTY(QVariantList library READ library NOTIFY libraryChanged)
    Q_PROPERTY(QVariantMap jobs READ jobs NOTIFY jobsChanged)
    Q_PROPERTY(QVariantMap installed READ installed NOTIFY libraryChanged)
    Q_PROPERTY(QVariantList roms READ roms NOTIFY gamesChanged)
    Q_PROPERTY(QString romFolder READ romFolder NOTIFY settingsChanged)
    Q_PROPERTY(QString gameFolder READ gameFolder NOTIFY settingsChanged)
    Q_PROPERTY(QString pictures READ pictures WRITE setPictures NOTIFY settingsChanged)
    Q_PROPERTY(QVariantMap emulators READ emulators NOTIFY settingsChanged)
    Q_PROPERTY(QString catalogDate READ catalogDate NOTIFY gamesChanged)
    Q_PROPERTY(int hackCount READ hackCount NOTIFY gamesChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(bool checking READ checking NOTIFY checkingChanged)
    Q_PROPERTY(QString lastCheck READ lastCheck NOTIFY checkingChanged)
    Q_PROPERTY(QString waitingFor READ waitingFor NOTIFY waitingChanged)
    Q_PROPERTY(HackModel *browse READ browse CONSTANT)
    Q_PROPERTY(bool storageReady READ storageReady NOTIFY storageChanged)
    Q_PROPERTY(bool phone READ phone CONSTANT)
public:
    struct Paths { QString catalog, looks, config, data, cache, downloads, home; };
    static Paths defaultPaths();
    explicit App(const Paths &paths, QObject *parent = nullptr);

    bool ready() const { return !m_catalog.hacks.isEmpty(); }
    QVariantList games() const;
    QVariantList library() const;
    QVariantMap jobs() const { return m_jobs; }
    QVariantMap installed() const;
    QVariantList roms() const;
    QString romFolder() const { return m_config["romFolder"].toString(m_paths.home + "/Games/ROMs"); }
    QString gameFolder() const { return m_config["gameFolder"].toString(m_paths.home + "/Games/Cartwright"); }
    QString pictures() const { return m_config["pictures"].toString(QStringLiteral("all")); }
    void setPictures(const QString &mode);
    QVariantMap emulators() const { return m_config["emulators"].toObject().toVariantMap(); }
    QString catalogDate() const { return m_catalog.generated; }
    int hackCount() const { return int(m_catalog.hacks.size()); }
    bool scanning() const { return m_scanning; }
    bool checking() const { return m_checking; }
    QString lastCheck() const { return m_config["lastCheck"].toString(); }
    QString waitingFor() const { return m_waiting; }
    HackModel *browse() { return &m_browse; }
    bool storageReady() const { return m_storage; }
    static bool phone();

    Q_INVOKABLE QVariantMap hack(const QString &id) const;
    Q_INVOKABLE QVariantList shelf(const QString &kind, const QString &gameId, int count) const;
    Q_INVOKABLE QVariantList neededRoms(const QString &gameId) const;

    // Everything from one click to a finished game. `file` picks an older
    // version, `patch` one of several patches, `header` is auto, no or yes.
    Q_INVOKABLE void install(const QString &id, int file = 0, const QString &patch = {}, const QString &header = QStringLiteral("auto"));
    Q_INVOKABLE void dismiss(const QString &id);
    Q_INVOKABLE void installFile(const QUrl &file, const QString &gameId);
    // The game a patch file belongs to, when the patch says which ROM it needs.
    Q_INVOKABLE QString gameForPatch(const QUrl &file) const;
    Q_INVOKABLE void stopWaiting();

    Q_INVOKABLE void play(const QString &id);
    Q_INVOKABLE void showInFolder(const QString &id);
    Q_INVOKABLE void uninstall(const QString &id);

    Q_INVOKABLE void setRomFolder(const QUrl &folder);
    Q_INVOKABLE void setGameFolder(const QUrl &folder);
    Q_INVOKABLE void setEmulator(const QString &platform, const QString &command);
    Q_INVOKABLE void assignRom(const QString &gameId, const QUrl &file);
    Q_INVOKABLE QString addGame(const QString &title, const QString &platform, const QUrl &rom, const QString &from, const QString &to);
    Q_INVOKABLE void removeGame(const QString &id);
    Q_INVOKABLE QVariantMap describeRom(const QUrl &file) const;
    Q_INVOKABLE void openFolder(const QString &path);
    Q_INVOKABLE void openPage(const QString &url);
    Q_INVOKABLE QString cacheSize() const;
    Q_INVOKABLE void clearPictures();

    Q_INVOKABLE void rescan();
    Q_INVOKABLE void askForStorage();
    Q_INVOKABLE void checkForNew();

    const Catalog &catalog() const { return m_catalog; }
    Fetcher &fetcher() { return m_fetcher; }

signals:
    void gamesChanged();
    void libraryChanged();
    void jobsChanged();
    void settingsChanged();
    void scanningChanged();
    void checkingChanged();
    void waitingChanged();
    void storageChanged();
    void said(const QString &message, bool problem);
    void finished(const QString &id, bool ok);

private:
    struct Request { QString id; int file = 0; QString patch, header; };
    void job(const QString &id, const QString &phase, double progress = -1, const QString &text = {}, const QVariantMap &extra = {});
    void endJob(const QString &id);
    void downloaded(const Request &r, const QByteArray &data, const QString &name);
    void save(const Request &r, const PatchOutcome &outcome);
    void failed(const QString &id, const QString &why, const QVariantMap &extra = {});
    void waitForBrowser(const Request &r, const QString &message);
    void lookInDownloads();
    void cameBack();
    QString bringIn(const QUrl &file, bool rom);
    void loadCustomGames();
    void saveConfig();
    void saveLibrary();
    void watchRoms();
    QString findEmulator(const QString &platform) const;
    void checkPage(const QString &source, const QString &url, int page);
    void endCheck(const QString &problem);
    int indexOfInstalled(const QString &id) const;
    QVariantMap brief(const Hack &h) const;

    Paths m_paths;
    Catalog m_catalog;
    RomLibrary m_roms;
    Fetcher m_fetcher;
    HackModel m_browse;
    QJsonObject m_config;
    QVector<QJsonObject> m_library;
    QHash<QString, QJsonObject> m_local;     // Patches installed from a file.
    QVariantMap m_jobs;
    QFileSystemWatcher m_romWatch, m_downloadWatch;
    QTimer m_rescanSoon, m_downloadSettle;
    QString m_waiting;
    Request m_waitingRequest;
    QHash<QString, qint64> m_downloadsBefore, m_downloadSizes;
    bool m_storage = true;
    bool m_scanning = false, m_scanAgain = false, m_checking = false;
    QJsonArray m_newHacks;
};
