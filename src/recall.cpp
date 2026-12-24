#include "recall.h"
#include "model.h"

#include <QDate>
#include <QLocale>
#include <algorithm>
#include <cmath>

static const QString Kept = QStringLiteral("passages");
constexpr int FreshSecs = 10 * 60;
constexpr int Shown = 12;
// A word in more than one passage in this many says nothing about any of them.
constexpr int Common = 8;

Recall::Recall(Transport *transport, Library *library, QObject *parent) : QObject(parent) {
    learn(library->cached(Kept));
    if (!transport->connected() || library->age(Kept) < FreshSecs) return;
    transport->send("GET", "/api/highlights/all", {}, [this, library](int status, const QJsonObject &reply) {
        if (status != 200 || !reply.value("items").isArray()) return;
        library->cache(Kept, reply);
        learn(reply);
        ask(m_asked);
    });
}

void Recall::learn(const QJsonObject &reply) {
    m_passages = reply.value("items").toArray();
    m_index.clear();
    m_lengths.clear();
    for (int at = 0; at < m_passages.size(); ++at) {
        const QJsonObject passage = m_passages[at].toObject();
        const auto stems = Model::stems(passage.value("text").toString() + ' ' + passage.value("note").toString() + ' ' + passage.value("articleTitle").toString());
        for (const auto &stem : stems) m_index[stem].append(at);
        m_lengths.append(int(stems.size()));
    }
    emit foundChanged();
}

void Recall::ask(const QString &words) {
    m_asked = words;
    const QStringList stems = Model::stems(words);
    QHash<int, double> scores;
    QHash<int, int> shared;
    int telling = 0;
    for (const auto &stem : stems) {
        QList<int> at = m_index.value(stem);
        // The word being typed is every word it could become.
        if (stem == stems.last() && stem.size() < Model::StemChars && !words.back().isSpace()) {
            at.clear();
            for (auto one = m_index.cbegin(); one != m_index.cend(); ++one)
                if (one.key().startsWith(stem)) at += one.value();
            std::sort(at.begin(), at.end());
            at.erase(std::unique(at.begin(), at.end()), at.end());
        }
        if (at.isEmpty() || (stems.size() > 1 && at.size() > m_passages.size() / Common)) continue;
        ++telling;
        const double weight = std::log(1 + double(m_passages.size()) / at.size());
        for (const int passage : std::as_const(at)) {
            scores[passage] += weight / std::sqrt(8 + m_lengths[passage]);
            ++shared[passage];
        }
    }
    // One shared word is a coincidence when several were asked about.
    QList<int> best;
    for (auto one = scores.cbegin(); one != scores.cend(); ++one)
        if (shared[one.key()] >= qMin(2, telling)) best.append(one.key());
    const auto better = [&](int a, int b) { return scores[a] != scores[b] ? scores[a] > scores[b] : a < b; };
    const auto end = best.begin() + qMin(Shown, int(best.size()));
    std::partial_sort(best.begin(), end, best.end(), better);
    best.erase(end, best.end());

    m_found.clear();
    for (const int at : std::as_const(best)) {
        const QJsonObject passage = m_passages[at].toObject();
        const QDate on = QDateTime::fromString(passage.value("createdAt").toString(), Qt::ISODate).toLocalTime().date();
        m_found.append(QVariantMap{
            {"id", passage.value("_id")}, {"article", passage.value("articleId")},
            {"text", Model::clip(passage.value("text").toString(), Model::BlockChars)},
            {"note", Model::clip(passage.value("note").toString(), Model::QuoteChars)},
            {"title", Model::clip(passage.value("articleTitle").toString(), Model::TitleChars)},
            {"when", on.isValid() ? QLocale().toString(on, "MMMM yyyy") : QString()}});
    }
    emit foundChanged();
}

QString Recall::quote(int at) const {
    const QVariantMap passage = m_found.value(at).toMap();
    const QString title = passage.value("title").toString();
    return QStringLiteral("“%1”").arg(passage.value("text").toString()) + (title.isEmpty() ? QString() : " — " + title);
}
