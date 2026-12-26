// Noeis on the desktop: read what waits on your nightstand, a paragraph at a
// time, keep the passages worth keeping, and see what each piece added.

#include <malloc.h>
#include <QBuffer>
#include <QClipboard>
#include <QEventLoop>
#include <QJsonDocument>
#include <memory>
#include <QProcess>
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
#include "evening.h"
#include "import.h"
#include "instance.h"
#include "key.h"
#include "library.h"
#include "look.h"
#include "model.h"
#include "noeis.h"
#include "portalfilepicker.h"
#include "reader.h"
#include "recall.h"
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

// What a small window has done for it, and then it closes.
class Hands : public QObject {
    Q_OBJECT

public:
    Hands(QQuickWindow *window, Library *library, const QString &from) : QObject(window), m_window(window), m_library(library) {
        // Whose words these are, asked before this window is the one in front.
        if (!from.isEmpty()) m_from.start(from, {"activewindow", "-j"});
    }

public slots:
    // Onto the clipboard, where it stays, then into the window you came from,
    // which has the keyboard again a moment after this one is gone.
    void paste(const QString &quote) {
        copy("text/plain", quote.toUtf8());
        QProcess::startDetached("sh", {"-c", "sleep 0.15; hyprctl dispatch o.universal_paste"});
        m_window->close();
    }
    // To post anywhere.
    void picture(const QVariant &card) {
        QByteArray png;
        QBuffer buffer(&png);
        card.value<QImage>().save(&buffer, "PNG");
        copy("image/png", png);
        m_window->close();
    }
    void keep(const QString &text, const QString &note) {
        m_from.waitForFinished(500);
        m_library->jot(text, note.trimmed(), Model::shownIn(QJsonDocument::fromJson(m_from.readAllStandardOutput()).object()));
        m_window->close();
    }
    // The piece it is in, or the file here.
    void open(const QString &article, const QString &passage, const QString &file) {
        const bool piece = !article.isEmpty();
        if (!piece && file.isEmpty()) return;
        if (!Instance::handOff({piece ? Instance::Piece + article + '/' + passage : file}))
            QProcess::startDetached(QCoreApplication::applicationFilePath(), piece ? QStringList{"read", article, passage} : QStringList{"open", file});
        m_window->close();
    }

private:
    static void copy(const QString &type, const QByteArray &what) {
        QProcess copy;
        copy.start("wl-copy", {"--type", type});
        copy.write(what);
        copy.closeWriteChannel();
        copy.waitForFinished(1000);
    }

    QQuickWindow *m_window;
    Library *m_library;
    QProcess m_from;
};

struct PicturesFactory : QQmlNetworkAccessManagerFactory {
    QNetworkAccessManager *create(QObject *parent) override { return new Pictures(parent); }
};

// A window over whatever you are doing, its own short-lived process: it starts
// nothing of the reader's, and once closed holds nothing, staying only to send
// what you kept in it. The key that opened it puts it away.
static int smallWindow(QGuiApplication &app, const QString &name, Transport &transport, Library &library, Theme &theme, const QString &words) {
    {
        Instance instance(Instance::defaultName("nightstand-" + name));
        if (!Look::asked()) instance.listen();
        const bool recalling = name == "recall";
        std::unique_ptr<QObject> asked(recalling ? static_cast<QObject *>(new Recall(&transport, &library)) : new Evening(&library));
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty(name, asked.get());
        engine.load(QUrl(recalling ? "qrc:/Recall.qml" : "qrc:/Evening.qml"));
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
        if (!window) return 1;
        Look::at(window);
        QObject::connect(&instance, &Instance::asked, window, &QWindow::close);

        Hands hands(window, &library, recalling ? "hyprctl" : "");
        QObject::connect(window, SIGNAL(opened(QString, QString, QString)), &hands, SLOT(open(QString, QString, QString)));
        if (recalling) {
            // Wayland tells what is highlighted only to the window you are in.
            const auto hear = [&, window] {
                const QString heard = words.isEmpty() ? app.clipboard()->text(QClipboard::Selection).simplified().left(Model::BlockChars) : words;
                if (window->isActive() && !heard.isEmpty() && window->property("heard").toString().isEmpty()) window->setProperty("heard", heard);
            };
            QObject::connect(app.clipboard(), &QClipboard::selectionChanged, window, hear);
            QObject::connect(window, &QWindow::activeChanged, window, hear);
            QObject::connect(window, SIGNAL(pasted(QString)), &hands, SLOT(paste(QString)));
            QObject::connect(window, SIGNAL(pictured(QVariant)), &hands, SLOT(picture(QVariant)));
            QObject::connect(window, SIGNAL(kept(QString, QString)), &hands, SLOT(keep(QString, QString)));
        }

        app.setQuitOnLastWindowClosed(false);
        QEventLoop open;
        QObject::connect(window, &QWindow::visibleChanged, &open, [&](bool visible) { if (!visible) open.quit(); });
        open.exec();
    }
    if (library.waiting()) library.settle();
    return 0;
}

