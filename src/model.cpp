#include "model.h"

#include <algorithm>
#include <QSet>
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

// A character entity at `at`, which moves past it; anything else is itself.
static QString decoded(QStringView html, qsizetype &at) {
    static const QHash<QString, QString> entities{
        {"amp", "&"}, {"lt", "<"}, {"gt", ">"}, {"quot", "\""}, {"apos", "'"}, {"nbsp", " "},
        {"rsquo", "’"}, {"lsquo", "‘"}, {"rdquo", "”"}, {"ldquo", "“"}, {"mdash", "—"},
        {"ndash", "–"}, {"hellip", "…"}};
    constexpr int Longest = 10;
    const QStringView rest = html.mid(at, Longest);
    if (const qsizetype end = rest.indexOf(';'); rest.startsWith('&') && end > 1) {
        const QString name = rest.mid(1, end - 1).toString().toLower();
        bool ok = false;
        const char32_t code = name.startsWith("#x") ? name.mid(2).toUInt(&ok, 16) : name.startsWith('#') ? name.mid(1).toUInt(&ok) : 0;
        const QString said = ok && code && code <= 0x10FFFF ? QString::fromUcs4(&code, 1) : entities.value(name);
        if (!said.isEmpty()) {
            at += end + 1;
            return said;
        }
    }
    return html.mid(at++, 1).toString();
}

// Text as the window may show it: control and direction-override characters
// gone, whitespace single, at most `length`.
QString clip(const QString &text, int length) {
    static const QRegularExpression controls(R"([\x{0000}-\x{001f}\x{007f}-\x{009f}\x{202a}-\x{202e}\x{2066}-\x{2069}])"),
        space(R"(\s+)"), partial(R"(\s+\S*$)");
    const QString flat = QString(text).replace(controls, " ").replace(space, " ").trimmed();
    return flat.size() > length ? flat.left(length).remove(partial) + "…" : flat;
}

QString shownIn(const QJsonObject &window) {
    static const QRegularExpression last("\\s+[-–—|]\\s+(?!.*\\s[-–—|]\\s)(.+)$");
    const QString title = clip(window.value("title").toString(), TitleChars), app = window.value("class").toString().section('.', -1);
    const auto tail = last.match(title);
    return tail.hasMatch() && !app.isEmpty() && tail.captured(1).contains(app, Qt::CaseInsensitive) ? title.left(tail.capturedStart()) : title;
}

QStringList stems(const QString &text) {
    QStringList stems;
    QSet<QString> seen;
    const QString lower = text.toLower();
    for (qsizetype at = 0; at < lower.size();) {
        const auto from = at;
        while (at < lower.size() && lower[at].isLetterOrNumber()) ++at;
        if (at - from >= PassageChars)
            if (const QString stem = lower.mid(from, qMin<qsizetype>(at - from, StemChars)); !seen.contains(stem)) {
                seen.insert(stem);
                stems.append(stem);
            }
        while (at < lower.size() && !lower[at].isLetterOrNumber()) ++at;
    }
    return stems;
}

// What a tag does to the text around it. Any other leaves a space.
enum class Tag { Space, Break, Heading, Quote, Item, Caption, Mark, Quiet, Image, Dropped };
static Tag tagOf(const QString &name) {
    static const auto tags = [] {
        QHash<QString, Tag> all;
        for (const auto &[tag, names] : {
                 std::pair{Tag::Break, "p div section article ul ol pre tr table br figure"},
                 {Tag::Heading, "h1 h2 h3 h4 h5 h6"}, {Tag::Quote, "blockquote"}, {Tag::Item, "li"}, {Tag::Caption, "figcaption"},
                 {Tag::Mark, "a b strong i em cite code s sub sup"}, {Tag::Quiet, "abbr mark q small span u"},
                 {Tag::Image, "img"}, {Tag::Dropped, "script style nav aside"}})
            for (const QString &one : QString(names).split(' ')) all.insert(one, tag);
        return all;
    }();
    return tags.value(name, Tag::Space);
}

