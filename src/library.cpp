#include "library.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QJsonDocument>
#include <QSqlError>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QUrl>
#include <QUuid>

static QString json(const QJsonObject &object) { return QJsonDocument(object).toJson(QJsonDocument::Compact); }
static QJsonObject object(const QVariant &text) { return QJsonDocument::fromJson(text.toByteArray()).object(); }

Library::Library(Transport *transport, const QString &directory, const QString &scope, QObject *parent)
    : QObject(parent), m_transport(transport), m_alone(!transport->connected()) {
    // What could not be sent is tried again on its own, while it waits.
    m_retry.setSingleShot(true);
    m_retry.setInterval(30000);
    connect(&m_retry, &QTimer::timeout, this, &Library::flush);
    const QString dir = directory.isEmpty() ? defaultDirectory() : directory;
    m_scoped = QDir(dir).filePath(scope);
    QDir().mkpath(m_scoped);
    for (const auto &one : {dir, m_scoped}) QFile::setPermissions(one, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    m_db = QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString());
    m_db.setDatabaseName(m_scoped + "/library.sqlite");
    m_db.open();
    QSqlQuery query(m_db);
    query.prepare("ATTACH ? AS here");
    query.addBindValue(dir + "/held.sqlite");
    query.exec();
    for (const char *statement : {
             "PRAGMA journal_mode=WAL",
             "CREATE TABLE IF NOT EXISTS copies (key TEXT PRIMARY KEY, json TEXT NOT NULL, at INTEGER NOT NULL)",
             "CREATE TABLE IF NOT EXISTS places (key TEXT PRIMARY KEY, cursor INTEGER NOT NULL)",
             "CREATE TABLE IF NOT EXISTS files (sha TEXT PRIMARY KEY, article TEXT NOT NULL)",
             "CREATE TABLE IF NOT EXISTS outbox (seq INTEGER PRIMARY KEY AUTOINCREMENT, kind TEXT NOT NULL,"
             " key TEXT NOT NULL, article TEXT NOT NULL, body TEXT NOT NULL)",
             "CREATE TABLE IF NOT EXISTS here.passages (id TEXT PRIMARY KEY, source TEXT NOT NULL, json TEXT NOT NULL)"})
        query.exec(statement);
    if (!m_alone) hold({}, Lent);
}

Library::~Library() {
    const QString name = m_db.connectionName();
    m_db.close();
    m_db = {};
    QSqlDatabase::removeDatabase(name);
}

QString Library::defaultDirectory() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/nightstand";
}

static QSqlQuery run(const QSqlDatabase &db, const QString &sql, const QVariantList &values = {}) {
    QSqlQuery query(db);
    query.prepare(sql);
    for (const auto &value : values)
        query.addBindValue(value);
    query.exec();
    return query;
}

QJsonObject Library::cached(const QString &key) const {
    auto query = run(m_db, "SELECT json FROM copies WHERE key = ?", {key});
    return query.next() ? object(query.value(0)) : QJsonObject();
}

void Library::cache(const QString &key, const QJsonObject &value) {
    run(m_db, "INSERT OR REPLACE INTO copies (key, json, at) VALUES (?, ?, ?)",
        {key, json(value), QDateTime::currentSecsSinceEpoch()});
}

qint64 Library::age(const QString &key) const {
    auto query = run(m_db, "SELECT at FROM copies WHERE key = ?", {key});
    return QDateTime::currentSecsSinceEpoch() - (query.next() ? query.value(0).toLongLong() : 0);
}

int Library::place(const QString &key) const {
    auto query = run(m_db, "SELECT cursor FROM places WHERE key = ?", {key});
    return query.next() ? query.value(0).toInt() : -1;
}

void Library::stop(const QString &key, const QString &article, const QJsonObject &place, int cursor) {
    m_db.transaction();
    run(m_db, "INSERT OR REPLACE INTO places (key, cursor) VALUES (?, ?)", {key, cursor});
    run(m_db, "DELETE FROM outbox WHERE kind = 'place' AND key = ?", {key});
    m_db.commit();
    if (!place.isEmpty() && !m_alone)
        enqueue("place", key, article, place);
}

// What you keep is then more than the copy of it, which is made again when next asked for.
void Library::keep(const QString &key, const QString &article, const QJsonObject &passage, const QString &title) {
    if (m_alone || key.isEmpty()) {
        QJsonObject here = passage;
        here["articleTitle"] = title;
        hold({here}, key);
        return;
    }
    run(m_db, "UPDATE copies SET at = 0 WHERE key = ?", {Passages});
    enqueue("keep", key, article, passage);
}

