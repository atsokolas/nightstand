#include "library.h"

#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>

static QString json(const QJsonObject &object) { return QJsonDocument(object).toJson(QJsonDocument::Compact); }
static QJsonObject object(const QVariant &text) { return QJsonDocument::fromJson(text.toByteArray()).object(); }

Library::Library(Transport *transport, const QString &directory, QObject *parent)
    : QObject(parent), m_transport(transport) {
    // What could not be sent is tried again on its own, while it waits.
    m_retry.setSingleShot(true);
    m_retry.setInterval(30000);
    connect(&m_retry, &QTimer::timeout, this, &Library::flush);
    const QString dir = directory.isEmpty() ? defaultDirectory() : directory;
    QDir().mkpath(dir);
    QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    m_db = QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString());
    m_db.setDatabaseName(dir + "/library.sqlite");
    m_db.open();
    QSqlQuery query(m_db);
    for (const char *statement : {
             "PRAGMA journal_mode=WAL",
             "CREATE TABLE IF NOT EXISTS copies (key TEXT PRIMARY KEY, json TEXT NOT NULL, at INTEGER NOT NULL)",
             "CREATE TABLE IF NOT EXISTS places (key TEXT PRIMARY KEY, cursor INTEGER NOT NULL)",
             "CREATE TABLE IF NOT EXISTS files (sha TEXT PRIMARY KEY, article TEXT NOT NULL)",
             "CREATE TABLE IF NOT EXISTS outbox (seq INTEGER PRIMARY KEY AUTOINCREMENT, kind TEXT NOT NULL,"
             " key TEXT NOT NULL, article TEXT NOT NULL, body TEXT NOT NULL)"})
        query.exec(statement);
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

int Library::place(const QString &key) const {
    auto query = run(m_db, "SELECT cursor FROM places WHERE key = ?", {key});
    return query.next() ? query.value(0).toInt() : -1;
}

void Library::stop(const QString &key, const QString &article, const QJsonObject &place, int cursor) {
    m_db.transaction();
    run(m_db, "INSERT OR REPLACE INTO places (key, cursor) VALUES (?, ?)", {key, cursor});
    run(m_db, "DELETE FROM outbox WHERE kind = 'place' AND key = ?", {key});
    m_db.commit();
    if (!place.isEmpty())
        enqueue("place", key, article, place);
}

void Library::keep(const QString &key, const QString &article, const QJsonObject &passage) {
    enqueue("keep", key, article, passage);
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

int Library::waiting() const {
    auto query = run(m_db, "SELECT COUNT(*) FROM outbox");
    return query.next() ? query.value(0).toInt() : 0;
}

void Library::enqueue(const QString &kind, const QString &key, const QString &article, const QJsonObject &body) {
    run(m_db, "INSERT INTO outbox (kind, key, article, body) VALUES (?, ?, ?, ?)", {kind, key, article, json(body)});
    emit waitingChanged();
    flush();
}

// One at a time, oldest first. Not reached, a refused connection, a
// permission this desktop does not hold yet, or a server error leaves the
// rest for the next flush; anything else Noeis refuses is let go, so one bad
// passage never holds the others back. A passage is never lost to a Noeis
// that has not caught up with the desktop.
void Library::flush() {
    if (m_flushing || !m_transport->connected())
        return;
    auto query = run(m_db, "SELECT seq, kind, article, body FROM outbox WHERE article != '' ORDER BY seq LIMIT 1");
    if (!query.next())
        return;
    const qint64 seq = query.value(0).toLongLong();
    const QString article = QString::fromUtf8(QUrl::toPercentEncoding(query.value(2).toString()));
    const bool place = query.value(1).toString() == "place";
    m_flushing = true;
    m_transport->send(place ? "PUT" : "POST",
                      place ? "/api/articles/" + article + "/reading-state" : "/articles/" + article + "/highlights",
                      object(query.value(3)), [this, seq](int status, const QJsonObject &reply) {
        m_flushing = false;
        if (!status || status == 401 || status == 403 || status == 429 || status >= 500) {
            m_retry.start();
            return emit stuck(status, reply);
        }
        run(m_db, "DELETE FROM outbox WHERE seq = ?", {seq});
        emit waitingChanged();
        if (status >= 400)
            emit stuck(status, reply);
        flush();
    });
}
