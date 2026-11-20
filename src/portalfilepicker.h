#pragma once

#include <QVariantMap>

#include "filepicker.h"

class QDBusPendingCallWatcher;

// The desktop's own file chooser, through xdg-desktop-portal's FileChooser,
// so the dialog is Omarchy's and never Qt's. Follows Omacut's
// portalfilepicker (MIT, David Heinemeier Hansson), kept to opening one file.
class PortalFilePicker : public FilePicker {
    Q_OBJECT

public:
    explicit PortalFilePicker(QObject *parent = nullptr);

    void open() override;

private slots:
    void handleResponse(uint response, const QVariantMap &results);

private:
    bool listen(const QString &path);
    void clearPending();
    void fail();

    QString m_pendingPath;
    // Bumped per request, so a late reply for a replaced request is ignored.
    int m_generation = 0;
    QDBusPendingCallWatcher *m_pendingWatcher = nullptr;
};
