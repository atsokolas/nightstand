#include "model.h"

#include <QCoreApplication>
#include <QHash>
#include <QRegularExpression>
#include <QUrl>

namespace Model {

static QString tr(const char *text) { return QCoreApplication::translate("Model", text); }

// A server named in the environment is used only over https.
QString httpsOr(const QString &value, const QString &fallback) {
    QString url = value.trimmed();
    while (url.endsWith('/'))
        url.chop(1);
    static const QRegularExpression https(R"(^https://[^\s/?#]+([/?#]\S*)?$)", QRegularExpression::CaseInsensitiveOption);
    return https.match(url).hasMatch() ? url : fallback;
}

// Text out of stored HTML: the tags gone, the entities a reader meets decoded.
QString plain(const QString &html) {
    static const QHash<QString, QString> entities{
        {"amp", "&"}, {"lt", "<"}, {"gt", ">"}, {"quot", "\""}, {"apos", "'"}, {"nbsp", " "},
        {"rsquo", "’"}, {"lsquo", "‘"}, {"rdquo", "”"}, {"ldquo", "“"}, {"mdash", "—"},
        {"ndash", "–"}, {"hellip", "…"}};
    static const QRegularExpression tag("<[^>]*>"), entity("&(#x?[0-9a-f]+|[a-z]+);", QRegularExpression::CaseInsensitiveOption);
    const QString text = QString(html).replace(tag, " ");
    QString out;
    qsizetype at = 0;
    for (auto it = entity.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        const QString name = match.captured(1);
        QString decoded = entities.value(name.toLower(), match.captured());
        if (name.startsWith('#')) {
            bool ok = false;
            const uint code = name.startsWith("#x", Qt::CaseInsensitive) ? name.mid(2).toUInt(&ok, 16) : name.mid(1).toUInt(&ok);
            decoded = ok && code && code <= 0x10FFFF ? QString::fromUcs4(reinterpret_cast<const char32_t *>(&code), 1) : match.captured();
        }
        out += text.mid(at, match.capturedStart() - at) + decoded;
        at = match.capturedEnd();
    }
    return out + text.mid(at);
}

// Text as the window may show it: control and direction-override characters
// gone, whitespace single, at most `length`.
QString clip(const QString &text, int length) {
    static const QRegularExpression controls(R"([\x{0000}-\x{001f}\x{007f}-\x{009f}\x{202a}-\x{202e}\x{2066}-\x{2069}])"),
        space(R"(\s+)"), partial(R"(\s+\S*$)");
    const QString flat = QString(text).replace(controls, " ").replace(space, " ").trimmed();
    return flat.size() > length ? flat.left(length).remove(partial) + "…" : flat;
}

// A piece as the window shows it: headings, paragraphs, quotes and list
// items, in order. Block tags become breaks marked with their kind; stored
// plain text splits on its blank lines.
Blocks blocksOf(const QString &html) {
    using RE = QRegularExpression;
    static const RE dropped(R"(<(script|style|figure|nav|aside)\b[\s\S]*?</\1>)", RE::CaseInsensitiveOption),
        heading(R"(<h[1-6]\b[^>]*>)", RE::CaseInsensitiveOption),
        quote(R"(<blockquote\b[^>]*>)", RE::CaseInsensitiveOption),
        item(R"(<li\b[^>]*>)", RE::CaseInsensitiveOption),
        breaks(R"(</?(p|div|section|article|h[1-6]|blockquote|li|ul|ol|pre|tr|table)\b[^>]*>|<br\s*/?>)", RE::CaseInsensitiveOption),
        blank(R"(\n\s*\n)"), mark("\x01([hql])");
    static const QHash<QString, QString> kinds{{"h", "heading"}, {"q", "quote"}, {"l", "item"}};
    const QString marked = QString(html)
        .remove(dropped)
        .replace(heading, "\n\n\x01h")
        .replace(quote, "\n\n\x01q")
        .replace(item, "\n\n\x01l")
        .replace(breaks, "\n\n");
    // A mark left alone (<blockquote><p>…) passes its kind to the text after it.
    Blocks blocks;
    QString pending;
    for (const QString &part : plain(marked).split(blank)) {
        const auto found = mark.match(part);
        const QString text = clip(QString(part).remove(mark), BlockChars);
        if (found.hasMatch())
            pending = kinds.value(found.captured(1));
        if (text.isEmpty())
            continue;
        blocks.append({pending.isEmpty() ? QStringLiteral("paragraph") : pending, text});
        pending.clear();
    }
    return capped(blocks);
}

Blocks capped(Blocks blocks) {
    if (blocks.size() > MaxBlocks)
        blocks.resize(MaxBlocks);
    return blocks;
}

static QString firstOf(const QJsonObject &object, std::initializer_list<const char *> keys) {
    for (const char *key : keys)
        if (const QString value = clip(object.value(key).toString(), TitleChars); !value.isEmpty())
            return value;
    return {};
}

Piece pieceFrom(const QJsonObject &article) {
    const QString title = firstOf(article, {"title"});
    return {title.isEmpty() ? tr("Untitled") : title, firstOf(article, {"siteName", "author"}),
            blocksOf(article.value("content").toString())};
}

QList<Row> nightstandRows(const QJsonObject &reply) {
    QList<Row> rows;
    for (const auto &value : reply.value("items").toArray()) {
        const QJsonObject item = value.toObject();
        const QString title = firstOf(item, {"title"});
        rows.append({item.value("_id").toString(), title.isEmpty() ? tr("Untitled") : title,
                     firstOf(item, {"siteName", "author"}), item.value("minutes").toInt()});
    }
    return rows;
}

QVariantMap Row::toMap() const {
    return {{"id", id}, {"title", title}, {"detail", detail}, {"minutes", minutes}};
}

QString articlePath(const QString &id) {
    return "/library?articleId=" + QString::fromUtf8(QUrl::toPercentEncoding(id));
}

QVariantList connections(const QJsonArray &added) {
    static const QHash<QString, const char *> leads{
        {"echo", QT_TRANSLATE_NOOP("Model", "Echoes")}, {"argues", QT_TRANSLATE_NOOP("Model", "Argues with")},
        {"answers", QT_TRANSLATE_NOOP("Model", "Answers")}, {"belongs", QT_TRANSLATE_NOOP("Model", "Belongs on")}};
    QVariantList rows;
    for (const auto &value : added) {
        const QJsonObject connection = value.toObject(), to = connection.value("to").toObject();
        const QString title = firstOf(to, {"title"}), quote = clip(to.value("quote").toString(), QuoteChars);
        rows.append(QVariantMap{{"lead", tr(leads.value(connection.value("kind").toString(), ""))},
                                {"text", quote.isEmpty() ? title : "“" + quote + "”"},
                                {"source", quote.isEmpty() ? QString() : title},
                                {"says", clip(connection.value("says").toString(), QuoteChars)},
                                {"inked", connection.value("inked").toVariant().toBool()}});
    }
    return rows;
}

QString connectionPath(const QJsonObject &connection) {
    const QJsonObject to = connection.value("to").toObject();
    const QString type = to.value("type").toString(), id = QString::fromUtf8(QUrl::toPercentEncoding(to.value("id").toString()));
    if (type == "question") return "/think?tab=questions&questionId=" + id;
    if (type == "wiki_page") return "/wiki/workspace?page=" + id;
    return articlePath(to.value("articleId").toString()) + "&highlightId=" + id;
}

QString importedArticle(const QJsonObject &reply) {
    for (const char *key : {"articleIds", "heldArticleIds"})
        if (const QString id = reply.value(key).toArray().first().toString(); !id.isEmpty())
            return id;
    return {};
}

QJsonObject placeAt(const Blocks &blocks, int cursor) {
    if (cursor < 0 || cursor >= blocks.size())
        return {};
    qsizetype offset = 0;
    for (int i = 0; i < cursor; ++i)
        offset += blocks[i].text.size() + 1;
    const QJsonObject anchor{
        {"text", blocks[cursor].text.left(AnchorChars)},
        {"prefix", cursor > 0 ? blocks[cursor - 1].text.right(ContextChars) : QString()},
        {"suffix", cursor + 1 < blocks.size() ? blocks[cursor + 1].text.left(ContextChars) : QString()},
        {"startOffsetApprox", qint64(offset)}};
    return {{"anchor", anchor}, {"ratio", blocks.size() > 1 ? double(cursor) / (blocks.size() - 1) : 0.0}};
}

// The paragraph holding the anchor's opening words (the web marks a place by
// a passage that may be shorter or longer than one paragraph), else the one
// as far through the piece as the place was.
int cursorFor(const Blocks &blocks, const QJsonObject &place) {
    if (blocks.isEmpty() || place.isEmpty())
        return 0;
    const QString text = clip(place.value("anchor").toObject().value("text").toString(), AnchorChars);
    const QString start = text.left(60);
    if (!start.isEmpty())
        for (int i = 0; i < blocks.size(); ++i)
            if (blocks[i].text.contains(start) || text.startsWith(blocks[i].text.left(60)))
                return i;
    return qBound(0, qRound(place.value("ratio").toDouble() * (blocks.size() - 1)), int(blocks.size() - 1));
}

// Failures as sentences someone can act on, never a status code.
QString problem(int status, const QJsonObject &reply) {
    if (!status)
        return tr("Noeis could not be reached. Check your connection and try again.");
    if (status == 401)
        return tr("Noeis no longer knows this desktop. Connect from the Noeis mark on the bar.");
    const QString said = clip(reply.value("error").toString(), TitleChars);
    return said.isEmpty() ? tr("That did not work just now. Try it again.") : said;
}

}
