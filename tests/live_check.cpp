// Downloads real hacks the way the app does and reports whether each patch was
// made for a cartridge the catalog knows. Run by hand, for a few hacks at a time:
//   live_check <catalog> <cache dir> <hack id>...
#include <QCoreApplication>
#include <QTextStream>
#include <QTimer>

#include "app.h"

int main(int argc, char **argv) {
    QCoreApplication qapp(argc, argv);
    qapp.setApplicationVersion("test");
    QTextStream out(stdout);
    const QStringList args = qapp.arguments();
    if (args.value(1) == "--new") {
        // live_check --new <catalog> <empty dir>: the "Check for new hacks" button.
        const QString d = args.value(3);
        App app({args.value(2), {}, d, d, d, d, d});
        QObject::connect(&app, &App::said, &qapp, [&](const QString &text, bool) { out << text << '\n'; });
        QObject::connect(&app, &App::checkingChanged, &qapp, [&] { if (!app.checking()) QTimer::singleShot(0, &qapp, &QCoreApplication::quit); });
        QTimer::singleShot(0, &app, [&] { app.checkForNew(); });
        return qapp.exec();
    }
    Catalog catalog;
    if (!catalog.load(args.value(1), {}, {})) return 1;
    Fetcher fetcher(args.value(2));
    fetcher.setArchive(catalog.archive);
    int left = 0;
    for (const QString &id : args.mid(3)) {
        const Hack *h = catalog.hack(id);
        if (!h) { out << id << ": not in the catalog\n"; continue; }
        ++left;
        fetcher.get(h->files.first(), Fetcher::File, [&, h](const Fetcher::Reply &r) {
            out << h->id << "  " << h->title << "  [" << catalog.games[h->game].shortTitle << "]\n";
            if (r.error) out << "    " << (r.error == Fetcher::NeedsBrowser ? "needs a browser: " : "failed: ") << r.message << '\n';
            QString trouble;
            const auto all = findPatches(r.data, h->files.first().name, &trouble);
            if (!r.error && all.isEmpty()) out << "    no patch inside (" << r.data.size() << " bytes) " << trouble << '\n';
            for (const Candidate &c : all) {
                const auto [game, name] = catalog.identify(c.sourceCrc);
                out << "    " << c.format << "  " << c.name << "  "
                    << (c.sourceCrc.isEmpty() ? QStringLiteral("names no ROM") : name.isEmpty() ? "UNKNOWN ROM " + c.sourceCrc : "for " + name) << '\n';
            }
            if (--left == 0) QTimer::singleShot(0, &qapp, &QCoreApplication::quit);
        });
    }
    out.flush();
    return left ? qapp.exec() : 0;
}
