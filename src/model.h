#pragma once

// Everything nightstand decides without a window or a network: what the
// server's text may look like on screen, how a piece becomes paragraphs,
// where a reading place points, and how a failure reads. The same decisions
// as the Omarchy plugin's Model.js, so the desktop reads one way.

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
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

// Match the web reader’s passage and surrounding context.
constexpr int AnchorChars = 1600;
constexpr int ContextChars = 80;

// The shortest passage Noeis keeps.
constexpr int PassageChars = 3;

struct Block {
    QString kind = QStringLiteral("paragraph");  // heading, paragraph, quote, item
    QString text;
    int page = 0;                                // a PDF's page, from 1; 0 elsewhere
};
using Blocks = QList<Block>;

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
QString plain(const QString &html);
QString clip(const QString &text, int length);

Blocks blocksOf(const QString &html);
Blocks capped(Blocks blocks);
Piece pieceFrom(const QJsonObject &article);
QList<Row> readingRows(const QJsonObject &reply);
QString articlePath(const QString &id);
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
    int locate(const QJsonObject &anchor) const;
    QString text;
    QList<qsizetype> starts;
};

QJsonObject placeAt(const Blocks &blocks, int cursor);
int cursorFor(const Blocks &blocks, const QJsonObject &place);

QString problem(int status, const QJsonObject &reply = {});

}
