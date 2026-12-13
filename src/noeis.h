#pragma once

#include "transport.h"

#include <QNetworkAccessManager>

// Noeis over https, with the Omarchy plugin's connection: the token in
// ~/.config/noeis/omarchy.json, read on every request so connecting or
// signing out in the bar's panel takes effect here at once. The file is the
// plugin's; nightstand only reads it.
class Noeis : public Transport {
    Q_OBJECT
public:
    explicit Noeis(QObject *parent = nullptr);

    bool connected() const override { return !token().isEmpty(); }
    void send(const QString &method, const QString &path, const QJsonObject &body, Done done) override;
    void upload(const QString &file, Done done) override;

    static QString sessionPath();
    static QJsonObject decode(const QByteArray &data);

private:
    QString token() const;
    QNetworkRequest request(const QString &path) const;
    void answer(QNetworkReply *reply, Done done);

    QString m_api;
    QNetworkAccessManager m_network;
};