// The passage waits for its source, which Noeis takes in once however often it is sent.
void Library::jot(const QString &text, const QString &note, const QString &title) {
    if (m_alone) return keep("", "", {{"text", text}, {"note", note}}, title);
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    keep(id, "", {{"text", text}, {"note", note}});
    enqueue("jot", id, id, {{"captureId", id}, {"text", text}, {"title", title}});
}

void Library::ink(const QString &article, const QJsonObject &connection) {
    enqueue("ink", article, article, {{"key", connection.value("key")}, {"kind", connection.value("kind")}});
}

void Library::strike(const QString &article, const QJsonObject &connection) {
    const QJsonObject to = connection.value("to").toObject();
    enqueue("strike", article, article, {{"key", connection.value("key")}, {"title", to.value("title")}, {"quote", to.value("quote")}});
}

QString Library::articleForFile(const QString &sha) const {
    auto query = run(m_db, "SELECT article FROM files WHERE sha = ?", {sha});
    return query.next() ? query.value(0).toString() : QString();
}

// A file's keeps wait for its upload; once Noeis names the source, they and
// its place go to it.
void Library::fileIsArticle(const QString &sha, const QString &article) {
    m_db.transaction();
    run(m_db, "INSERT OR REPLACE INTO files (sha, article) VALUES (?, ?)", {sha, article});
    run(m_db, "UPDATE outbox SET article = ? WHERE key = ?", {article, "file:" + sha});
    m_db.commit();
    flush();
}

int Library::hold(const QJsonArray &passages, const QString &source) {
    const auto many = [this] {
        auto query = run(m_db, "SELECT COUNT(*) FROM here.passages");
        return query.next() ? query.value(0).toInt() : 0;
    };
    m_db.transaction();
    if (source.startsWith(Notes)) run(m_db, "DELETE FROM here.passages WHERE source = ?", {source});
    const int before = many();
    QSqlQuery put(m_db);
    put.prepare("INSERT INTO here.passages (id, source, json) VALUES (:id, :source, :json) ON CONFLICT (id) DO UPDATE SET"
                " json = json_set(json, '$.note', trim(coalesce(json ->> '$.note', '') || char(10) || (excluded.json ->> '$.note'), char(10)))"
                " WHERE instr(coalesce(json ->> '$.note', ''), excluded.json ->> '$.note') = 0");
    const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    for (const auto &one : passages) {
        QJsonObject passage = one.toObject();
        const QString words = passage.value("articleTitle").toString() + '\0' + passage.value("text").toString();
        const QString id = "here:" + QCryptographicHash::hash(words.toUtf8(), QCryptographicHash::Sha1).toHex();
        passage["_id"] = id;
        if (source != Lent && passage.value("createdAt").toString().isEmpty()) passage["createdAt"] = now;
        put.bindValue(":id", id);
        put.bindValue(":source", source.isNull() ? QString("") : source);
        put.bindValue(":json", json(passage));
        put.exec();
    }
    const int added = many() - before;
    m_db.commit();
    return added;
}

QJsonArray Library::held(const QString &source) const {
    auto query = source.isEmpty() ? run(m_db, "SELECT json FROM here.passages")
                                  : run(m_db, "SELECT json FROM here.passages WHERE source = ?", {source});
    QJsonArray held;
    while (query.next()) held.append(object(query.value(0)));
    return held;
}

