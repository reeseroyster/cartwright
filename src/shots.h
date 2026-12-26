// Screenshots for QML, as image://shot/<hack>/<n>/<fit|crop>/<radius>. They
// come from the disk cache when it has them, and are cropped and rounded here
// so a page full of cards costs the GPU nothing extra.
#pragma once
#include <QQuickAsyncImageProvider>

class App;

class ShotProvider : public QQuickAsyncImageProvider {
public:
    explicit ShotProvider(App *app) : m_app(app) {}
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &size) override;
private:
    App *m_app;
};
