#pragma once

#include "filepicker.h"
#include "library.h"
#include "model.h"
#include "transport.h"

#include <QObject>
#include <QTimer>
#include <QVariantList>

// The window's one job: read what waits in Reading, or a book from
// this machine, a paragraph at a time, keep the passages worth keeping, and see what it
// added at the end.
// Where you stop is remembered here and on Noeis, so the web and the iPad
// open at the same paragraph.
class Reader : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList rows READ rows NOTIFY rowsChanged)
    Q_PROPERTY(int index READ index NOTIFY pieceChanged)
    Q_PROPERTY(QString title READ title NOTIFY pieceChanged)
    Q_PROPERTY(QString byline READ byline NOTIFY pieceChanged)
    Q_PROPERTY(QVariantList blocks READ blocks NOTIFY pieceChanged)
    Q_PROPERTY(int length READ length NOTIFY pieceChanged)
    Q_PROPERTY(QVariantList kept READ kept NOTIFY keptChanged)
    Q_PROPERTY(int words READ words NOTIFY pieceChanged)
    Q_PROPERTY(QVariantList added READ added NOTIFY addedChanged)
    Q_PROPERTY(int cursor READ cursor NOTIFY cursorChanged)
    Q_PROPERTY(int pickedFrom READ pickedFrom NOTIFY pickedChanged)
    Q_PROPERTY(int pickedTo READ pickedTo NOTIFY pickedChanged)
    Q_PROPERTY(QString view READ view NOTIFY viewChanged)
    Q_PROPERTY(QString line READ line NOTIFY lineChanged)
    Q_PROPERTY(bool borrowed READ borrowed NOTIFY borrowedChanged)
    Q_PROPERTY(bool noting READ noting WRITE setNoting NOTIFY notingChanged)
    Q_PROPERTY(QString wall READ wall NOTIFY wallChanged)

public:
    Reader(Transport *transport, Library *library, FilePicker *picker = nullptr, QObject *parent = nullptr);

    QVariantList rows() const;
    int index() const { return m_index; }
    int length() const { return int(m_piece.blocks.size()); }
    QString title() const { return m_piece.title; }
    QString byline() const { return m_piece.byline; }
    QVariantList blocks() const;
    QVariantList kept() const;
    int words() const { return m_words; }
    // A paragraph's words, linked, emphasised and marked where you keep them.
    Q_INVOKABLE QString html(int block) const;
    // How far through the piece `part` of a paragraph is, from 0 to 1, by its
    // letters, and the paragraph that far through.
    Q_INVOKABLE double through(int block, double part = 0) const;
    Q_INVOKABLE int blockAt(double through) const;
    // What it added, walked to after the last paragraph; in pencil until inked.
    QVariantList added() const { return Model::connections(m_added); }
    int cursor() const { return m_cursor; }
    // The words picked in the paragraph you are on, by mouse, by sentence or by
    // finding them; keeping keeps these.
    int pickedFrom() const { return m_picked.from; }
    int pickedTo() const { return m_picked.to; }
    bool noting() const { return m_noting; }
    void setNoting(bool value);
    QString line() const { return m_line; }
    // The view you hold that the passage just kept may bear on, as you put it.
    QString view() const { return m_asking < 0 ? QString() : m_views[m_asking].toObject().value("held").toString(); }
    Q_INVOKABLE void nextView();
    Q_INVOKABLE void bear(bool supports);
    // What you hang on the wall at noeis.io, by its name there: '' for a plain
    // wall, a painting, or 'landscape/style' for a sky.
    QString wall() const { return m_wall; }

    // Reading, from the copy kept here at once, then from Noeis.
    Q_INVOKABLE void start();
    Q_INVOKABLE void refreshReading();
    // A file from this machine, read here and brought into your Library; or
    // what you kept elsewhere, as Import reads it.
    Q_INVOKABLE void openFile(const QString &path);
    // A shelf to try it with, until you have your own.
    bool borrowed() const { return !m_library->held(Library::Lent).isEmpty(); }
    Q_INVOKABLE void borrow(bool lent);
    // Nothing open, as when it began.
    Q_INVOKABLE void shut();
    // A piece by its id, at a passage you kept if one is named.
    Q_INVOKABLE bool openPiece(const QString &article, const QString &passage = {});
    // The desktop's file chooser, for a book to open.
    Q_INVOKABLE void choose();
    Q_INVOKABLE void select(int index, const QString &passage = {});
    // A piece of Noeis's in its room, and a file of yours here.
    Q_INVOKABLE void open(int index);
    // The page held beside what you read, what is beside it, and what it asks,
    // which is what you keep is looked through for while it is laid.
    Q_INVOKABLE QJsonObject desk() const;
    Q_INVOKABLE void setDesk(const QString &path, const QString &beside, bool laid);
    // The first piece that waits; false when none does.
    Q_INVOKABLE bool next();
    // Whether what is open here is a file of yours.
    Q_INVOKABLE bool mine() const { return current() && !current()->file.isEmpty(); }
    Q_INVOKABLE void step(int by);
    // The paragraph you are reading now, by key or by scrolling to it.
    Q_INVOKABLE void moveTo(int cursor);
    Q_INVOKABLE void pick(int from, int to);
    Q_INVOKABLE void pickSentence();
    // To the next place these words stand, or the one before; which of how many.
    Q_INVOKABLE QString seek(const QString &words, int by);
    Q_INVOKABLE void turn(int by);
    Q_INVOKABLE void keep(const QString &note = {});
    Q_INVOKABLE void ink();
    Q_INVOKABLE void strike();
    // Where the piece, or the connection you are on, is on noeis.io.
    Q_INVOKABLE QString path() const;
    // Where you are is written down now, as on quitting or turning the page.
    Q_INVOKABLE void stopHere();
    // The wall, from the copy kept here at once, then from Noeis.
    Q_INVOKABLE void readWall();

