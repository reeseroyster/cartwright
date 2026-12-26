#include <QCommandLineParser>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlExtensionPlugin>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSurfaceFormat>
#include <QTextStream>
#include <QTimer>

#include "app.h"
#include "gamepad.h"
#include "shots.h"

Q_IMPORT_QML_PLUGIN(CartwrightPlugin)

// The same engine without a window: for scripts, and for testing installs.
static int runCommand(QStringList args) {
    QTextStream out(stdout), err(stderr);
    App app(App::defaultPaths());
    const QString command = args.takeFirst();
    if (command == "search") {
        app.browse()->setProperty("query", args.join(' '));
        app.browse()->refresh();
        for (int i = 0; i < qMin(40, app.browse()->count()); ++i) {
            const Hack *h = app.catalog().hack(app.browse()->idAt(i));
            out << h->id.leftJustified(30) << h->title << "  (" << app.catalog().games[h->game].shortTitle << (h->oneClick() ? ")\n" : ", from its website)\n");
        }
        return 0;
    }
    // The scan for ROMs runs on another thread; wait for it to finish.
    QEventLoop loop;
    if (app.scanning()) { QObject::connect(&app, &App::scanningChanged, &loop, &QEventLoop::quit); loop.exec(); }
    if (command == "roms") {
        for (const FoundRom &r : app.catalog().games.isEmpty() ? QVector<FoundRom>() : RomLibrary::scan(app.romFolder(), app.gameFolder(), App::defaultPaths().data + "/roms.json"))
            out << r.crc << "  " << app.catalog().identify(r.crc).second.leftJustified(50) << "  " << r.path << '\n';
        return 0;
    }
    if (command == "check") {
        QObject::connect(&app, &App::said, &loop, [&](const QString &text, bool) { out << text << '\n'; });
        QObject::connect(&app, &App::checkingChanged, &loop, [&] { if (!app.checking()) QTimer::singleShot(0, &loop, &QEventLoop::quit); });
        QTimer::singleShot(0, &app, [&] { app.checkForNew(); if (!app.checking()) loop.quit(); });
        loop.exec();
        return 0;
    }
    if (command == "install" && args.size() >= 1) {
        int code = 1;
        QObject::connect(&app, &App::finished, &loop, [&](const QString &, bool ok) { code = ok ? 0 : 1; loop.quit(); });
        QObject::connect(&app, &App::jobsChanged, &loop, [&] {
            const QVariantMap j = app.jobs().value(args[0]).toMap();
            if (j["phase"] == "choose") {
                err << "This download has several patches. Add the name of one:\n";
                for (const auto &c : j["choices"].toList()) err << "  " << c.toMap()["name"].toString() << '\n';
                loop.quit();
            } else if (j["phase"] == "browser") { err << j["text"].toString() << "\n  " << j["page"].toString() << '\n'; loop.quit(); }
        });
        if (!app.catalog().hack(args[0])) { err << "No hack has that id. Try: cartwright search\n"; return 1; }
        QTimer::singleShot(0, &app, [&] { app.install(args[0], 0, args.value(1)); });
        loop.exec();
        for (const auto &v : app.library()) if (code == 0 && v.toMap()["id"] == args[0]) { out << v.toMap()["path"].toString() << '\n'; break; }
        if (code) err << app.jobs().value(args[0]).toMap()["text"].toString() << '\n';
        return code;
    }
    err << "Usage: cartwright [search <words> | roms | install <id> [patch] | check]\n";
    return 2;
}

int main(int argc, char **argv) {
    const bool command = argc > 1 && QStringList{"search", "roms", "install", "check", "--help", "--version"}.contains(QString::fromLocal8Bit(argv[1]));
    if (command) qputenv("QT_QPA_PLATFORM", "offscreen");
    // Smooth edges on the rings around tiles and cards.
    QSurfaceFormat format = QSurfaceFormat::defaultFormat();
    format.setSamples(4);
    QSurfaceFormat::setDefaultFormat(format);
    QGuiApplication qapp(argc, argv);
    qapp.setApplicationName(QStringLiteral("cartwright"));
    qapp.setApplicationDisplayName(QStringLiteral("Cartwright"));
    qapp.setApplicationVersion(QStringLiteral(APP_VERSION));
    qapp.setDesktopFileName(QStringLiteral("cartwright"));
    if (command) {
        if (qapp.arguments().at(1) == "--version") { QTextStream(stdout) << "cartwright " APP_VERSION "\n"; return 0; }
        return runCommand(qapp.arguments().mid(1));
    }
    qapp.setWindowIcon(QIcon(QStringLiteral(":/share/cartwright.svg")));
    QFontDatabase::addApplicationFont(QStringLiteral(":/src/fonts/Nunito.ttf"));
    QFont font(QStringLiteral("Nunito"));
    font.setWeight(QFont::DemiBold);
    qapp.setFont(font);
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    App app(App::defaultPaths());
    Gamepad gamepad;
    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("shot"), new ShotProvider(&app));
    engine.rootContext()->setContextProperty(QStringLiteral("app"), &app);
    engine.rootContext()->setContextProperty(QStringLiteral("gamepad"), &gamepad);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &qapp, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Cartwright", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());

    // For tests/look.sh, which photographs the window without a display.
    // Nothing in the app sets these.
    const QString shot = qEnvironmentVariable("CARTWRIGHT_SHOT");
    if (!shot.isEmpty() && window) {
        const QStringList size = qEnvironmentVariable("CARTWRIGHT_SIZE", "1360x850").split('x');
        window->resize(size[0].toInt(), size[1].toInt());
        QTimer::singleShot(300, window, [window] {
            QMetaObject::invokeMethod(window, "look", Q_ARG(QVariant, qEnvironmentVariable("CARTWRIGHT_LOOK")));
        });
        QTimer::singleShot(qEnvironmentVariableIntValue("CARTWRIGHT_WAIT") + 1500, window, [window, shot] { window->grabWindow().save(shot); QCoreApplication::quit(); });
    }
    return qapp.exec();
}
