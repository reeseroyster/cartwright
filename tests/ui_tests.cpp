// The real window, driven by keys the way a controller drives it. Any warning
// from QML is a failure. Pictures are off, so nothing touches the network.
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlExtensionPlugin>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QtTest>

#include "app.h"
#include "gamepad.h"
#include "shots.h"

Q_IMPORT_QML_PLUGIN(CartwrightPlugin)

class UiTests : public QObject {
    Q_OBJECT
    QTemporaryDir dir;
    App *app = nullptr;
    Gamepad *gamepad = nullptr;
    QQmlApplicationEngine *engine = nullptr;
    QQuickWindow *window = nullptr;
    QStringList warnings;

    void key(int k, int times = 1) { while (times--) { QTest::keyClick(window, Qt::Key(k)); QTest::qWait(30); } }
    int page() const { return window->property("page").toInt(); }
    QString game() const { return window->property("gameId").toString(); }

private slots:
    void initTestCase() {
        QQuickStyle::setStyle("Basic");
        QDir().mkpath(dir.path() + "/config");
        QFile f(dir.path() + "/config/config.json");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"pictures\": \"none\"}");
        f.close();
        const QString d = dir.path();
        app = new App({":/catalog.json.gz", ":/games.json", d + "/config", d + "/data", d + "/cache", d + "/Downloads", d});
        gamepad = new Gamepad;
        engine = new QQmlApplicationEngine;
        connect(engine, &QQmlEngine::warnings, this, [this](const QList<QQmlError> &list) { for (const auto &e : list) warnings << e.toString(); });
        engine->addImageProvider("shot", new ShotProvider(app));
        engine->rootContext()->setContextProperty("app", app);
        engine->rootContext()->setContextProperty("gamepad", gamepad);
        engine->loadFromModule("Cartwright", "Main");
        QVERIFY(!engine->rootObjects().isEmpty());
        window = qobject_cast<QQuickWindow *>(engine->rootObjects().first());
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QTRY_VERIFY(!app->scanning());
    }
    void cleanupTestCase() { delete engine; delete gamepad; delete app; }
    void cleanup() { QCOMPARE(warnings, QStringList()); }

    void theCatalogIsReal() {
        QVERIFY(app->hackCount() > 7000);
        QSet<QString> ids;
        for (const Hack &h : app->catalog().hacks) {
            ids << h.id;
            QVERIFY2(!h.title.isEmpty() && !h.files.isEmpty(), qPrintable(h.id));
            QVERIFY2(h.files.first().isSlice() || h.files.first().url.startsWith("https://"), qPrintable(h.id));
        }
        QCOMPARE(ids.size(), app->hackCount());
        for (const char *g : {"snes-super-mario-world", "snes-super-metroid", "snes-the-legend-of-zelda-a-link-to-the-past", "snes-kirby-super-star",
                              "n64-super-mario-64", "n64-the-legend-of-zelda-ocarina-of-time", "n64-the-legend-of-zelda-majora-s-mask"}) {
            QVERIFY2(app->catalog().game(g), g);
            QVERIFY2(!app->catalog().game(g)->roms.isEmpty(), g);
        }
    }
    void arrowsWalkTheGames() {
        QCOMPARE(game(), QString("snes-super-mario-world"));
        key(Qt::Key_Right);
        QCOMPARE(game(), QString("snes-super-metroid"));
        key(Qt::Key_Right);
        QCOMPARE(game(), QString("snes-the-legend-of-zelda-a-link-to-the-past"));
        key(Qt::Key_Left);
        key(Qt::Key_Return);
        QCOMPARE(page(), 1);
        QCOMPARE(app->browse()->property("game").toString(), QString("snes-super-metroid"));
    }
    void openAHackAndComeBack() {
        QTRY_VERIFY(app->browse()->count() > 100 && app->browse()->count() < 2000);
        key(Qt::Key_Right, 2);
        key(Qt::Key_Return);
        QVERIFY(window->property("covered").toBool());
        // No ROM in this folder, so the big button says what is missing.
        key(Qt::Key_Return);
        QTRY_COMPARE(app->jobs().size(), 1);
        QCOMPARE(app->jobs().first().toMap()["phase"].toString(), QString("norom"));
        key(Qt::Key_Escape);
        QVERIFY(!window->property("covered").toBool());
        QVERIFY(app->jobs().isEmpty());
        QCOMPARE(page(), 1);
    }
    void typeToSearch() {
        key(Qt::Key_Slash);
        for (char c : std::string("redesign")) QTest::keyClick(window, c);
        QTRY_VERIFY(app->browse()->count() > 0 && app->browse()->count() < 12);
        QCOMPARE(app->browse()->property("query").toString(), QString("redesign"));
        key(Qt::Key_Escape);
        QTRY_VERIFY(app->browse()->count() > 100);
    }
    void shouldersSwitchPages() {
        key(Qt::Key_PageDown);
        QCOMPARE(page(), 2);
        key(Qt::Key_PageDown);
        QCOMPARE(page(), 3);
        key(Qt::Key_Down, 12);
        key(Qt::Key_PageDown);
        QCOMPARE(page(), 0);
    }
    void phoneSize() {
        window->resize(400, 860);
        QTest::qWait(300);
        for (int i = 0; i < 4; ++i) { key(Qt::Key_PageDown); QTest::qWait(150); }
        QVERIFY(!window->grabWindow().isNull());
        for (const char *what : {"add", "help"}) {
            QMetaObject::invokeMethod(window, "look", Q_ARG(QVariant, what));
            QTest::qWait(250);
            key(Qt::Key_Escape);
            QTest::qWait(250);
        }
        window->resize(1360, 850);
    }
    void requestsStayAtZero() { QCOMPARE(app->fetcher().requestCount(), 0); }
};

QTEST_MAIN(UiTests)
#include "ui_tests.moc"
