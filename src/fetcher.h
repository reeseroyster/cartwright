// Every network request the app makes goes through here, so the promise not to
// burden small fansites is kept in one place: a couple of requests at a time
// per site, spaced out, and nothing is ever downloaded twice.
#pragma once
#include <QHash>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <functional>

#include "catalog.h"

class Fetcher : public QObject {
    Q_OBJECT
public:
    enum Error { None, Failed, NeedsBrowser, Offline, Canceled };
    struct Reply { QByteArray data; Error error = None; QString message; bool fromCache = false; };
    using Done = std::function<void(const Reply &)>;
    using Progress = std::function<void(double)>;
    enum Kind { Image, File, Page };

    Fetcher(const QString &cacheDir, QObject *parent = nullptr);
    void setArchive(const QString &url) { m_archive = url; }

    // Returns a ticket for cancel(). `done` runs on this object's thread.
    quint64 get(const Ref &ref, Kind kind, Done done, Progress progress = {});
    void cancel(quint64 ticket);
    QByteArray cached(const Ref &ref, Kind kind) const;
    qint64 cacheSize() const;
    void clearImages();
    int requestCount() const { return m_requests; }

signals:
    void requestCountChanged();

private:
    struct Job { quint64 ticket; Ref ref; Kind kind; Done done; Progress progress; int batch; };
    struct Host { int active = 0; qint64 last = 0; };
    QString pathFor(const Ref &ref, Kind kind) const;
    void pump();
    void start(Job job);
    void finish(const Job &job, class QNetworkReply *reply);

    QNetworkAccessManager m_net;
    QString m_dir, m_archive, m_archiveResolved;
    QList<Job> m_queue;
    QHash<QString, Host> m_hosts;
    QHash<quint64, QPointer<QNetworkReply>> m_running;
    QSet<QString> m_missing;
    QSet<QString> m_inFlight;
    quint64 m_next = 1;
    qint64 m_lastAsk = 0;
    int m_batch = 0;
    int m_requests = 0;
    bool m_pumpPlanned = false;
};
