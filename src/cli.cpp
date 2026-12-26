#include "cli.h"
#include "evening.h"
#include "import.h"
#include "model.h"
#include "recall.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>

namespace Cli {

bool handles(const QStringList &arguments) {
    static const QStringList commands{"next", "keep", "gather", "import", "fortune", "skill"};
    // An option is never a file to open, so it is answered here too.
    return commands.contains(arguments.value(0)) || arguments.value(0).startsWith('-') || (arguments.value(0) == "recall" && arguments.contains("--json"));
}

static QString tr(const char *text) { return QCoreApplication::translate("Cli", text); }

static void json(QTextStream &out, const QJsonValue &value) {
    out << (value.isObject() ? QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact) : QByteArray("null")) << "\n";
}

static int fail(QTextStream &err, const QString &problem) {
    err << problem << "\n";
    return 1;
}

static int next(bool asJson, Transport &transport, Library &library, QTextStream &out, QTextStream &err) {
    if (!transport.connected()) return fail(err, tr("Connect from the Noeis mark on the bar first."));
    auto [status, reply] = Transport::awaited([&](Transport::Done done) { transport.send("GET", Model::ReadingPath, {}, done); });
    if (status == 200)
        library.cache("reading", reply);
    else if (status == 0 && !library.cached("reading").isEmpty())
        reply = library.cached("reading");
    else
        return fail(err, Model::problem(status, reply));

    const auto rows = Model::readingRows(reply);
    if (rows.isEmpty()) {
        if (asJson) json(out, QJsonValue::Null);
        else out << tr("Your reading list is empty. Choose an article in your Inbox.") << "\n";
        return 0;
    }
    const auto &row = rows.first();
    const QString url = Model::httpsOr(qEnvironmentVariable("NOEIS_APP_URL"), Model::App) + (row.webPath.isEmpty() ? Model::articlePath(row.id) : row.webPath);
    if (asJson)
        json(out, QJsonObject{{"id", row.id}, {"title", row.title}, {"detail", row.detail}, {"minutes", row.minutes}, {"url", url}});
    else
        out << QStringList{row.title, row.detail, row.minutes ? (row.started ? tr("%1 min left") : tr("%1 min")).arg(row.minutes) : QString()}.filter(QRegularExpression(".")).join("  ·  ")
            << "\n" << url << "\n";
    return 0;
}

// Kept through the outbox, as the window keeps, so a passage that cannot be
// sent now is sent later rather than lost.
static int keep(const QCommandLineParser &parser, bool asJson, Library &library, QTextStream &out, QTextStream &err) {
    if (library.alone()) return fail(err, tr("Connect from the Noeis mark on the bar first."));
    const QStringList positional = parser.positionalArguments();
    const QString article = positional.value(1), text = Model::clip(parser.value("text"), Model::BlockChars);
    if (article.isEmpty() || text.size() < Model::PassageChars)
        return fail(err, QStringLiteral("Usage: nightstand keep <article> --text <passage> [--note <note>] [--page <n>]"));
    QJsonObject passage{{"text", text}};
    if (parser.isSet("note")) passage["note"] = parser.value("note").trimmed().left(Model::BlockChars);
    if (const int page = parser.value("page").toInt(); page > 0) passage["page"] = page;

    QJsonObject refused;
    library.keep(article, article, passage);
    const int stuck = library.settle(&refused);

    if (stuck > 0)
        return fail(err, Model::problem(stuck, refused));
    const QString state = stuck == 0 ? "queued" : "kept";
    if (asJson) json(out, QJsonObject{{"status", state}});
    else out << (stuck == 0 ? tr("Kept here. It goes to Noeis once Noeis can be reached.") : tr("Kept.")) << "\n";
    return 0;
}

// Answered from the copy kept here, however old, since the window and what you
// keep renew it; only the first time, or after a day, is Noeis waited for.
static int recall(const QString &words, Transport &transport, Library &library, QTextStream &out, QTextStream &err) {
    if (words.isEmpty()) return fail(err, QStringLiteral("Usage: nightstand recall --json <words>"));
    constexpr int StaleSecs = 24 * 60 * 60;
    Recall recall(&transport, &library);
    if (library.age(Library::Passages) > StaleSecs) recall.renew();
    recall.ask(words);
    QJsonArray passages;
    for (const auto &found : recall.found()) {
        QJsonObject passage = QJsonObject::fromVariantMap(found.toMap());
        if (!passage.value("article").toString().isEmpty()) passage["url"] = Model::httpsOr(qEnvironmentVariable("NOEIS_APP_URL"), Model::App) + Model::articlePath(passage.value("article").toString(), passage.value("id").toString());
        passages.append(passage);
    }
    if (!recall.ready()) return fail(err, Model::problem(0));
    json(out, QJsonObject{{"passages", passages}});
    return 0;
}

