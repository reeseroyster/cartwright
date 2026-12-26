#include "platform.h"

#ifdef Q_OS_ANDROID
#include <QCoreApplication>
#include <QJniObject>

static constexpr const char *kJava = "app/cartwright/Device";
static auto context() { return QNativeInterface::QAndroidApplication::context(); }

bool platform::hasStorage() { return QJniObject::callStaticMethod<jboolean>(kJava, "hasStorage", "(Landroid/content/Context;)Z", context().object()); }
void platform::askForStorage() { QJniObject::callStaticMethod<void>(kJava, "askForStorage", "(Landroid/content/Context;)V", context().object()); }
QString platform::storageRoot() { return QStringLiteral("/storage/emulated/0"); }

QString platform::pathOf(const QUrl &url) {
    if (url.isLocalFile()) return url.toLocalFile();
    if (url.scheme() != "content") return url.toString();
    // The system's own storage names files "primary:Games/x.sfc", or by the
    // card's serial number. Other apps' files have no path at all.
    if (url.host() != "com.android.externalstorage.documents") return {};
    const QString id = QUrl::fromPercentEncoding(url.path(QUrl::FullyEncoded).section('/', -1).toUtf8());
    const QString volume = id.section(':', 0, 0), rest = id.section(':', 1);
    return (volume == "primary" ? storageRoot() : "/storage/" + volume) + (rest.isEmpty() ? QString() : '/' + rest);
}

QString platform::openInEmulator(const QString &path, const QString &system) {
    return QJniObject::callStaticObjectMethod(kJava, "play", "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
        context().object(), QJniObject::fromString(path).object<jstring>(), QJniObject::fromString(system).object<jstring>()).toString();
}
#else
#include <QDir>

bool platform::hasStorage() { return true; }
void platform::askForStorage() {}
QString platform::storageRoot() { return QDir::homePath(); }
QString platform::pathOf(const QUrl &url) { return url.isLocalFile() ? url.toLocalFile() : url.toString(); }
QString platform::openInEmulator(const QString &, const QString &) { return QStringLiteral("No emulator."); }
#endif
