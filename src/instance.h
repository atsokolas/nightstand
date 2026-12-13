#pragma once

#include <QLocalServer>
#include <QObject>
#include <QStringList>

// One reading window per person. A second `nightstand open <file>` or
// `nightstand read <piece>` (or the launcher, or a file manager) hands what it
// was asked for to the window already up through a socket only this user can
// reach, and leaves.
class Instance : public QObject {
    Q_OBJECT

public:
    explicit Instance(const QString &name = defaultName(), QObject *parent = nullptr);

    // What is asked for is a file's whole path, or a piece: its id, and after a
    // slash the passage to open at.
    inline static const QString Piece = QStringLiteral("piece:");

    // Room numbers are the same as the keyboard, including 0 for the nightstand.
    inline static const QString Room = QStringLiteral("room:");
    static QString roomRequest(const QStringList &arguments);

    static QString defaultName();
    // False when no window is listening, so this one should be it.
    static bool handOff(const QStringList &asked, const QString &name = defaultName());
    bool listen();

signals:
    // What to open, or nothing: just come forward.
    void asked(const QStringList &asked);

private:
    QString m_name;
    QLocalServer m_server;
};
