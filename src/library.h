#pragma once

#include "transport.h"

#include <QJsonObject>
#include <QObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTimer>

// What this desktop holds of Noeis, in one SQLite file: the pieces it has read
// (so they open offline), where you stopped in each, which local files are
// which Library sources, and an outbox of what you kept, inked or struck and
// where you stopped, sent in order whenever Noeis can be reached. Each write is one
// transaction, so a crash leaves the file whole.
class Library : public QObject {
    Q_OBJECT
    Q_PROPERTY(int waiting READ waiting NOTIFY waitingChanged)

public:
    explicit Library(Transport *transport, const QString &directory = {}, QObject *parent = nullptr);
    ~Library() override;

    static QString defaultDirectory();

    // Copies, keyed "nightstand" or by a piece's key; and every passage you keep.
    inline static const QString Passages = QStringLiteral("passages");
    QJsonObject cached(const QString &key) const;
    void cache(const QString &key, const QJsonObject &value);
    // How many seconds ago a copy was made; one there is not is as old as can be.
    qint64 age(const QString &key) const;

    int place(const QString &key) const;
    // Stops here, and tells Noeis when the piece is a Library source. Only the
    // latest place for a piece waits to be sent.
    void stop(const QString &key, const QString &article, const QJsonObject &place, int cursor);
    // A passage to keep; `article` may be empty while its file is uploading.
    void keep(const QString &key, const QString &article, const QJsonObject &passage);
    // Words from any app, into the Library as a source of their own, kept there with why.
    void jot(const QString &text, const QString &note, const QString &title);
    // A connection the piece made, inked or struck.
    void ink(const QString &article, const QJsonObject &connection);
    void strike(const QString &article, const QJsonObject &connection);

    QString articleForFile(const QString &sha) const;
    void fileIsArticle(const QString &sha, const QString &article);

    int waiting() const;
    void flush();
    // Waits until all of it is sent, or something stops it: that status, or -1.
    int settle(QJsonObject *refused = nullptr);

signals:
    void waitingChanged();
    // The outbox stopped short: not reached, or Noeis refused something.
    void stuck(int status, const QJsonObject &reply);

private:
    // The oldest that can be sent; what waits for its source to be named cannot.
    QSqlQuery oldest() const;
    void enqueue(const QString &kind, const QString &key, const QString &article, const QJsonObject &body);

    Transport *m_transport;
    QSqlDatabase m_db;
    bool m_flushing = false;
    QTimer m_retry;
};
