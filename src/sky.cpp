#include "sky.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QNetworkReply>
#include <QUrl>

constexpr int AskEverySecs = 15 * 60, KnownForSecs = 2 * 60 * 60, Deadline = 10000;

Sky::Sky(QObject *parent) : QObject(parent) {
    m_network.setTransferTimeout(Deadline);
    m_minute.setInterval(60000);
    connect(&m_minute, &QTimer::timeout, this, &Sky::look);
}

void Sky::watch(bool painted) {
    if (painted == m_minute.isActive()) return;
    if (!painted) return m_minute.stop();
    m_minute.start();
    look();
}

void Sky::look() {
    const auto now = QDateTime::currentDateTime();
    if (!m_asked.isValid() || m_asked.secsTo(now) >= AskEverySecs) {
        m_asked = now;
        ask();
    }
    const Look seen = at(now, m_read.isValid() && m_read.secsTo(now) < KnownForSecs ? m_reading : QJsonObject());
    if (seen == m_look) return;
    m_look = seen;
    emit changed();
}

void Sky::ask() {
    QFile set(QDir::homePath() + "/.local/state/omarchy/settings/weather.json");
    const auto place = set.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(set.readAll()).object() : QJsonObject();
    const QString where = place.value("latitude").isDouble() && place.value("longitude").isDouble()
        ? QStringLiteral("%1,%2").arg(place.value("latitude").toDouble(), 0, 'f', 1).arg(place.value("longitude").toDouble(), 0, 'f', 1)
        : place.value("name").toString();
    auto *reply = m_network.get(QNetworkRequest(QUrl("https://wttr.in/" + QString::fromUtf8(QUrl::toPercentEncoding(where)) + "?format=j1")));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const auto reading = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError || at(QDateTime::currentDateTime(), reading).weather.isEmpty()) return;
        m_reading = reading;
        m_read = QDateTime::currentDateTime();
        look();
    });
}

Sky::Look Sky::at(const QDateTime &now, const QJsonObject &reading) {
    static const auto kinds = [] {
        QHash<int, QString> all;
        for (const auto &[kind, codes] : {
                 std::pair<const char *, QList<int>>{"clear", {113}}, {"cloud", {116, 119}}, {"overcast", {122}}, {"fog", {143, 248, 260}},
                 {"snow", {179, 227, 230, 323, 326, 329, 332, 335, 338, 368, 371, 392, 395}}, {"storm", {200, 386, 389}},
                 {"rain", {176, 182, 185, 263, 266, 281, 284, 293, 296, 299, 302, 305, 308, 311, 314, 317, 320, 350, 353, 356, 359, 362, 365, 374, 377}}})
            for (const int code : codes) all.insert(code, kind);
        return all;
    }();
    const auto first = [](const QJsonObject &from, const char *key) { return from.value(key).toArray().first().toObject(); };
    const auto sun = first(first(reading, "weather"), "astronomy");
    const auto time = [&](const char *key) { return QLocale::c().toTime(sun.value(key).toString(), "hh:mm AP"); };
    const QTime rise = time("sunrise"), set = time("sunset"), clock = now.time();
    const QString weather = kinds.value(first(reading, "current_condition").value("weatherCode").toString().toInt());
    // By the clock, noeis.io's own hours (note-taker-ui/src/settings/roomHours.js).
    if (!rise.isValid() || !set.isValid()) {
        const int hour = clock.hour();
        return {hour < 5 || hour >= 21 ? "night" : hour < 8 || hour >= 17 ? "golden" : "day", weather};
    }
    // Golden from half an hour before the sun is up until an hour after, and
    // from an hour before it sets until half an hour after.
    const int dawn = rise.secsTo(clock) / 60, dusk = set.secsTo(clock) / 60;
    const bool golden = (dawn >= -30 && dawn < 60) || (dusk >= -60 && dusk < 30);
    return {golden ? "golden" : dawn < 0 || dusk > 0 ? "night" : "day", weather};
}
