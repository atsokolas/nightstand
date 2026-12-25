#pragma once

#include "library.h"
#include "transport.h"

#include <QHash>
#include <QJsonArray>
#include <QObject>
#include <QVariantList>
#include <functional>

// Everything you keep, asked from any app: the words you highlighted, or type,
// against every passage, on this desktop, so it answers at once and offline.
class Recall : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList found READ found NOTIFY foundChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY foundChanged)
    Q_PROPERTY(QString desk READ desk CONSTANT)

public:
    Recall(Transport *transport, Library *library, QObject *parent = nullptr);

    // The passages that share the most of the rarer words, best first. Asked
    // nothing, those for the question on your desk, which it leans to besides.
    QVariantList found() const { return m_found; }
    // Whether what you keep is known, though it may be nothing yet.
    bool ready() const;
    QString desk() const { return m_desk; }

    // Waits for what you keep now; `ask` alone never waits.
    void renew();
    // The passages kept last, newest first.
    QList<QJsonObject> newest(int many) const;
    // Of those kept long ago and not in `met`, the nearest to what you keep now.
    QJsonObject again(const QStringList &met) const;

    Q_INVOKABLE void ask(const QString &words);
    // A passage as a window shows it.
    static QVariantMap shown(const QJsonObject &passage);
    // As it is pasted, with its source.
    Q_INVOKABLE static QString quote(const QVariantMap &passage);

signals:
    void foundChanged();
    void refreshed();

private:
    void refresh();
    void learn(const QJsonObject &reply);
    using Allowed = std::function<bool(const QJsonObject &passage)>;
    QList<int> nearest(const QString &words, int many, const Allowed &allowed = {}) const;

    Transport *m_transport;
    Library *m_library;
    QString m_desk;

    QJsonArray m_passages;
    QList<int> m_lengths;
    QHash<QString, QList<int>> m_index;  // the passages each word stands in
    QString m_asked;
    QVariantList m_found;
};
