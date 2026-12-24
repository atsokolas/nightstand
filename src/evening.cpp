#include "evening.h"
#include "model.h"

#include <QDate>
#include <QEventLoop>
#include <QLocale>
#include <QUrl>

static const QString Tonight = QStringLiteral("evening");
constexpr int Connections = 3;
// The newest pieces asked what they connected to, before giving up on more.
constexpr int Asked = 8;
constexpr int Lately = 60;

// A connection is met by the two it joins, a passage by itself.
static QString idOf(const QJsonObject &card) {
    return card.contains("key") ? card.value("article").toString() + '>' + card.value("key").toString() : card.value("_id").toString();
}

Evening::Evening(Library *library, QObject *parent) : QObject(parent), m_library(library) {
    const QJsonObject kept = library->cached(Tonight);
    m_cards = kept.value("cards").toArray();
    for (const auto &id : kept.value("met").toArray()) m_met.append(id.toString());
}

void Evening::write() {
    m_library->cache(Tonight, {{"cards", m_cards}, {"met", QJsonArray::fromStringList(m_met)}});
    emit changed();
}

void Evening::gather(Transport &transport, const Recall &recall) {
    m_cards = {};
    if (const QJsonObject passage = recall.again(m_met); !passage.isEmpty()) m_cards.append(passage);

    // The pieces you kept from last, then those you are reading.
    QStringList pieces;
    QHash<QString, QString> titles;
    const auto add = [&](const QString &id, const QString &title) {
        if (id.isEmpty() || pieces.contains(id) || pieces.size() == Asked) return;
        pieces.append(id);
        titles[id] = title;
    };
    for (const auto &passage : recall.newest(Lately)) add(passage.value("articleId").toString(), passage.value("articleTitle").toString());
    for (const auto &row : Model::readingRows(m_library->cached("reading"))) add(row.id, row.title);

    // One from each, an argument before an agreement.
    int found = 0;
    for (const auto &id : std::as_const(pieces)) {
        if (found == Connections) break;
        QJsonArray added;
        QEventLoop loop;
        bool answered = false;
        transport.send("GET", "/api/added/" + QUrl::toPercentEncoding(id), {}, [&](int status, const QJsonObject &reply) {
            if (status == 200) added = reply.value("added").toArray();
            answered = true;
            loop.quit();
        });
        if (!answered) loop.exec();
        QJsonObject best;
        for (const auto &one : std::as_const(added)) {
            QJsonObject card = one.toObject();
            card["article"] = id;
            card["from"] = titles[id];
            if (card.value("inked").toVariant().toBool() || m_met.contains(idOf(card))) continue;
            if (best.isEmpty() || (card.value("kind") == "argues" && best.value("kind") != "argues")) best = card;
        }
        if (best.isEmpty()) continue;
        m_cards.append(best);
        ++found;
    }
    write();
}

QVariantMap Evening::card() const {
    const QJsonObject card = m_cards.first().toObject();
    if (card.isEmpty()) return {};
    if (!card.contains("key")) {
        QVariantMap shown = Recall::shown(card);
        shown["passage"] = true;
        return shown;
    }
    QVariantMap shown = Model::connections({card}).value(0).toMap();
    shown["article"] = card.value("article").toString();
    shown["from"] = Model::clip(card.value("from").toString(), Model::TitleChars);
    return shown;
}

void Evening::answer(bool yes) {
    const QJsonObject card = m_cards.first().toObject();
    if (card.isEmpty()) return;
    if (!card.contains("key"))
        return note((yes ? tr("Still true") : tr("Not any more")) + " · " + QLocale().toString(QDate::currentDate(), "MMMM yyyy"));
    const QString article = card.value("article").toString();
    yes ? m_library->ink(article, card) : m_library->strike(article, card);
    pass();
}

// Sent as the passage it stands with, whose words the Library knows it by.
void Evening::note(const QString &thought) {
    const QJsonObject card = m_cards.first().toObject();
    if (card.isEmpty() || card.contains("key") || thought.trimmed().isEmpty()) return;
    const QString article = card.value("articleId").toString();
    m_library->keep(article, article, {{"text", card.value("text")}, {"note", thought.trimmed().left(Model::BlockChars)}});
    pass();
}

void Evening::pass() {
    if (m_cards.isEmpty()) return;
    m_met.append(idOf(m_cards.takeAt(0).toObject()));
    write();
}
