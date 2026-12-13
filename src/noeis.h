#pragma once

#include "transport.h"

#include <QNetworkAccessManager>

// Noeis over https, with the Omarchy plugin's connection: the token in
// ~/.config/noeis/omarchy.json. A window and its outbox belong to one
// connection. Never send their contents using a replacement token.
class Noeis : public Transport {
    Q_OBJECT
public:
    explicit Noeis(QObject *parent = nullptr);

    bool connected() const override { return !m_token.isEmpty() && current(); }
    bool current() const { return token() == m_token; }
    QString cacheScope() const;
    void send(const QString &method, const QString &path, const QJsonObject &body, Done done) override;
    void upload(const QString &file, Done done) override;

    static QString sessionPath();
    static QJsonObject decode(const QByteArray &data);

private:
    QString token() const;
    QNetworkRequest request(const QString &path) const;
    void answer(QNetworkReply *reply, Done done);

    const QString m_token;
    QString m_api;
    QNetworkAccessManager m_network;
};
