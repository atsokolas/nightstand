// nightstand — read what waits on your Noeis nightstand, a paragraph at a
// time, and keep the passages worth keeping.

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QTextStream>
#include <QUrl>

#include "cli.h"
#include "library.h"
#include "noeis.h"
#include "portalfilepicker.h"
#include "reader.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    // The commands need no display, so they run wherever an agent does.
    const bool headless = argc > 1 && Cli::handles(QString::fromLocal8Bit(argv[1]));
    if (headless)
        qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    app.setApplicationName("nightstand");
    app.setApplicationVersion("0.3.0");
    app.setDesktopFileName("nightstand");
    app.setWindowIcon(QIcon::fromTheme("nightstand"));

    Translator translator;
    app.installTranslator(&translator);

    Noeis noeis;
    Library library(&noeis);

    QStringList arguments = app.arguments();
    if (headless) {
        QTextStream out(stdout), err(stderr);
        return Cli::run(arguments, noeis, library, out, err);
    }

    QQuickStyle::setStyle("Material");
    Theme theme;
    PortalFilePicker picker;
    Reader reader(&noeis, &library, &picker);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("reader", &reader);
    engine.rootContext()->setContextProperty("library", &library);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    // `nightstand open [file]`, or the launcher's `nightstand %f`.
    arguments.removeFirst();
    if (arguments.value(0) == "open")
        arguments.removeFirst();
    reader.start();
    if (!arguments.isEmpty())
        reader.openFile(arguments.first());
    return app.exec();
}
