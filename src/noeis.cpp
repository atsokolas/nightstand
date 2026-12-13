#include "noeis.h"
#include "model.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHttpMultiPart>
#include <QJsonDocument>
#include <QMimeDatabase>
#include <QNetworkReply>

Noeis::Noeis(QObject *parent)
    : Transport(parent), m_token(token()), m_api(Model::httpsOr(qEnvironmentVariable("NOEIS_API_URL"), Model::Api)) {
    m_network.setTransferTimeout(Model::RequestMs);
    m_network.setRedirectPolicy(QNetworkRequest::SameOriginRedirectPolicy);
}

QString Noeis::sessionPath() {
    const QString config = qEnvironmentVariable("XDG_CONFIG_HOME", QDir::homePath() + "/.config");
    return config + "/noeis/omarchy.json";
}

QString Noeis::token() const {
    QFile file(sessionPath());
    if (!file.open(QIODevice::ReadOnly) || file.size() > 64 * 1024)
        return {};
    return QJsonDocument::fromJson(file.readAll()).object().value("token").toString();
}

QString Noeis::cacheScope() const {
    if (m_token.isEmpty()) return QStringLiteral("local");
    return QString::fromLatin1(QCryptographicHash::hash(
        m_api.toUtf8() + '\0' + m_token.toUtf8(), QCryptographicHash::Sha256).toHex());
}

QNetworkRequest Noeis::request(const QString &path) const {
    QNetworkRequest request(QUrl(m_api + path));
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    return request;
}

void Noeis::send(const QString &method, const QString &path, const QJsonObject &body, Done done) {
    if (!connected()) return done(401, {});
    QNetworkRequest asked = request(path);
    QByteArray data;
    if (method != "GET") {
        asked.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        data = QJsonDocument(body).toJson(QJsonDocument::Compact);
    }
    answer(m_network.sendCustomRequest(asked, method.toUtf8(), data), done);
}

void Noeis::upload(const QString &file, Done done) {
    if (!connected()) return done(401, {});
    auto *source = new QFile(file);
    if (!source->open(QIODevice::ReadOnly)) {
        delete source;
        return done(0, {{"error", tr("That file could not be read.")}});
    }
    auto *parts = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    QHttpPart part;
    part.setHeader(QNetworkRequest::ContentTypeHeader, QMimeDatabase().mimeTypeForFile(file).name());
    part.setHeader(QNetworkRequest::ContentDispositionHeader,
                   QStringLiteral("form-data; name=\"files\"; filename=\"%1\"").arg(QFileInfo(file).fileName().remove('"')));
    part.setBodyDevice(source);
    source->setParent(parts);
    parts->append(part);
    // A book takes longer to send than a request to answer.
    QNetworkRequest asked = request("/api/import/files");
    asked.setTransferTimeout(10 * Model::RequestMs);
    QNetworkReply *reply = m_network.post(asked, parts);
    parts->setParent(reply);
    answer(reply, done);
}

// The highlights endpoint returns a bare list. Keep the transport's object
// contract and distinguish an empty list from an unreadable response.
QJsonObject Noeis::decode(const QByteArray &data) {
    const auto document = QJsonDocument::fromJson(data);
    return document.isArray() ? QJsonObject{{"items", document.array()}} : document.object();
}

// An answer is read only if it fits: by its declared length first, then by
// what has arrived. A reply cut off answers as not reached.
void Noeis::answer(QNetworkReply *reply, Done done) {
    auto tooLarge = [reply] {
        return reply->header(QNetworkRequest::ContentLengthHeader).toLongLong() > Model::ReplyBytes
            || reply->bytesAvailable() > Model::ReplyBytes;
    };
    connect(reply, &QNetworkReply::metaDataChanged, reply, [reply, tooLarge] { if (tooLarge()) reply->abort(); });
    connect(reply, &QNetworkReply::readyRead, reply, [reply, tooLarge] { if (tooLarge()) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool whole = reply->error() == QNetworkReply::NoError || status >= 400;
        done(whole ? status : 0, whole ? decode(reply->readAll()) : QJsonObject());
    });
}