int main(int argc, char *argv[]) {
    // Two pools of memory, not one for each of the web engine's many threads.
    mallopt(M_ARENA_MAX, 2);

    // The commands need no display, so they run wherever an agent does.
    QStringList arguments(argv + 1, argv + argc);
    const bool headless = Cli::handles(arguments);
    if (headless)
        qputenv("QT_QPA_PLATFORM", "offscreen");

    // `nightstand room <number>`, `nightstand open [file]`, the launcher's `nightstand %f`, or
    // `nightstand read <piece> [passage]`. A window already up takes them, and
    // this one leaves before it has started anything of its own.
    const QString command = arguments.value(0);
    const bool small = command == "recall" || command == "evening";
    if (command == "open" || command == "read" || command == "room" || command == Instance::Quiet || command == Instance::Desk || small)
        arguments.removeFirst();
    QStringList asked;
    if (command == "room") {
        const auto request = Instance::roomRequest(arguments);
        if (request.isEmpty()) {
            QTextStream(stderr) << "Usage: nightstand room <0-9>\n";
            return 1;
        }
        asked.append(request);
    } else if (command == Instance::Quiet || command == Instance::Desk) {
        asked.append(command);
    } else if (arguments.isEmpty()) {
        asked.append(Instance::Room + "1");  // Home
    } else if (command == "read")
        asked.append(Instance::Piece + arguments.join('/'));
    else
        for (const auto &file : arguments)
            asked.append(QFileInfo(file).absoluteFilePath());
    // Only being looked at, it leaves the window already up alone.
    if (!headless && !Look::asked() && Instance::handOff(small ? QStringList() : asked, Instance::defaultName(small ? "nightstand-" + command : "nightstand"))) return 0;
    if (!headless && !small) QtWebEngineQuick::initialize();

    QGuiApplication app(argc, argv);
    app.setApplicationName("nightstand");
    app.setApplicationVersion(APP_VERSION);
    app.setDesktopFileName("nightstand");
    app.setWindowIcon(QIcon::fromTheme("nightstand"));

    Translator translator;
    app.installTranslator(&translator);

    Noeis noeis;
    Library library(&noeis, {}, noeis.cacheScope());

    if (headless) {
        QTextStream out(stdout), err(stderr);
        return Cli::run(app.arguments(), noeis, library, out, err);
    }

    QQuickStyle::setStyle("Material");
    Theme theme;
    if (small) return smallWindow(app, command, noeis, library, theme, arguments.join(' '));

    Instance instance;
    if (!Look::asked()) instance.listen();
    Sky sky;
    PortalFilePicker picker;
    Reader reader(&noeis, &library, &picker);

    Key key;
    PicturesFactory pictures;
    QQmlApplicationEngine engine;
    engine.setNetworkAccessManagerFactory(&pictures);
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("sky", &sky);
    engine.rootContext()->setContextProperty("reader", &reader);
    engine.rootContext()->setContextProperty("library", &library);
    engine.rootContext()->setContextProperty("nearby", library.alone() ? Import::nearby() : QVariantList());
    engine.rootContext()->setContextProperty("key", &key);
    engine.rootContext()->setContextProperty("site", Model::httpsOr(qEnvironmentVariable("NOEIS_APP_URL"), Model::App));
    engine.load(QUrl("qrc:/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    if (!window)
        return 1;
    Look::at(window);

    // Retire this window when the panel signs out or changes connection.
    const auto retire = [&] {
        // A sign-out must neither submit a draft nor carry it to the next reader.
        const QByteArray draft = window->property("draft").toString().toUtf8();
        if (!draft.trimmed().isEmpty()) {
            QTemporaryFile file(library.scoped() + "/unsent-note-XXXXXX.txt");
            // Linux can keep a temporary file anonymous until fileName() gives it a link.
            if (file.open() && file.write(draft) == draft.size() && file.flush() && !file.fileName().isEmpty())
                file.setAutoRemove(false);
            else
                qWarning("Could not save the unsent note on this desktop.");
        }
        window->close();
        // Now that there is a connection, the window comes back with it.
        if (library.alone()) {
            instance.leave();
            QProcess::startDetached(QCoreApplication::applicationFilePath(), {});
        }
    };

    // Full screen is reading undisturbed, however you came to it. Starting puts
    // back what a crash there left.
    auto hush = [hushed = !Look::asked()](bool on) mutable {
        if (on == std::exchange(hushed, on)) return;
        QFile script(":/quiet.sh");
        if (script.open(QIODevice::ReadOnly)) QProcess::startDetached("bash", {"-c", script.readAll(), "quiet", on ? "on" : "off"});
    };
    hush(window->visibility() == QWindow::FullScreen);
    QObject::connect(window, &QWindow::visibilityChanged, &app, [&](QWindow::Visibility now) { hush(now == QWindow::FullScreen); });
    QObject::connect(&app, &QGuiApplication::aboutToQuit, &app, [&] { hush(false); });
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
            auto number = asked.first().mid(Instance::Room.size());
            // Home is noeis.io's; with no account, the window's own is.
            if (number == "1" && library.alone()) number = "0";
            if (!Instance::roomRequest({number}).isEmpty())
                QMetaObject::invokeMethod(window, "visit", Q_ARG(QVariant, number.toInt()), Q_ARG(QVariant, QString()));
            return;
        }
        if (asked.first() == Instance::Quiet) {
            QMetaObject::invokeMethod(window, "undisturbed");
            return;
        }
        if (asked.first() == Instance::Desk) {
            QMetaObject::invokeMethod(window, "sitDown");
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

#include "main.moc"
