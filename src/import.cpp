#include "import.h"
#include "document.h"
#include "library.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStorageInfo>

namespace Import {

constexpr qint64 FileBytes = 64 * 1024 * 1024;
constexpr qint64 HeadBytes = 64 * 1024;
constexpr qint64 NoteBytes = 1024 * 1024;
// Shorter than this, a line of notes is a label or a link.
constexpr int NoteChars = 40;
constexpr int MostNotes = 20000;

static QString contents(const QString &path, qint64 most = FileBytes) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.read(most)).remove(QChar(0xFEFF)).remove('\r') : QString();
}

static const QRegularExpression &clipping() {
    static const QRegularExpression rule(R"((?:^|\n)={10}\s*(?:\n|$))");
    return rule;
}

// ---- Rows of a CSV, whose quoted cells may hold commas, lines and doubled quotes.
static QList<QStringList> rows(const QString &csv) {
    QList<QStringList> rows{{""}};
    bool quoted = false;
    for (qsizetype at = 0; at < csv.size(); ++at) {
        const QChar c = csv[at];
        if (c == '"') {
            if (quoted && at + 1 < csv.size() && csv[at + 1] == '"') rows.last().last() += csv[++at];
            else quoted = !quoted;
        } else if (c == ',' && !quoted) rows.last().append("");
        else if (c == '\n' && !quoted) rows.append({""});
        else rows.last().last() += c;
    }
    return rows;
}

static QJsonArray readwise(const QString &csv) {
    const auto all = rows(csv);
    QHash<QString, int> column;
    for (int at = 0; at < all[0].size(); ++at) column[all[0][at].trimmed().toLower()] = at;
    QJsonArray passages;
    for (const auto &row : all.mid(1)) {
        const auto cell = [&](const char *name) { return row.value(column.value(name, -1)).trimmed(); };
        if (cell("highlight").isEmpty()) continue;
        const auto when = QDateTime::fromString(cell("highlighted at").replace(' ', 'T'), Qt::ISODate);
        passages.append(QJsonObject{{"text", Model::clip(cell("highlight"), Model::BlockChars)}, {"note", cell("note")}, {"articleTitle", cell("book title")},
                                    {"author", cell("book author")}, {"createdAt", when.toUTC().toString(Qt::ISODate)}});
    }
    return passages;
}

// ---- A Kindle adds a clipping when you change one, and writes a note as a
// clipping of its own, at the end of the passage it is about.
static QJsonArray kindle(const QString &clippings) {
    static const QRegularExpression named(R"(^(.*\S)\s*\(([^()]*)\)$)"), where(R"((?:location|loc\.)\s*(\d+)(?:\s*-\s*(\d+))?)", QRegularExpression::CaseInsensitiveOption),
        paged(R"(page\s+(\d+)(?:\s*-\s*(\d+))?)", QRegularExpression::CaseInsensitiveOption), added(R"(added on\s+(?:\w+,\s*)?(.+)$)", QRegularExpression::CaseInsensitiveOption),
        note(R"(\bnote\b)", QRegularExpression::CaseInsensitiveOption);
    struct Clipping { QJsonObject passage; int from, to; };
    QHash<QString, QList<Clipping>> books;
    QStringList order;
    QList<QPair<QString, Clipping>> notes;
    for (const QString &raw : clippings.split(clipping())) {
        const QStringList lines = raw.trimmed().split('\n');
        const QString text = QStringList(lines.mid(2)).join('\n').trimmed(), about = lines.value(1);
        if (text.isEmpty() || about.contains("bookmark", Qt::CaseInsensitive)) continue;
        const QString book = lines[0].simplified();
        const auto title = named.match(book);
        const auto page = paged.match(about), at = where.match(about).hasMatch() ? where.match(about) : page;
        const int from = at.captured(1).toInt();
        // Older Kindles shorten the end: 1702-05 is 1702 to 1705.
        const QString end = at.captured(2);
        const int to = end.isEmpty() ? from : (at.captured(1).chopped(qMin(end.size(), at.captured(1).size())) + end).toInt();
        QString day = added.match(about).captured(1).simplified().remove(QRegularExpression(",(?= \\d+:)"));
        QDateTime when;
        for (const char *format : {"MMMM d, yyyy h:mm:ss AP", "MMMM d, yyyy h:mm AP", "d MMMM yyyy HH:mm:ss", "MMMM d, yyyy HH:mm:ss"})
            if (!when.isValid()) when = QLocale::c().toDateTime(day, format);
        const Clipping one{{{"text", Model::clip(text, Model::BlockChars)}, {"note", ""}, {"articleTitle", title.hasMatch() ? title.captured(1) : book},
                            {"author", title.captured(2)}, {"page", page.captured(1).toInt()}, {"createdAt", when.toUTC().toString(Qt::ISODate)}}, from, to};
        if (note.match(about).hasMatch()) {
            notes.append({book, one});
            continue;
        }
        if (!books.contains(book)) order.append(book);
        books[book].removeIf([&](const Clipping &earlier) {
            const QString was = earlier.passage.value("text").toString().simplified(), is = text.simplified();
            return was == is || (from && earlier.from <= to && from <= earlier.to && (is.contains(was) || was.contains(is)));
        });
        books[book].append(one);
    }
    for (const auto &[book, said] : std::as_const(notes)) {
        auto &passages = books[book];
        const auto home = std::find_if(passages.rbegin(), passages.rend(), [&, at = said.from](const Clipping &one) { return at && one.from <= at && at <= one.to + 1; });
        if (home != passages.rend()) home->passage["note"] = (home->passage.value("note").toString() + '\n' + said.passage.value("text").toString()).trimmed();
    }
    QJsonArray all;
    for (const auto &book : std::as_const(order))
        for (const auto &one : std::as_const(books[book])) all.append(one.passage);
    return all;
}

