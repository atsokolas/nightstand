#pragma once

#include <QObject>

// The key that asks what you keep, from any app. Yours are written in
// Omarchy's bindings.lua, so this one is too, and only when you say so.
class Key : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool set READ set NOTIFY changed)
    Q_PROPERTY(bool free READ free NOTIFY changed)

public:
    using QObject::QObject;

    // Whether a key asks already, and whether this one is there to be had.
    bool set() const;
    bool free() const;
    Q_INVOKABLE void bind();

    static QString path();

signals:
    void changed();
};
