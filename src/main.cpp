// Noeis on the desktop: read what waits on your nightstand, a paragraph at a
// time, keep the passages worth keeping, and see what each piece added.

#include <malloc.h>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkRequest>
#include <QQmlNetworkAccessManagerFactory>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QTextStream>
#include <QTimer>
#include <QUrl>
#include <QtWebEngineQuick/qtwebenginequickglobal.h>

#include "cli.h"
#include "instance.h"
#include "library.h"
#include "model.h"
#include "noeis.h"
#include "portalfilepicker.h"
#include "reader.h"
#include "sky.h"
#include "theme.h"
#include "translator.h"

// A piece's pictures and the wall, fetched once, without cookies, and kept on
// this desktop to be there again at once and offline.
class Pictures : public QNetworkAccessManager {
public:
    explicit Pictures(QObject *parent) : QNetworkAccessManager(parent) {
        auto *kept = new QNetworkDiskCache(this);
        kept->setCacheDirectory(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/nightstand/pictures");
        kept->setMaximumCacheSize(200 * 1024 * 1024);
        setCache(kept);
    }

protected:
    QNetworkReply *createRequest(Operation operation, const QNetworkRequest &asked, QIODevice *body) override {
        QNetworkRequest request(asked);
        request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
        request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
        request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
        return QNetworkAccessManager::createRequest(operation, request, body);
    }
};

struct PicturesFactory : QQmlNetworkAccessManagerFactory {
    QNetworkAccessManager *create(QObject *parent) override { return new Pictures(parent); }
};

int main(int argc, char *argv[]) {
    // Two pools of memory, not one for each of the web engine's many threads.
    mallopt(M_ARENA_MAX, 2);

    // The commands need no display, so they run wherever an agent does.
    const bool headless = argc > 1 && Cli::handles(QString::fromLocal8Bit(argv[1]));
    if (headless)
        qputenv("QT_QPA_PLATFORM", "offscreen");

    // `nightstand room <number>`, `nightstand open [file]`, the launcher's `nightstand %f`, or
    // `nightstand read <piece> [passage]`. A window already up takes them, and
    // this one leaves before it has started anything of its own.
    QStringList arguments(argv + 1, argv + argc);
    const QString command = arguments.value(0);
    if (command == "open" || command == "read" || command == "room")
        arguments.removeFirst();
    QStringList asked;
    if (command == "room") {
        const auto request = Instance::roomRequest(arguments);
        if (request.isEmpty()) {
            QTextStream(stderr) << "Usage: nightstand room <0-9>\n";
            return 1;
        }
        asked.append(request);
    } else if (arguments.isEmpty()) {
        asked.append(Instance::Room + "1");  // Home
    } else if (command == "read")
        asked.append(Instance::Piece + arguments.join('/'));
    else
        for (const auto &file : arguments)
            asked.append(QFileInfo(file).absoluteFilePath());
    if (!headless) {
        if (Instance::handOff(asked)) return 0;
        QtWebEngineQuick::initialize();
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName("nightstand");
    app.setApplicationVersion(APP_VERSION);
    app.setDesktopFileName("nightstand");
    app.setWindowIcon(QIcon::fromTheme("nightstand"));

    Translator translator;
    app.installTranslator(&translator);

    Noeis noeis;
    const QString directory = Library::defaultDirectory() + "/" + noeis.cacheScope();
    Library library(&noeis, directory);

    if (headless) {
        QTextStream out(stdout), err(stderr);
        return Cli::run(app.arguments(), noeis, library, out, err);
    }

    Instance instance;
    instance.listen();

    QQuickStyle::setStyle("Material");
    Theme theme;
    Sky sky;
    PortalFilePicker picker;
    Reader reader(&noeis, &library, &picker);

    PicturesFactory pictures;
    QQmlApplicationEngine engine;
    engine.setNetworkAccessManagerFactory(&pictures);
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("sky", &sky);
    engine.rootContext()->setContextProperty("reader", &reader);
    engine.rootContext()->setContextProperty("library", &library);
    engine.rootContext()->setContextProperty("site", Model::httpsOr(qEnvironmentVariable("NOEIS_APP_URL"), Model::App));
    engine.load(QUrl("qrc:/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    if (!window)
        return 1;

    // Retire this window when the panel signs out or changes connection.
    const auto retire = [&] {
        // A sign-out must neither submit a draft nor carry it to the next reader.
        const QByteArray draft = window->property("draft").toString().toUtf8();
        if (!draft.trimmed().isEmpty()) {
            QTemporaryFile file(directory + "/unsent-note-XXXXXX.txt");
            // Linux can keep a temporary file anonymous until fileName() gives it a link.
            if (file.open() && file.write(draft) == draft.size() && file.flush() && !file.fileName().isEmpty())
                file.setAutoRemove(false);
            else
                qWarning("Could not save the unsent note on this desktop.");
        }
        window->close();
    };
    QTimer session;
    QObject::connect(&session, &QTimer::timeout, &app, [&] {
        if (!noeis.current()) retire();
    });
    session.start(1000);

    QStringList pending;
    auto open = [&](const QStringList &asked) {
        if (asked.isEmpty() || !noeis.current()) return;
        if (reader.noting()) {
            pending = asked;
            return;
        }
        if (asked.first().startsWith(Instance::Room)) {
            const auto number = asked.first().mid(Instance::Room.size());
            if (!Instance::roomRequest({number}).isEmpty())
                QMetaObject::invokeMethod(window, "visit", Q_ARG(QVariant, number.toInt()), Q_ARG(QVariant, QString()));
            return;
        }
        // A piece opens in its room, and a file from here in the window's own reader.
        if (asked.first().startsWith(Instance::Piece))
            return emit reader.visit(Model::articlePath(asked.first().mid(Instance::Piece.size()).section('/', 0, 0), asked.first().section('/', 1)));
        window->setProperty("place", 0);
        for (const auto &one : asked) reader.openFile(one);
    };
    QObject::connect(&reader, &Reader::notingChanged, &app, [&] {
        if (!reader.noting() && !pending.isEmpty()) {
            const QStringList next = pending;
            pending.clear();
            open(next);
        }
    });
    QObject::connect(&instance, &Instance::asked, &reader, [&](const QStringList &asked) {
        if (!noeis.current()) return retire();
        open(asked);
        window->raise();
        window->requestActivate();
    });
    reader.start();
    open(asked);
    return app.exec();
}
