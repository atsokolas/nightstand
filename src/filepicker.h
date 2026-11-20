#pragma once

#include <QObject>
#include <QUrl>

// Choosing a book to open, behind an interface so tests can stand a fake in
// for the desktop portal. Follows Omacut (MIT, David Heinemeier Hansson).
class FilePicker : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    virtual void open() = 0;

signals:
    void selected(const QUrl &url);
    void failed(const QString &message);
};
