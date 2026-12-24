// Follows Omacut's src/portalfilepicker.cpp (MIT, David Heinemeier Hansson).
#include "portalfilepicker.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QRandomGenerator>
#include <QStandardPaths>

namespace {
const QString Portal = QStringLiteral("org.freedesktop.portal.Desktop");
const QString Request = QStringLiteral("org.freedesktop.portal.Request");

// The portal's filter: (name, [(0 glob | 1 mime type, pattern)]).
struct Rule { uint type; QString pattern; };
struct Filter { QString name; QList<Rule> rules; };

QDBusArgument &operator<<(QDBusArgument &argument, const Rule &rule) {
    argument.beginStructure();
    argument << rule.type << rule.pattern;
    argument.endStructure();
    return argument;
}
const QDBusArgument &operator>>(const QDBusArgument &argument, Rule &rule) {
    argument.beginStructure();
    argument >> rule.type >> rule.pattern;
    argument.endStructure();
    return argument;
}
QDBusArgument &operator<<(QDBusArgument &argument, const Filter &filter) {
    argument.beginStructure();
    argument << filter.name << filter.rules;
    argument.endStructure();
    return argument;
}
const QDBusArgument &operator>>(const QDBusArgument &argument, Filter &filter) {
    argument.beginStructure();
    argument >> filter.name >> filter.rules;
    argument.endStructure();
    return argument;
}

// What nightstand reads, the same kinds Document opens and Import brings in.
Filter books() {
    return {QCoreApplication::translate("PortalFilePicker", "Books and documents"),
            {{1, "application/epub+zip"}, {1, "application/pdf"}, {1, "text/markdown"},
             {0, "*.epub"}, {0, "*.pdf"}, {0, "*.md"}, {0, "*.markdown"}, {0, "*.txt"}, {0, "*.csv"}}};
}

QByteArray folder() {
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    QByteArray bytes = (QDir(documents).exists() ? documents : QDir::homePath()).toUtf8();
    bytes.append('\0');
    return bytes;
}
}

Q_DECLARE_METATYPE(Rule)
Q_DECLARE_METATYPE(Filter)

PortalFilePicker::PortalFilePicker(QObject *parent) : FilePicker(parent) {
    qDBusRegisterMetaType<Rule>();
    qDBusRegisterMetaType<QList<Rule>>();
    qDBusRegisterMetaType<Filter>();
    qDBusRegisterMetaType<QList<Filter>>();
}

void PortalFilePicker::fail() {
    clearPending();
    emit failed(tr("The file chooser could not be opened."));
}

bool PortalFilePicker::listen(const QString &path) {
    m_pendingPath = path;
    return QDBusConnection::sessionBus().connect(Portal, path, Request, "Response", this,
                                                 SLOT(handleResponse(uint,QVariantMap)));
}

void PortalFilePicker::open() {
    // A request whose answer never came (the portal died with the dialog up)
    // must not wedge every later one: close it best-effort and replace it.
    if (!m_pendingPath.isEmpty()) {
        QDBusInterface(Portal, m_pendingPath, Request, QDBusConnection::sessionBus()).asyncCall("Close");
        clearPending();
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    QDBusInterface chooser(Portal, "/org/freedesktop/portal/desktop", "org.freedesktop.portal.FileChooser", bus);
    if (!chooser.isValid())
        return fail();

    // Listen where the portal will answer, derived from our token, before
    // asking, so the answer cannot slip past.
    const QString token = QStringLiteral("nightstand_%1").arg(QRandomGenerator::global()->generate());
    const QString sender = bus.baseService().mid(1).replace('.', '_');
    if (!listen(QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token)))
        return fail();

    const Filter filter = books();
    const QVariantMap options{{"handle_token", token}, {"accept_label", tr("Open")}, {"modal", true},
                              {"multiple", false}, {"current_folder", folder()},
                              {"filters", QVariant::fromValue(QList<Filter>{filter})},
                              {"current_filter", QVariant::fromValue(filter)}};
    const int generation = ++m_generation;
    auto *watcher = new QDBusPendingCallWatcher(
        chooser.asyncCall("OpenFile", QString(), tr("Open a book or document"), options), this);
    m_pendingWatcher = watcher;
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, generation] {
        QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        watcher->deleteLater();
        if (m_pendingWatcher == watcher)
            m_pendingWatcher = nullptr;
        if (generation != m_generation || m_pendingPath.isEmpty())
            return;
        if (reply.isError())
            return fail();
        // Older portals may answer at a path other than the one predicted.
        if (const QString actual = reply.value().path(); actual != m_pendingPath) {
            QDBusConnection::sessionBus().disconnect(Portal, m_pendingPath, Request, "Response", this,
                                                     SLOT(handleResponse(uint,QVariantMap)));
            if (!listen(actual))
                fail();
        }
    });
}

void PortalFilePicker::handleResponse(uint response, const QVariantMap &results) {
    clearPending();
    const QStringList uris = results.value("uris").toStringList();
    if (response == 0 && !uris.isEmpty())
        emit selected(QUrl(uris.first()));
}

void PortalFilePicker::clearPending() {
    if (m_pendingWatcher) {
        m_pendingWatcher->deleteLater();
        m_pendingWatcher = nullptr;
    }
    if (!m_pendingPath.isEmpty())
        QDBusConnection::sessionBus().disconnect(Portal, m_pendingPath, Request, "Response", this,
                                                 SLOT(handleResponse(uint,QVariantMap)));
    m_pendingPath.clear();
}
