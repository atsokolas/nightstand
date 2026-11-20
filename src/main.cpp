// nightstand — read what waits on your Noeis nightstand, a paragraph at a
// time, and keep the passages worth keeping.

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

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

    QQuickStyle::setStyle("Material");
    Theme theme;

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    return app.exec();
}
