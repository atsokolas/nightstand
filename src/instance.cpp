#include "instance.h"

#include <QDir>
#include <QLocalSocket>
#include <unistd.h>

Instance::Instance(const QString &name, QObject *parent) : QObject(parent), m_name(name) {
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *socket = m_server.nextPendingConnection()) {
            connect(socket, &QLocalSocket::disconnected, this, [this, socket] {
                socket->deleteLater();
                emit asked(QString::fromUtf8(socket->readAll()).split('\n', Qt::SkipEmptyParts));
            });
        }
    });
}

QString Instance::roomRequest(const QStringList &arguments) {
    const auto number = arguments.value(0);
    if (arguments.size() != 1 || number.size() != 1 || number.front() < '0' || number.front() > '9')
        return {};
    return Room + number;
}

// The user's runtime directory is theirs alone; without one, a name that
// carries their uid.
QString Instance::defaultName(const QString &window) {
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    return runtime.isEmpty() ? QDir::tempPath() + QStringLiteral("/%1-%2.sock").arg(window).arg(getuid())
                             : runtime + "/" + window + ".sock";
}

bool Instance::handOff(const QStringList &asked, const QString &name) {
    QLocalSocket socket;
    socket.connectToServer(name);
    if (!socket.waitForConnected(500))
        return false;
    socket.write((asked.join('\n') + '\n').toUtf8());
    socket.waitForBytesWritten(1000);
    socket.disconnectFromServer();
    return true;
}

// A socket left by a window that crashed is taken over.
bool Instance::listen() {
    QLocalServer::removeServer(m_name);
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    return m_server.listen(m_name);
}