// Tonight's five minutes, made ready ahead of time, with the line that offers them.
static int gather(Transport &transport, Library &library, QTextStream &out) {
    Recall recall(&transport, &library);
    recall.renew();
    Evening evening(&library);
    evening.gather(transport, recall);
    if (evening.card().isEmpty()) return 1;
    out << tr("Five minutes with what you keep") << "\n";
    return 0;
}

// What you kept elsewhere, held here, and in the Library too when connected.
static int import(const QString &path, Library &library, QTextStream &out, QTextStream &err) {
    if (path.isEmpty()) {
        for (const auto &one : Import::nearby()) out << one.toMap().value("name").toString() << "\t" << one.toMap().value("path").toString() << "\n";
        return 0;
    }
    const auto read = Import::read(path);
    if (read.passages.isEmpty()) return fail(err, tr("Nothing to keep was found there."));
    out << tr("Brought in: %1").arg(library.hold(read.passages, read.source)) << "\n";
    if (const auto [status, reply] = Transport::awaited([&](Transport::Done done) { library.share(done); }); status != 200) return fail(err, Model::problem(status, reply));
    return 0;
}

// One passage you keep, by chance, for a terminal to open with; from the shelf
// that is lent until you keep any.
static int fortune(const Library &library, QTextStream &out) {
    QJsonArray passages = library.cached(Library::Passages).value("items").toArray();
    for (const auto &held : library.held()) passages.append(held);
    if (passages.isEmpty()) passages = Import::read(Import::Shelf).passages;
    out << Recall::quote(Recall::shown(passages[QRandomGenerator::global()->bounded(passages.size())].toObject())) << "\n";
    return 0;
}

static int installSkill(QTextStream &out, QTextStream &err) {
    QFile skill(":/skill/SKILL.md");
    const QString path = QDir::homePath() + "/.claude/skills/nightstand/SKILL.md";
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!skill.open(QIODevice::ReadOnly) || !file.open(QIODevice::WriteOnly) || file.write(skill.readAll()) < 0 || !file.commit())
        return fail(err, tr("The skill could not be written to %1.").arg(path));
    out << path << "\n";
    return 0;
}

int run(const QStringList &arguments, Transport &transport, Library &library, QTextStream &out, QTextStream &err) {
    QCommandLineParser parser;
    parser.addOptions({{"json", "Answer as JSON."},
                       {"text", "The passage to keep.", "text"},
                       {"note", "A note beside it.", "note"},
                       {"page", "The page it is on.", "page"}});
    parser.addVersionOption();
    parser.addHelpOption();
    parser.parse(arguments);
    const QStringList positional = parser.positionalArguments();
    const QString command = positional.value(0);
    const bool asJson = parser.isSet("json");

    if (parser.isSet("version")) {
        out << QCoreApplication::applicationName() << " " << QCoreApplication::applicationVersion() << "\n";
        return 0;
    }
    if (command == "skill")
        return positional.value(1) == "install" ? installSkill(out, err) : fail(err, QStringLiteral("Usage: nightstand skill install"));
    if (command == "next") return next(asJson, transport, library, out, err);
    if (command == "recall") return recall(positional.mid(1).join(' '), transport, library, out, err);
    if (command == "import") return import(positional.value(1), library, out, err);
    if (command == "fortune") return fortune(library, out);
    if (command == "gather") return gather(transport, library, out);
    if (command == "keep") return keep(parser, asJson, library, out, err);
    const QString usage = QStringLiteral("Usage: nightstand [open [file] | read <piece> [passage] | desk | quiet | evening | recall [words]] | next | keep | gather | import [path] | fortune | skill install");
    if (!parser.isSet("help")) return fail(err, usage);
    out << usage << "\n";
    return 0;
}

}