static QString attribute(QStringView tag, const char *name) {
    static const QRegularExpression each(R"re(\s([a-z]+)\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s"'>]+)))re", QRegularExpression::CaseInsensitiveOption);
    for (auto it = each.globalMatchView(tag); it.hasNext();) {
        const auto match = it.next();
        if (match.capturedView(1).compare(QLatin1String(name), Qt::CaseInsensitive)) continue;
        const QString raw = match.captured(2) + match.captured(3) + match.captured(4);
        QString value;
        for (qsizetype at = 0; at < raw.size();) value += decoded(raw, at);
        return value.trimmed();
    }
    return {};
}

static bool control(QChar c) {
    const auto code = c.unicode();
    return code < 0x20 || (code >= 0x7f && code <= 0x9f) || (code >= 0x202a && code <= 0x202e) || (code >= 0x2066 && code <= 0x2069);
}

// A piece as the window shows it, in one pass over what is stored: headings,
// paragraphs, quotes, list items, captions and images, in order. A blank line
// breaks as a block tag does, since stored plain text has only those.
Blocks blocksOf(const QString &html) {
    Blocks blocks;
    Block block;
    struct Mark { QString name, tag; };
    QList<Mark> open;  // the marks around the words here
    QString kind;      // what the next text is, or a heading or caption until it closes
    int quotes = 0, lines = 0;

    const auto finish = [&] {
        lines = 0;
        block.text = block.text.trimmed();
        if (block.text.isEmpty()) return;
        for (auto mark = open.crbegin(); mark != open.crend(); ++mark) block.html += "</" + mark->name + ">";
        if (block.text.size() > BlockChars) {
            block.text = clip(block.text, BlockChars);
            block.html = block.text.toHtmlEscaped();
        }
        block.kind = !kind.isEmpty() ? kind : quotes ? "quote" : "paragraph";
        if (kind == "item") kind.clear();
        blocks.append(block);
        block = {};
    };
    const auto write = [&](QStringView text) {
        for (qsizetype at = 0; at < text.size();) {
            const QChar c = text[at];
            if (c == '\n' && ++lines == 2) finish();
            if (c == ' ' || control(c)) {
                ++at;
                if (block.text.isEmpty() || block.text.back() == ' ') continue;
                block.text += ' ';
                block.html += ' ';
                continue;
            }
            const qsizetype from = at;
            while (at < text.size() && text[at] != ' ' && !control(text[at])) ++at;
            QStringView word = text.mid(from, at - from);
            if (block.text.isEmpty()) {
                while (!word.isEmpty() && word.front().isSpace()) word = word.mid(1);
                if (word.isEmpty()) continue;
                for (const auto &mark : open) block.html += mark.tag;
            }
            lines = 0;
            block.text += word;
            if (word.contains('<') || word.contains('>') || word.contains('&')) block.html += word.toString().toHtmlEscaped();
            else block.html += word;
        }
    };

    const QStringView source(html);
    for (qsizetype at = 0; at < source.size() && blocks.size() < MaxBlocks;) {
        if (source[at] != '<' && source[at] != '&') {
            const qsizetype from = at;
            while (at < source.size() && source[at] != '<' && source[at] != '&') ++at;
            write(source.mid(from, at - from));
            continue;
        }
        const QChar next = at + 1 < source.size() ? source[at + 1] : QChar();
        const qsizetype end = source[at] == '<' && (next.isLetter() || next == '/' || next == '!' || next == '?') ? source.indexOf('>', at) : -1;
        if (end < 0) {
            write(decoded(source, at));
            continue;
        }
        const QStringView tag = source.mid(at, end + 1 - at);
        at = end + 1;
        if (tag.startsWith(u"<!--")) {
            at = qMax(at, source.indexOf(u"-->", end - 2) + 3);
            continue;
        }
        const bool closes = next == '/';
        qsizetype letters = closes ? 2 : 1;
        while (letters < tag.size() && tag[letters].isLetterOrNumber()) ++letters;
        const QString name = tag.mid(closes ? 2 : 1, letters - (closes ? 2 : 1)).toString().toLower();
        switch (tagOf(name)) {
        case Tag::Space: write(u" "); break;
        case Tag::Break: finish(); break;
        case Tag::Heading: finish(); kind = closes ? "" : "heading"; break;
        case Tag::Caption: finish(); kind = closes ? "" : "caption"; break;
        case Tag::Item: finish(); kind = closes ? "" : "item"; break;
        case Tag::Quote: finish(); quotes = qMax(0, quotes + (closes ? -1 : 1)); break;
        case Tag::Quiet: break;
        case Tag::Mark: {
            QString mark = "<" + name + ">";
            if (closes) {
                const auto last = std::find_if(open.rbegin(), open.rend(), [&](const Mark &one) { return one.name == name; });
                if (last == open.rend()) break;
                open.erase(std::next(last).base());
                mark = "</" + name + ">";
            } else {
                if (name == "a") {
                    const QString link = attribute(tag, "href");
                    if (!link.startsWith("https://") && !link.startsWith("http://")) break;
                    mark = "<a href=\"" + link.toHtmlEscaped() + "\">";
                }
                open.append({name, mark});
            }
            if (!block.text.isEmpty()) block.html += mark;
            break;
        }
        case Tag::Image: {
            // Fetched over https alone; a portrait or a tracking dot is no picture.
            const QString from = attribute(tag, "src").replace(QRegularExpression("^http:"), "https:");
            const int width = attribute(tag, "width").toInt(), height = attribute(tag, "height").toInt();
            if (httpsOr(from, {}).isEmpty() || (width && width <= SmallImage)) {
                write(u" ");
                break;
            }
            finish();
            blocks.append({"image", {}, 0, clip(attribute(tag, "alt"), TitleChars).toHtmlEscaped(), from,
                           width > 0 && height > 0 ? double(height) / width : 0});
            break;
        }
        case Tag::Dropped:
            if (const auto close = source.indexOf(QString("</" + name), at, Qt::CaseInsensitive); !closes && close >= 0)
                at = close;
            break;
        }
    }
    finish();
    return capped(blocks);
}

QString marked(const Block &block, const QList<Span> &kept) {
    const QString html = block.html.isEmpty() ? block.text.toHtmlEscaped() : block.html;
    if (kept.isEmpty()) return html;
    const auto held = [&](int at) {
        return std::any_of(kept.cbegin(), kept.cend(), [at](const Span &span) { return at >= span.from && at < span.to; });
    };
    // Between any two tags a mark closes and opens again, so none ever cross.
    QString out;
    bool on = false;
    const auto turn = [&](bool to) {
        if (to != on) out += to ? "<span class=\"kept\">" : "</span>";
        on = to;
    };
    int at = 0;
    for (qsizetype i = 0; i < html.size(); ++at) {
        while (i < html.size() && html[i] == '<') {
            turn(false);
            const auto end = html.indexOf('>', i) + 1;
            out += QStringView(html).mid(i, end - i);
            i = end;
        }
        if (i >= html.size()) break;
        turn(held(at));
        const auto end = html[i] == '&' ? html.indexOf(';', i) + 1 : i + 1;
        out += QStringView(html).mid(i, end - i);
        i = end;
    }
    turn(false);
    return out;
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
    // An original recovered with its images stands in for an empty save.
    const QString recovered = article.value("readerMedia").toObject().value("article").toString();
    return {title.isEmpty() ? tr("Untitled") : title, firstOf(article, {"author", "siteName"}),
            blocksOf(recovered.isEmpty() ? article.value("content").toString() : recovered)};
}

QList<Row> readingRows(const QJsonObject &reply) {
    QList<Row> rows;
    for (const auto &value : reply.value("items").toArray()) {
        const QJsonObject item = value.toObject();
        const QString title = firstOf(item, {"title"});
        const QString id = item.value("_id").toString();
        const QString kind = item.value("kind").toString();
        const QString section = item.value("section").toString();
        const QString label = section == "reading" ? tr("Reading now") : section == "next" ? tr("Up next") : QString();
        const QString author = firstOf(item, {"author", "siteName"});
        const QString detail = label.isEmpty() ? author : author.isEmpty() ? label : label + "  ·  " + author;
        const QString key = QString::fromUtf8(QUrl::toPercentEncoding(id));
        const QString path = kind == "writer" ? "/library/writers/" + key + "?open=next"
                           : kind == "book" ? "/books/" + key : QString();
        rows.append({id, title.isEmpty() ? tr("Untitled") : title, detail, item.value("minutes").toInt(),
                     path, item.value("ratio").toDouble() > 0});
    }
    return rows;
}

QVariantMap Row::toMap() const {
    return {{"id", id}, {"title", title}, {"detail", detail}, {"minutes", minutes}, {"started", started}};
}

QString articlePath(const QString &id, const QString &passage) {
    return "/library?articleId=" + QString::fromUtf8(QUrl::toPercentEncoding(id))
         + (passage.isEmpty() ? QString() : "&highlightId=" + QString::fromUtf8(QUrl::toPercentEncoding(passage)));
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
    return articlePath(to.value("articleId").toString(), to.value("id").toString());
}

QString importedArticle(const QJsonObject &reply) {
    for (const char *key : {"articleIds", "heldArticleIds"})
        if (const QString id = reply.value(key).toArray().first().toString(); !id.isEmpty())
            return id;
    return {};
}

// Keep the same UTF-16 offsets and single spaces as the web reader. An image
// holds no words, so it takes no room.
Snapshot::Snapshot(const Blocks &blocks) {
    for (const auto &block : blocks) {
        if (!text.isEmpty() && !block.text.isEmpty()) text += ' ';
        starts.append(text.size());
        text += block.text;
    }
}

int Snapshot::paragraph(qsizetype offset) const {
    return int(std::upper_bound(starts.cbegin(), starts.cend(), offset) - starts.cbegin()) - 1;
}

qsizetype Snapshot::find(const QJsonObject &anchor) const {
    const QString quote = anchor.value("text").toString().simplified();
    if (quote.isEmpty()) return -1;
    const QString prefix = anchor.value("prefix").toString(), suffix = anchor.value("suffix").toString();
    const auto expected = anchor.value("startOffsetApprox").toInteger(-1);
    qsizetype best = -1;
    int score = -1;
    const QStringView source(text);
    for (auto at = text.indexOf(quote); at >= 0; at = text.indexOf(quote, at + 1)) {
        const int rank = 2 * int(source.left(at).endsWith(prefix)) +
                         2 * int(source.mid(at + quote.size()).startsWith(suffix)) + int(at == expected);
        if (rank > score) {
            best = at;
            score = rank;
            if (rank == 5 || (rank == 4 && expected < 0)) break;
        }
    }
    return best;
}

QMap<int, Span> Snapshot::spans(const QJsonObject &anchor) const {
    QMap<int, Span> spans;
    const auto from = find(anchor);
    if (from < 0) return spans;
    const auto to = from + anchor.value("text").toString().simplified().size();
    for (int at = paragraph(from); at < starts.size() && starts[at] < to; ++at)
        spans.insert(at, {int(qMax(qsizetype(0), from - starts[at])), int(to - starts[at])});
    return spans;
}

QJsonObject placeAt(const Blocks &blocks, int cursor, Span span) {
    if (cursor < 0 || cursor >= blocks.size()) return {};
    // An image is found again by the words before it.
    while (cursor > 0 && blocks[cursor].text.isEmpty()) --cursor;
    const Snapshot snapshot(blocks);
    const auto offset = snapshot.starts[cursor] + span.from;
    const QString quote = span.of(blocks[cursor].text).left(AnchorChars);
    const QJsonObject anchor{
        {"text", quote},
        {"prefix", snapshot.text.left(offset).right(ContextChars)},
        {"suffix", snapshot.text.mid(offset + quote.size(), ContextChars)},
        {"startOffsetApprox", qint64(offset)}};
    return {{"anchor", anchor}, {"ratio", double(offset) / qMax(qsizetype(1), snapshot.text.size())}};
}

int cursorFor(const Blocks &blocks, const QJsonObject &place) {
    if (blocks.isEmpty() || place.isEmpty()) return 0;
    const Snapshot snapshot(blocks);
    const auto anchor = place.value("anchor").toObject();
    if (const auto at = snapshot.find(anchor); at >= 0) return snapshot.paragraph(at);
    // Older copies may end before the rest of the quoted passage.
    const QString quote = anchor.value("text").toString();
    if (quote.startsWith(blocks.last().text)) return int(blocks.size()) - 1;
    const double ratio = qBound(0.0, place.value("ratio").toDouble(), 1.0);
    return snapshot.paragraph(qsizetype(ratio * snapshot.text.size()));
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