// As the CSV Readwise makes, which Noeis takes in by its sources and never twice.
void Library::share(Transport::Done done) {
    if (!done) done = [this](int status, const QJsonObject &reply) { if (status != 200) emit stuck(status, reply); };
    if (!m_transport->connected()) return done(200, {});
    static const QList<QPair<QString, QString>> columns{{"Highlight", "text"}, {"Book Title", "articleTitle"}, {"Book Author", "author"}, {"Note", "note"}, {"Highlighted at", "createdAt"}};
    auto query = run(m_db, "SELECT id, json FROM here.passages WHERE source NOT LIKE ?", {Notes + '%'});
    QStringList sent, rows{""};
    for (const auto &column : columns) rows[0] += column.first + ',';
    while (query.next()) {
        const QJsonObject passage = object(query.value(1));
        QString row;
        for (const auto &column : columns) row += '"' + passage.value(column.second).toString().replace('"', "\"\"") + "\",";
        sent.append(query.value(0).toString());
        rows.append(row);
    }
    if (sent.isEmpty()) return done(200, {});
    auto *file = new QTemporaryFile(QDir::tempPath() + "/noeis-XXXXXX.csv", this);
    if (!file->open() || file->write(rows.join('\n').toUtf8()) < 0 || !file->flush()) {
        file->deleteLater();
        return done(0, {});
    }
    m_transport->upload(file->fileName(), [this, file, sent, done](int status, const QJsonObject &reply) {
        file->deleteLater();
        // Read as anything else, it is not there yet.
        if (status != 200 || reply.value("format") != "readwise") return done(status, reply);
        m_db.transaction();
        for (const auto &id : sent) run(m_db, "DELETE FROM here.passages WHERE id = ?", {id});
        run(m_db, "UPDATE copies SET at = 0 WHERE key = ?", {Passages});
        m_db.commit();
        done(status, reply);
    });
}

int Library::waiting() const {
    auto query = run(m_db, "SELECT COUNT(*) FROM outbox");
    return query.next() ? query.value(0).toInt() : 0;
}

void Library::enqueue(const QString &kind, const QString &key, const QString &article, const QJsonObject &body) {
    run(m_db, "INSERT INTO outbox (kind, key, article, body) VALUES (?, ?, ?, ?)", {kind, key, article, json(body)});
    emit waitingChanged();
    flush();
}

QSqlQuery Library::oldest() const {
    return run(m_db, "SELECT seq, kind, article, body, key FROM outbox WHERE article != '' ORDER BY seq LIMIT 1");
}

// Where each kind of writing goes, by its article.
static QPair<QString, QString> door(const QString &kind, const QString &article) {
    static const QHash<QString, QPair<QString, QString>> doors{
        {"place", {"PUT", "/api/articles/%1/reading-state"}},
        {"keep", {"POST", "/articles/%1/highlights"}},
        {"jot", {"POST", "/api/import/text"}},
        {"ink", {"POST", "/api/added/%1/ink"}},
        {"strike", {"POST", "/api/added/%1/strike"}}};
    const auto found = doors.value(kind);
    return {found.first, found.second.arg(QString::fromUtf8(QUrl::toPercentEncoding(article)))};
}

// One at a time, oldest first. Not reached, a refused connection, a
// permission this desktop does not hold yet, or a server error leaves the
// rest for the next flush; anything else Noeis refuses is let go, so one bad
// passage never holds the others back. A passage is never lost to a Noeis
// that has not caught up with the desktop.
void Library::flush() {
    if (m_flushing || !m_transport->connected())
        return;
    auto query = oldest();
    if (!query.next())
        return;
    const qint64 seq = query.value(0).toLongLong();
    const QString kind = query.value(1).toString(), key = query.value(4).toString();
    const auto [method, path] = door(kind, query.value(2).toString());
    m_flushing = true;
    m_transport->send(method, path, object(query.value(3)), [this, seq, kind, key](int status, const QJsonObject &reply) {
        m_flushing = false;
        if (!status || status == 401 || status == 403 || status == 429 || status >= 500) {
            m_retry.start();
            return emit stuck(status, reply);
        }
        m_db.transaction();
        run(m_db, "DELETE FROM outbox WHERE seq = ?", {seq});
        if (kind == "jot") {
            const QString article = reply.value("article").toObject().value("_id").toString();
            if (article.isEmpty()) run(m_db, "DELETE FROM outbox WHERE key = ?", {key});
            else run(m_db, "UPDATE outbox SET article = ? WHERE key = ?", {article, key});
        }
        m_db.commit();
        emit waitingChanged();
        if (status >= 400)
            emit stuck(status, reply);
        flush();
    });
}

// A transport that answers at once has already answered; Noeis's own deadline
// ends the wait otherwise.
int Library::settle(QJsonObject *refused) {
    if (!m_transport->connected()) return 0;
    int stopped = -1;
    QEventLoop loop;
    connect(this, &Library::stuck, &loop, [&](int status, const QJsonObject &reply) {
        stopped = status;
        if (refused) *refused = reply;
        loop.quit();
    });
    connect(this, &Library::waitingChanged, &loop, [&] { if (!oldest().next()) loop.quit(); });
    flush();
    if (oldest().next() && stopped < 0) loop.exec();
    return stopped;
}
