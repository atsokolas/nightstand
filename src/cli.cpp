#include "cli.h"
#include "model.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>

namespace Cli {

static const QStringList Commands{"next", "keep", "skill"};

bool handles(const QString &command) { return Commands.contains(command); }

static QString tr(const char *text) { return QCoreApplication::translate("Cli", text); }

static void json(QTextStream &out, const QJsonValue &value) {
    out << (value.isObject() ? QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact) : QByteArray("null")) << "\n";
}

static int fail(QTextStream &err, const QString &problem) {
    err << problem << "\n";
    return 1;
}

static int next(bool asJson, Transport &transport, Library &library, QTextStream &out, QTextStream &err) {
    int status = -1;
    QJsonObject reply;
    QEventLoop loop;
    transport.send("GET", Model::ReadingPath, {}, [&](int s, const QJsonObject &r) {
        status = s;
        reply = r;
        loop.quit();
    });
    if (status < 0) loop.exec();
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
    const QStringList positional = parser.positionalArguments();
    const QString article = positional.value(1), text = Model::clip(parser.value("text"), Model::BlockChars);
    if (article.isEmpty() || text.size() < Model::PassageChars)
        return fail(err, QStringLiteral("Usage: nightstand keep <article> --text <passage> [--note <note>] [--page <n>]"));
    QJsonObject passage{{"text", text}};
    if (parser.isSet("note")) passage["note"] = parser.value("note").trimmed().left(Model::BlockChars);
    if (const int page = parser.value("page").toInt(); page > 0) passage["page"] = page;

    int stuck = -1;
    QJsonObject refused;
    QEventLoop loop;
    QObject::connect(&library, &Library::stuck, &loop, [&](int status, const QJsonObject &reply) {
        stuck = status;
        refused = reply;
        loop.quit();
    });
    QObject::connect(&library, &Library::waitingChanged, &loop, [&] { if (!library.waiting()) loop.quit(); });
    library.keep(article, article, passage);
    // A transport that answers at once has already answered; Noeis's own
    // deadline ends the wait otherwise.
    if (library.waiting() && stuck < 0) loop.exec();

    if (stuck > 0)
        return fail(err, Model::problem(stuck, refused));
    const QString state = stuck == 0 ? "queued" : "kept";
    if (asJson) json(out, QJsonObject{{"status", state}});
    else out << (stuck == 0 ? tr("Kept here. It goes to Noeis once Noeis can be reached.") : tr("Kept.")) << "\n";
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
    parser.parse(arguments);
    const QStringList positional = parser.positionalArguments();
    const QString command = positional.value(0);
    const bool asJson = parser.isSet("json");

    if (command == "skill")
        return positional.value(1) == "install" ? installSkill(out, err) : fail(err, QStringLiteral("Usage: nightstand skill install"));
    if (!transport.connected())
        return fail(err, tr("Connect from the Noeis mark on the bar first."));
    if (command == "next") return next(asJson, transport, library, out, err);
    if (command == "keep") return keep(parser, asJson, library, out, err);
    return fail(err, QStringLiteral("Usage: nightstand [open [file] | read <piece> [passage]] | next | keep | skill install"));
}

}
