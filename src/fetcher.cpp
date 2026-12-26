#include "fetcher.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QNetworkReply>
#include <QSaveFile>
#include <QTimer>
#include <QtEndian>

namespace {
constexpr int kPerHost = 2;
constexpr int kSpacingMs = 250;       // Between two requests to one site.
constexpr int kImageSpacingMs = 120;  // Pictures are small and served by a CDN.
constexpr int kPageSpacingMs = 3000;  // Between two catalog pages.
constexpr qint64 kMaxDownload = 160ll << 20;

// The response to a byte range of the archive starts at a ZIP local header.
QByteArray unpackSlice(const QByteArray &d, const Ref &ref) {
    if (d.size() < 30 || !d.startsWith("PK\x03\x04")) return {};
    const auto *p = reinterpret_cast<const uchar *>(d.constData());
    const qint64 start = 30 + qFromLittleEndian<quint16>(p + 26) + qFromLittleEndian<quint16>(p + 28);
    if (start + ref.packed > d.size()) return {};
    const QByteArray body = d.mid(start, ref.packed);
    return ref.method == 8 ? inflateRaw(body) : ref.method == 0 ? body : QByteArray();
}
} // namespace

Fetcher::Fetcher(const QString &cacheDir, QObject *parent) : QObject(parent), m_dir(cacheDir) {
    m_net.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    m_net.setTransferTimeout(45000);
}

QString Fetcher::pathFor(const Ref &ref, Kind kind) const {
    const QString hash = QString::fromLatin1(QCryptographicHash::hash(ref.key().toUtf8(), QCryptographicHash::Sha1).toHex());
    return m_dir + (kind == Image ? "/shots/" : "/patches/") + hash.left(2) + '/' + hash;
}

QByteArray Fetcher::cached(const Ref &ref, Kind kind) const {
    if (kind == Page) return {};
    QFile f(pathFor(ref, kind));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

quint64 Fetcher::get(const Ref &ref, Kind kind, Done done, Progress progress) {
    const quint64 ticket = m_next++;
    const QByteArray have = cached(ref, kind);
    if (!have.isEmpty()) {
        QTimer::singleShot(0, this, [done, have] { done({have, None, {}, true}); });
        return ticket;
    }
    if (m_missing.contains(ref.key())) {
        QTimer::singleShot(0, this, [done] { done({{}, Failed, QStringLiteral("Not available."), false}); });
        return ticket;
    }
    // Requests made together are one screenful and load in reading order. The
    // newest screenful goes first, ahead of what was scrolled past.
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - m_lastAsk > 150) ++m_batch;
    m_lastAsk = now;
    qsizetype at = 0;
    while (at < m_queue.size() && m_queue[at].batch >= m_batch) ++at;
    m_queue.insert(at, {ticket, ref, kind, std::move(done), std::move(progress), m_batch});
    pump();
    return ticket;
}

void Fetcher::cancel(quint64 ticket) {
    for (int i = 0; i < m_queue.size(); ++i)
        if (m_queue[i].ticket == ticket) {
            const Job job = m_queue.takeAt(i);
            job.done({{}, Canceled, {}, false});
            return;
        }
    if (const auto reply = m_running.value(ticket)) reply->abort();
}

void Fetcher::pump() {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    qint64 wake = -1;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < m_queue.size(); ++i) {
            // Patches go ahead of every picture.
            if ((m_queue[i].kind == Image) != (pass == 1)) continue;
            // The same picture twice on one screen is still one download.
            if (m_inFlight.contains(m_queue[i].ref.key())) continue;
            if (const QByteArray have = cached(m_queue[i].ref, m_queue[i].kind); !have.isEmpty()) {
                const Job job = m_queue.takeAt(i--);
                QTimer::singleShot(0, this, [job, have] { job.done({have, None, {}, true}); });
                continue;
            }
            const QString name = QUrl(m_queue[i].ref.isSlice() ? m_archive : m_queue[i].ref.url).host();
            Host &host = m_hosts[name];
            if (host.active >= kPerHost) continue;
            const qint64 due = host.last + (m_queue[i].kind == Page ? kPageSpacingMs : m_queue[i].kind == Image ? kImageSpacingMs : kSpacingMs);
            if (due > now) { wake = wake < 0 ? due - now : qMin(wake, due - now); continue; }
            ++host.active;
            host.last = now;
            start(m_queue.takeAt(i--));
        }
    if (wake >= 0 && !m_pumpPlanned) {
        m_pumpPlanned = true;
        QTimer::singleShot(int(wake) + 1, this, [this] { m_pumpPlanned = false; pump(); });
    }
}

