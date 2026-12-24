#include "key.h"

#include <QFile>
#include <QProcess>
#include <QStandardPaths>

static const QByteArray Chord = "SUPER + ALT + M";
static const QByteArray Asks = "nightstand recall";

QString Key::path() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/hypr/bindings.lua"; }

static QByteArray bindings() {
    QFile file(Key::path());
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool Key::set() const { return bindings().contains(Asks); }
bool Key::free() const { return QFile::exists(path()) && !set() && !bindings().contains('"' + Chord + '"'); }

void Key::bind() {
    QFile file(path());
    if (!free() || !file.open(QIODevice::Append)) return;
    file.write("\no.bind(\"" + Chord + "\", \"What you keep\", \"" + Asks + "\")\n");
    file.close();
    QProcess::startDetached("hyprctl", {"reload"});
    emit changed();
}
