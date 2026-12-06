#pragma once

#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QProcess>
#include <QTimer>

// The Omarchy theme, live: a reader wears the theme's own page and ink, not
// only its accent, so the window reads like the terminal beside it.
class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString accent READ accent NOTIFY changed)
    Q_PROPERTY(QString accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(QString background READ background NOTIFY changed)
    Q_PROPERTY(QString foreground READ foreground NOTIFY changed)
    Q_PROPERTY(QString selection READ selection NOTIFY changed)
    Q_PROPERTY(QString fragment READ fragment NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)
    Q_PROPERTY(QString wallpaper READ wallpaper NOTIFY changed)

public:
    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr, const QString &hyprctl = {});
    ~Theme() override;

    QString accent() const { return color("accent"); }
    QString background() const { return color("background"); }
    QString foreground() const { return color("foreground"); }
    QString selection() const { return color("selection"); }
    QString accentForeground() const;
    // The theme as the fragment noeis.io reads: its own names for Omarchy's.
    QString fragment() const;
    int radius() const { return m_radius; }
    // The desktop's background, as a file URL, or '' without one.
    QString wallpaper() const;

    // A theme's hex colours by name; Omarchy's fallbacks fill what it lacks.
    static QHash<QString, QString> readColors(const QString &path);

signals:
    void changed();

private:
    QString color(const QString &name) const { return m_colors.value(name); }
    void reload();
    void refreshRounding();

    QString m_directory;
    QHash<QString, QString> m_colors = readColors({});
    QString m_wallpaper;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_hyprctl;
    int m_radius = 0;
    QProcess m_roundingProcess;
    QTimer m_roundingPoll, m_roundingTimeout;
};
