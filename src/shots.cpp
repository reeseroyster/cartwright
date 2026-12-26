#include "shots.h"

#include <QBuffer>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QThreadPool>

#include "app.h"

namespace {

QImage prepare(const QByteArray &data, QSize size, bool crop, qreal radius) {
    QBuffer buffer;
    buffer.setData(data);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    reader.setAutoTransform(true);
    QImage image = reader.read();
    if (image.isNull()) return {};
    // A SNES picture is 256 wide. Doubling it with hard edges first keeps the
    // pixels crisp through the smooth resize that follows.
    if (image.width() <= 512 && size.width() > image.width())
        image = image.scaled(image.size() * 3, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    if (!size.isValid() || size.isEmpty()) return image;
    if (!crop) return image.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    image = image.scaled(size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(QRectF(QPointF(0, 0), size), radius, radius);
    p.setClipPath(path);
    p.drawImage(QPoint((size.width() - image.width()) / 2, (size.height() - image.height()) / 2), image);
    return out;
}

class Response : public QQuickImageResponse {
public:
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(image); }
    QString errorString() const override { return error; }
    void cancel() override {
        // Scrolled away: take the request off the queue, if it is still there.
        if (App *a = app) QMetaObject::invokeMethod(a, [a, self = QPointer(this)] { if (self && self->ticket) a->fetcher().cancel(self->ticket); }, Qt::QueuedConnection);
    }
    QPointer<App> app;
    QImage image;
    QString error;
    quint64 ticket = 0;
};

} // namespace

QQuickImageResponse *ShotProvider::requestImageResponse(const QString &id, const QSize &size) {
    auto *response = new Response;
    response->app = m_app;
    const QStringList parts = id.split('/');
    // The catalog and the network belong to the main thread.
    QMetaObject::invokeMethod(m_app, [app = m_app, self = QPointer(response), parts, size] {
        if (!self) return;
        const Hack *h = parts.size() >= 4 ? app->catalog().hack(QString(parts[0]).replace('~', ':')) : nullptr;
        const int n = parts.value(1).toInt();
        if (!h || n >= h->shots.size()) { self->error = QStringLiteral("no picture"); emit self->finished(); return; }
        self->ticket = app->fetcher().get(h->shots[n], Fetcher::Image, [self, parts, size](const Fetcher::Reply &r) {
            if (!self) return;
            self->ticket = 0;
            if (r.error) { self->error = r.message; emit self->finished(); return; }
            QThreadPool::globalInstance()->start([self, data = r.data, parts, size] {
                const QImage image = prepare(data, size, parts[2] == "crop", parts[3].toDouble());
                QMetaObject::invokeMethod(QCoreApplication::instance(), [self, image] {
                    if (!self) return;
                    self->image = image;
                    if (image.isNull()) self->error = QStringLiteral("damaged picture");
                    emit self->finished();
                });
            });
        });
    }, Qt::QueuedConnection);
    return response;
}