void Fetcher::start(Job job) {
    const QUrl url(job.ref.isSlice() ? (m_archiveResolved.isEmpty() ? m_archive : m_archiveResolved) : job.ref.url);
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
        QStringLiteral("Cartwright/%1 (romhack library; downloads only what a person picks)").arg(QCoreApplication::applicationVersion()));
    if (job.ref.isSlice())
        // The local header repeats the name and may add a few extra fields.
        request.setRawHeader("Range", QStringLiteral("bytes=%1-%2").arg(job.ref.offset)
            .arg(job.ref.offset + 30 + job.ref.nameLength + 256 + job.ref.packed).toLatin1());
    m_inFlight.insert(job.ref.key());
    ++m_requests;
    emit requestCountChanged();
    QNetworkReply *reply = m_net.get(request);
    m_running.insert(job.ticket, reply);
    connect(reply, &QNetworkReply::downloadProgress, this, [reply, job](qint64 got, qint64 total) {
        if (got > kMaxDownload) reply->abort();
        else if (job.progress && total > 0) job.progress(double(got) / double(total));
    });
    const QString queued = QUrl(job.ref.isSlice() ? m_archive : job.ref.url).host();
    connect(reply, &QNetworkReply::finished, this, [this, reply, job, queued] {
        reply->deleteLater();
        m_running.remove(job.ticket);
        m_inFlight.remove(job.ref.key());
        --m_hosts[queued].active;
        finish(job, reply);
        pump();
    });
}

void Fetcher::finish(const Job &job, QNetworkReply *reply) {
    Reply r;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->error() == QNetworkReply::OperationCanceledError) {
        r.error = status || !reply->isFinished() ? Failed : Canceled;
        r.message = QStringLiteral("The download stopped.");
    } else if (reply->rawHeader("cf-mitigated") == "challenge" || (status == 403 && job.kind == File)) {
        // The site wants to see a person. That is its call to make, so the app
        // hands over to the user's browser instead of trying to get around it.
        r.error = NeedsBrowser;
        r.message = QStringLiteral("%1 only allows downloads from a web browser.").arg(QUrl(job.ref.url).host());
    } else if (status == 0) {
        r.error = Offline;
        r.message = QStringLiteral("Could not reach %1.").arg(reply->url().host());
    } else if (status >= 400) {
        r.error = Failed;
        r.message = status == 404 ? QStringLiteral("The file is no longer on the site.")
                  : status == 429 ? QStringLiteral("The site asked for a pause. Try again in a few minutes.")
                                  : QStringLiteral("The site answered with error %1.").arg(status);
        if (status == 404 || status == 410) m_missing.insert(job.ref.key());
    } else {
        r.data = reply->readAll();
        if (job.ref.isSlice()) {
            // Remember where the archive lives, to skip a redirect every time.
            m_archiveResolved = reply->url().toString();
            r.data = status == 206 ? unpackSlice(r.data, job.ref) : QByteArray();
        }
        if (r.data.isEmpty()) {
            r.error = Failed;
            r.message = QStringLiteral("The download was damaged.");
        } else if (job.kind != Page) {
            const QString path = pathFor(job.ref, job.kind);
            QDir().mkpath(QFileInfo(path).path());
            QSaveFile f(path);
            if (f.open(QIODevice::WriteOnly)) { f.write(r.data); f.commit(); }
        }
    }
    // The archive server can change; start from the front door again next time.
    if (r.error && job.ref.isSlice()) m_archiveResolved.clear();
    job.done(r);
}

qint64 Fetcher::cacheSize() const {
    qint64 n = 0;
    QDirIterator it(m_dir, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) n += it.nextFileInfo().size();
    return n;
}

void Fetcher::clearImages() { QDir(m_dir + "/shots").removeRecursively(); m_missing.clear(); }
