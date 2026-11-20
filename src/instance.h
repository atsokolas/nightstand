#pragma once

#include <QLocalServer>
#include <QObject>
#include <QStringList>

// One reading window per person. A second `nightstand open <file>` (or the
// launcher, or a file manager) hands its files to the window already up
// through a socket only this user can reach, and leaves.
class Instance : public QObject {
    Q_OBJECT

public:
    explicit Instance(const QString &name = defaultName(), QObject *parent = nullptr);

    static QString defaultName();
    // False when no window is listening, so this one should be it.
    static bool handOff(const QStringList &files, const QString &name = defaultName());
    bool listen();

signals:
    // Files to open, or none: just come forward.
    void asked(const QStringList &files);

private:
    QString m_name;
    QLocalServer m_server;
};
