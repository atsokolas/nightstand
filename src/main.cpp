// nightstand — read what waits on your Noeis nightstand, a paragraph at a
// time, and keep the passages worth keeping.

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#include "library.h"
#include "noeis.h"
#include "reader.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("nightstand");
    app.setApplicationVersion("0.1.0");
    app.setDesktopFileName("nightstand");
    app.setWindowIcon(QIcon::fromTheme("nightstand"));

    Translator translator;
    app.installTranslator(&translator);

    Noeis noeis;
    Library library(&noeis);

    QStringList arguments = app.arguments();

    QQuickStyle::setStyle("Material");
    Theme theme;
    Reader reader(&noeis, &library);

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