// ---- Each paragraph and each item of a note, in its words alone.
static QJsonArray notes(const QString &folder) {
    static const QRegularExpression front(R"(^---\n.*?\n---\n)", QRegularExpression::DotMatchesEverythingOption), code(R"((?s)```.*?```)"),
        embedded(R"(!\[\[[^\]]*\]\]|!\[[^\]]*\]\([^)]*\))"), wiki(R"(\[\[(?:[^\]|]*\|)?([^\]]*)\]\])"), link(R"(\[([^\]]*)\]\([^)]*\))"), marks(R"(\*\*|__|==|`)"), item(R"(\n\s*(?:[-*+]|\d+[.)])\s+)");
    QJsonArray passages;
    QDirIterator files(folder, {"*.md", "*.markdown"}, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);  // hidden folders are passed over
    while (files.hasNext() && passages.size() < MostNotes) {
        const QFileInfo file = files.nextFileInfo();
        const QString text = contents(file.filePath(), NoteBytes).remove(front).remove(code).remove(embedded).replace(wiki, "\\1").replace(link, "\\1").remove(marks).replace(item, "\n\n");
        for (const auto &block : Document::markdownBlocks(text))
            if (block.kind != "heading" && block.text.size() >= NoteChars)
                passages.append(QJsonObject{{"text", block.text}, {"note", ""}, {"articleTitle", file.completeBaseName()}, {"file", file.filePath()},
                                            {"createdAt", file.lastModified().toUTC().toString(Qt::ISODate)}});
    }
    return passages;
}

static bool isKindle(const QString &path) { return path.endsWith(".txt", Qt::CaseInsensitive) && contents(path, HeadBytes).contains(clipping()); }
static bool isReadwise(const QString &path) { return path.endsWith(".csv", Qt::CaseInsensitive) && rows(contents(path, HeadBytes))[0].contains("Highlight"); }

bool readable(const QString &path) { return QFileInfo(path).isDir() || isKindle(path) || isReadwise(path); }

Read read(const QString &path) {
    if (QFileInfo(path).isDir()) return {notes(path), Library::Notes + QFileInfo(path).canonicalFilePath()};
    if (isKindle(path)) return {kindle(contents(path)), {}};
    return {isReadwise(path) ? readwise(contents(path)) : QJsonArray(), path == Shelf ? Library::Lent : QString()};
}

QVariantList nearby() {
    QVariantList found;
    const auto add = [&](const QString &name, const QString &path) { if (QFileInfo::exists(path)) found.append(QVariantMap{{"name", name}, {"path", path}}); };
    const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    const auto vaults = QJsonDocument::fromJson(contents(config + "/obsidian/obsidian.json").toUtf8()).object().value("vaults").toObject();
    for (const auto &vault : vaults) {
        const QString path = vault.toObject().value("path").toString();
        add("Obsidian · " + QFileInfo(path).fileName(), path);
    }
    for (const auto &drive : QStorageInfo::mountedVolumes())
        if (drive.rootPath().startsWith("/run/media/")) add("Kindle", drive.rootPath() + "/documents/My Clippings.txt");
    const QDir downloads(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    for (const auto &file : downloads.entryInfoList({"My Clippings*.txt", "readwise*.csv"}, QDir::Files, QDir::Time))
        if (readable(file.filePath())) add((file.suffix() == "csv" ? "Readwise · " : "Kindle · ") + file.fileName(), file.filePath());
    return found;
}

}
