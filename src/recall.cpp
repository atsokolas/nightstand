#include "recall.h"
#include "model.h"

#include <QDate>
#include <QEventLoop>
#include <QLocale>
#include <algorithm>
#include <cmath>

constexpr int FreshSecs = 10 * 60;
constexpr int Shown = 12;
// A word in more than one passage in this many, and in more than this many,
// says nothing about any of them.
constexpr int Common = 8;
// How much each word shared with the question on your desk adds to a passage.
constexpr double Leaning = 1.25;
// A passage is met again after this long, beside this many kept last.
constexpr int LongAgoDays = 180;
constexpr int Lately = 10;
constexpr int WorthMeetingChars = 40;

Recall::Recall(Transport *transport, Library *library, QObject *parent)
    : QObject(parent), m_transport(transport), m_library(library) {
    if (const QJsonObject desk = library->cached("desk"); desk.value("laid").toBool()) m_desk = desk.value("asks").toString();
    learn(library->cached(Library::Passages));
    if (library->age(Library::Passages) >= FreshSecs) refresh();
}

bool Recall::ready() const { return !m_passages.isEmpty() || m_library->alone() || m_library->age(Library::Passages) < FreshSecs; }

void Recall::refresh() {
    if (!m_transport->connected()) return;
    m_transport->send("GET", "/api/highlights/all", {}, [this](int status, const QJsonObject &reply) {
        if (status == 200 && reply.value("items").isArray()) {
            m_library->cache(Library::Passages, reply);
            learn(reply);
        }
        emit refreshed();
    });
}

void Recall::renew() {
    if (!m_transport->connected() || m_library->age(Library::Passages) < FreshSecs) return;
    QEventLoop loop;
    connect(this, &Recall::refreshed, &loop, &QEventLoop::quit);
    loop.exec();
}

void Recall::learn(const QJsonObject &reply) {
    m_passages = reply.value("items").toArray();
    for (const auto &held : m_library->held()) m_passages.append(held);
    m_index.clear();
    m_lengths.clear();
    for (int at = 0; at < m_passages.size(); ++at) {
        const QJsonObject passage = m_passages[at].toObject();
        const auto stems = Model::stems(passage.value("text").toString() + ' ' + passage.value("note").toString() + ' ' + passage.value("articleTitle").toString());
        for (const auto &stem : stems) m_index[stem].append(at);
        m_lengths.append(int(stems.size()));
    }
    ask(m_asked);
}

QList<QJsonObject> Recall::newest(int many) const {
    QList<QPair<QString, int>> kept;
    for (int at = 0; at < m_passages.size(); ++at) kept.append({m_passages[at].toObject().value("createdAt").toString(), at});
    std::sort(kept.begin(), kept.end(), std::greater<>());
    QList<QJsonObject> newest;
    for (const auto &one : kept.first(qMin(many, int(kept.size())))) newest.append(m_passages[one.second].toObject());
    return newest;
}

QJsonObject Recall::again(const QStringList &met) const {
    QString now;
    for (const auto &passage : newest(Lately)) now += passage.value("text").toString() + '\n';
    const QString before = QDateTime::currentDateTimeUtc().addDays(-LongAgoDays).toString(Qt::ISODate);
    const auto at = nearest(now, 1, [&](const QJsonObject &passage) {
        return passage.value("createdAt").toString() < before && passage.value("text").toString().size() >= WorthMeetingChars && !met.contains(passage.value("_id").toString());
    });
    return at.isEmpty() ? QJsonObject() : m_passages[at.first()].toObject();
}

QList<int> Recall::nearest(const QString &words, int many, const Allowed &allowed) const {
    const QStringList stems = Model::stems(words);
    const auto common = [this](const QList<int> &at) { return at.size() > qMax(Common, int(m_passages.size() / Common)); };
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
        if (at.isEmpty() || (stems.size() > 1 && common(at))) continue;
        ++telling;
        const double weight = std::log(1 + double(m_passages.size()) / at.size());
        for (const int passage : std::as_const(at)) {
            scores[passage] += weight / std::sqrt(8 + m_lengths[passage]);
            ++shared[passage];
        }
    }
    for (const auto &stem : Model::stems(m_desk))
        if (const auto at = m_index.constFind(stem); at != m_index.cend() && !common(*at))
            for (const int passage : *at)
                if (scores.contains(passage)) scores[passage] *= Leaning;
    // One shared word is a coincidence when several were asked about.
    QList<int> best;
    for (auto one = scores.cbegin(); one != scores.cend(); ++one)
        if (shared[one.key()] >= qMin(2, telling) && (!allowed || allowed(m_passages[one.key()].toObject()))) best.append(one.key());
    const auto better = [&](int a, int b) { return scores[a] != scores[b] ? scores[a] > scores[b] : a < b; };
    const auto end = best.begin() + qMin(many, int(best.size()));
    std::partial_sort(best.begin(), end, best.end(), better);
    best.erase(end, best.end());
    return best;
}

void Recall::ask(const QString &words) {
    m_asked = words;
    m_found.clear();
    for (const int at : nearest(words.isEmpty() ? m_desk : words, Shown)) m_found.append(shown(m_passages[at].toObject()));
    emit foundChanged();
}

QVariantMap Recall::shown(const QJsonObject &passage) {
    const QDate on = QDateTime::fromString(passage.value("createdAt").toString(), Qt::ISODate).toLocalTime().date();
    return {{"id", passage.value("_id")}, {"article", passage.value("articleId").toString()}, {"file", passage.value("file").toString()},
            {"text", Model::clip(passage.value("text").toString(), Model::BlockChars)},
            {"note", Model::clip(passage.value("note").toString(), Model::QuoteChars)},
            {"title", Model::clip(passage.value("articleTitle").toString(), Model::TitleChars)},
            {"when", on.isValid() ? QLocale().toString(on, "MMMM yyyy") : QString()}};
}

QString Recall::quote(int at) const {
    const QVariantMap passage = m_found.value(at).toMap();
    const QString title = passage.value("title").toString();
    return QStringLiteral("“%1”").arg(passage.value("text").toString()) + (title.isEmpty() ? QString() : " — " + title);
}