signals:
    void visit(const QString &path);
    void rowsChanged();
    void pieceChanged();
    void cursorChanged();
    void pickedChanged();
    void keptChanged();
    void addedChanged();
    void notingChanged();
    void lineChanged();
    void borrowedChanged();
    void viewChanged();
    void wallChanged();

private:
    struct Entry {
        QString key, article, file;
        Model::Row row;
    };

    const Entry *current() const;
    int find(const QString &key) const;
    void load();
    void show(const Model::Piece &piece);
    void resume(int seq, const QString &article);
    void applyMarks();
    void ask(int seq, const QString &article);
    void setAdded(const QJsonArray &added);
    int connection() const;
    void readViews();
    void askView(int view);
    void bringIn(const QString &path);
    void upload(const QString &sha, const QString &file);
    void prefetch(int from, int seq);
    void setCursor(int cursor);
    void setLine(const QString &line);
    void setWall(const QJsonObject &settings);
    void readingFrom(const QJsonObject &reply);

    Transport *m_transport;
    Library *m_library;
    FilePicker *m_picker;
    // What you opened yourself, then what waits.
    QList<Entry> m_opened, m_reading;
    QList<Entry> entries() const { return m_opened + m_reading; }
    bool m_noting = false;
    int m_index = -1;
    int m_seq = 0;
    int m_readingSeq = 0;
    QString m_shown;
    Model::Piece m_piece;
    QJsonArray m_marks;
    Model::Snapshot m_text{{}};
    int m_words = 0;
    // The words kept in each paragraph: as Noeis has them, and from here since it opened.
    QMap<int, QList<Model::Span>> m_kept, m_local;
    QJsonObject m_place;
    bool m_moved = false, m_dirty = false;
    QString m_passage;
    QJsonArray m_added;
    int m_cursor = 0;
    // Your views, those that share most words with the passage just kept first,
    // and the one asked about.
    QJsonArray m_views;
    int m_asking = -1;
    Model::Span m_picked;
    QString m_line;
    QString m_wall;
    QTimer m_stopping;
};
