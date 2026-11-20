#pragma once

#include "filepicker.h"
#include "library.h"
#include "model.h"
#include "transport.h"

#include <QObject>
#include <QTimer>
#include <QVariantList>

// The window's one job: read what waits on your nightstand, or a book from
// this machine, a paragraph at a time, and keep the passages worth keeping.
// Where you stop is remembered here and on Noeis, so the web and the iPad
// open at the same paragraph.
class Reader : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList rows READ rows NOTIFY rowsChanged)
    Q_PROPERTY(int index READ index NOTIFY pieceChanged)
    Q_PROPERTY(QString title READ title NOTIFY pieceChanged)
    Q_PROPERTY(QString byline READ byline NOTIFY pieceChanged)
    Q_PROPERTY(QVariantList blocks READ blocks NOTIFY pieceChanged)
    Q_PROPERTY(QVariantList kept READ kept NOTIFY keptChanged)
    Q_PROPERTY(int cursor READ cursor NOTIFY cursorChanged)
    Q_PROPERTY(QString line READ line NOTIFY lineChanged)

public:
    Reader(Transport *transport, Library *library, FilePicker *picker = nullptr, QObject *parent = nullptr);

    QVariantList rows() const;
    int index() const { return m_index; }
    QString title() const { return m_piece.title; }
    QString byline() const { return m_piece.byline; }
    QVariantList blocks() const;
    QVariantList kept() const;
    int cursor() const { return m_cursor; }
    QString line() const { return m_line; }

    // The nightstand, from the copy kept here at once, then from Noeis.
    Q_INVOKABLE void start();
    // A file from this machine, read here and brought into your Library.
    Q_INVOKABLE void openFile(const QString &path);
    // The desktop's file chooser, for a book to open.
    Q_INVOKABLE void choose();
    Q_INVOKABLE void select(int index);
    Q_INVOKABLE void step(int by);
    Q_INVOKABLE void turn(int by);
    Q_INVOKABLE void keep(const QString &note = {});
    // The piece on noeis.io, or with a room's number (1–5), that room.
    Q_INVOKABLE void visit(int room = 0);
    // Where you are is written down now, as on quitting or turning the page.
    Q_INVOKABLE void stopHere();

signals:
    void rowsChanged();
    void pieceChanged();
    void cursorChanged();
    void keptChanged();
    void lineChanged();

private:
    struct Entry {
        QString key, article, file;
        Model::Row row;
    };

    const Entry *current() const;
    int find(const QString &key) const;
    void load();
    void show(const Model::Piece &piece, const QJsonObject &article);
    void resume(int seq);
    void upload(const QString &sha, const QString &file);
    void prefetch(int from);
    void setCursor(int cursor);
    void setLine(const QString &line);
    void nightstandFrom(const QJsonObject &reply);

    Transport *m_transport;
    Library *m_library;
    FilePicker *m_picker;
    QList<Entry> m_files, m_nightstand;
    QList<Entry> entries() const { return m_files + m_nightstand; }
    int m_index = 0;
    int m_seq = 0;
    QString m_shown;
    Model::Piece m_piece;
    QStringList m_passages;
    int m_cursor = 0;
    QString m_line;
    QTimer m_stopping;
};
