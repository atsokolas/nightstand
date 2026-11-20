#pragma once

#include <QJsonObject>
#include <QObject>
#include <functional>

// The one door to Noeis. Every answer comes back as (status, reply); status 0
// is "not reached", whether the network was down, the deadline passed or the
// answer was too large to hold. Tests stand a fake in its place.
class Transport : public QObject {
    Q_OBJECT
public:
    using Done = std::function<void(int status, const QJsonObject &reply)>;
    using QObject::QObject;

    virtual bool connected() const = 0;
    // A body is sent with anything but GET.
    virtual void send(const QString &method, const QString &path, const QJsonObject &body, Done done) = 0;
    // A file into the Library, as noeis-open brings one.
    virtual void upload(const QString &file, Done done) = 0;
};
