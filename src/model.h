#pragma once

// Everything nightstand decides without a window or a network: what the
// server's text may look like on screen, how a piece becomes paragraphs,
// where a reading place points, and how a failure reads. The same decisions
// as the Omarchy plugin's Model.js, so the desktop reads one way.

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <QVariantMap>
#include <QVariantList>

namespace Model {

inline const QString ReadingPath = QStringLiteral("/api/library/reading/desktop");
inline const QString App = QStringLiteral("https://www.noeis.io");
inline const QString Api = QStringLiteral("https://note-taker-3-unrg.onrender.com");

// Ceilings on what the server can make the app hold: a request is given up
// after RequestMs, an answer past ReplyBytes is dropped unread, and text is
// clipped before anything shows it.
constexpr int RequestMs = 60000;
constexpr qint64 ReplyBytes = 16 * 1024 * 1024;
constexpr int TitleChars = 300;
constexpr int BlockChars = 20000;
constexpr int MaxBlocks = 10000;
constexpr int QuoteChars = 280;
constexpr int SmallImage = 64;

// Match the web reader’s passage and surrounding context.
constexpr int AnchorChars = 1600;
constexpr int ContextChars = 80;

// The shortest passage Noeis keeps.
constexpr int PassageChars = 3;

struct Block {
    QString kind = QStringLiteral("paragraph");  // heading, paragraph, quote, item, caption, image
    QString text;
    int page = 0;                                // a PDF's page, from 1; 0 elsewhere
    QString html{};                              // the text with its links and emphasis; what an image shows
    QString image{};                             // where an image is fetched from
    double shape = 0;                            // its height over its width, when the piece says
};
using Blocks = QList<Block>;

// Words within a paragraph; none picked is all of it.
struct Span {
    int from = 0, to = 0;
    bool operator==(const Span &other) const { return from == other.from && to == other.to; }
    QString of(const QString &text) const { return to > from ? text.mid(from, to - from) : text; }
};

struct Piece {
    QString title, byline;
    Blocks blocks;
};

struct Row {
    QString id, title, detail;
    int minutes = 0;
    QString webPath;
    bool started = false;
    QVariantMap toMap() const;
};

QString httpsOr(const QString &value, const QString &fallback);
QString clip(const QString &text, int length);
// What a window shows, by its title without the name of its app.
QString shownIn(const QJsonObject &window);
// The words of a text, once each and in order, cut to their first letters so
// that invest, investor and investing are one.
constexpr int StemChars = 6;
QStringList stems(const QString &text);

Blocks blocksOf(const QString &html);
Blocks capped(Blocks blocks);
// A paragraph with the words you keep marked, as <span class="kept">.
QString marked(const Block &block, const QList<Span> &kept);
Piece pieceFrom(const QJsonObject &article);
QList<Row> readingRows(const QJsonObject &reply);
QString articlePath(const QString &id, const QString &passage = {});
// What a piece added to what you keep, as the window shows it and where each
// opens on noeis.io.
QVariantList connections(const QJsonArray &added);
QString connectionPath(const QJsonObject &connection);
// The Library source a file became: the new one, or the one Noeis already held.
QString importedArticle(const QJsonObject &reply);

// A reading place is a paragraph, sent as the server's anchor and found
// again by its text, or by how far through the piece it was.
struct Snapshot {
    explicit Snapshot(const Blocks &blocks);
    int paragraph(qsizetype offset) const;
    qsizetype find(const QJsonObject &anchor) const;
    // The words an anchor quotes, paragraph by paragraph; empty when they are gone.
    QMap<int, Span> spans(const QJsonObject &anchor) const;
    QString text;
    QList<qsizetype> starts;
};

QJsonObject placeAt(const Blocks &blocks, int cursor, Span span = {});
int cursorFor(const Blocks &blocks, const QJsonObject &place);

QString problem(int status, const QJsonObject &reply = {});

}
