#pragma once

#include "library.h"
#include "transport.h"

#include <QHash>
#include <QJsonArray>
#include <QObject>
#include <QVariantList>

// Everything you keep, asked from any app: the words you highlighted, or type,
// against every passage, on this desktop, so it answers at once and offline.
class Recall : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList found READ found NOTIFY foundChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY foundChanged)

public:
    Recall(Transport *transport, Library *library, QObject *parent = nullptr);

    // The passages that share the most of the rarer words, best first.
    QVariantList found() const { return m_found; }
    bool ready() const { return !m_passages.isEmpty(); }

    Q_INVOKABLE void ask(const QString &words);
    // A passage as it is pasted, with its source.
    Q_INVOKABLE QString quote(int at) const;

signals:
    void foundChanged();

private:
    void learn(const QJsonObject &reply);

    QJsonArray m_passages;
    QList<int> m_lengths;
    QHash<QString, QList<int>> m_index;  // the passages each word stands in
    QString m_asked;
    QVariantList m_found;
};
