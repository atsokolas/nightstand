#pragma once

#include "library.h"
#include "recall.h"
#include "transport.h"

#include <QJsonArray>
#include <QObject>
#include <QVariantMap>

// Five minutes with what you keep: a passage from long ago, near what you keep
// now, then what your reading connected to. Each is answered or passed once,
// and then it ends.
class Evening : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap card READ card NOTIFY changed)
    Q_PROPERTY(int left READ left NOTIFY changed)

public:
    explicit Evening(Library *library, QObject *parent = nullptr);

    // What is before you: empty at the end.
    QVariantMap card() const;
    int left() const { return int(m_cards.size()); }

    // Waits for Noeis, which reads each piece for what it connects to, so it is
    // done ahead of time.
    void gather(Transport &transport, const Recall &recall);

    // Still true, or a connection worth keeping; or not.
    Q_INVOKABLE void answer(bool yes);
    // What you think of a passage now, kept with it.
    Q_INVOKABLE void note(const QString &thought);
    Q_INVOKABLE void pass();

signals:
    void changed();

private:
    void write();

    Library *m_library;
    QJsonArray m_cards;
    QStringList m_met;
};
