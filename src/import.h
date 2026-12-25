#pragma once

#include <QJsonArray>
#include <QString>
#include <QVariantList>

// What you kept elsewhere, read into passages: a Kindle's My Clippings.txt,
// the CSV Readwise exports, or a folder of Markdown, as Obsidian has it. The
// same clippings and columns as Noeis's own import (exportFiles.js).
namespace Import {

struct Read {
    QJsonArray passages;
    // Where they are held from; a folder of notes is named, since it changes.
    QString source;
};

// Passages long out of copyright, to try it with.
inline const QString Shelf = QStringLiteral(":/shelf.csv");

bool readable(const QString &path);
Read read(const QString &path);
// What is on this desktop to bring in, each {name, path}: Obsidian's own
// folders, a Kindle that is plugged in, an export just downloaded.
QVariantList nearby();

}
