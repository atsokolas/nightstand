// Follows Omarchy's own apps (MIT, David Heinemeier Hansson).
#include "look.h"

#include <QCoreApplication>
#include <QKeySequence>
#include <QQuickWindow>
#include <QTimer>

static const char *const Shot = "OMARCHY_LOOK_SCREENSHOT";

bool Look::asked() { return qEnvironmentVariableIsSet(Shot); }

void Look::at(QQuickWindow *window) {
    if (!asked()) return;
    const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
    if (size.size() == 2) window->resize(size[0].toInt(), size[1].toInt());
    int wait = 800;
    for (const auto &key : qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts)) {
        QTimer::singleShot(wait, window, [window, key = QKeySequence(key)] {
            for (QObject *shortcut : window->findChildren<QObject *>()) {
                if (!shortcut->inherits("QQuickShortcut") || !shortcut->property("enabled").toBool()) continue;
                auto sequences = shortcut->property("sequences").toList();
                sequences.append(shortcut->property("sequence"));
                for (const auto &one : sequences)
                    if (!one.toString().isEmpty() && QKeySequence(one.toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        return;
                    }
            }
        });
        wait += 300;
    }
    const QString delay = qEnvironmentVariable("OMARCHY_LOOK_DELAY_MS", "1500");
    QTimer::singleShot(wait + delay.toInt(), window, [window] {
        window->grabWindow().save(qEnvironmentVariable(Shot));
        QCoreApplication::quit();
    });
}
