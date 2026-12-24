#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>

// The sky outside, for a painted one on the wall: its light by the sun where
// you are, and its weather, from wttr.in, which Omarchy's own weather asks, for
// the place set there. Without an answer the light is by the clock.
class Sky : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString light READ light NOTIFY changed)
    Q_PROPERTY(QString weather READ weather NOTIFY changed)

public:
    // The names noeis.io gives them: day, golden or night; and clear, cloud,
    // overcast, fog, rain, storm or snow, or '' when nobody has said.
    struct Look {
        QString light, weather;
        bool operator==(const Look &other) const { return light == other.light && weather == other.weather; }
    };

    explicit Sky(QObject *parent = nullptr);
    QString light() const { return m_look.light; }
    QString weather() const { return m_look.weather; }

    // Only a painted sky needs to know.
    Q_INVOKABLE void watch(bool painted);
    static Look at(const QDateTime &now, const QJsonObject &reading = {});

signals:
    void changed();

private:
    void ask();
    void look();

    QNetworkAccessManager m_network;
    QTimer m_minute;
    QJsonObject m_reading;
    QDateTime m_read, m_asked;
    Look m_look = at(QDateTime::currentDateTime());
};
