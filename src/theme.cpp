
// Theme watching follows Omacut (MIT, David Heinemeier Hansson).
#include "theme.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>
#include <cmath>

Theme::Theme(const QString &directory, QObject *parent, const QString &hyprland)
    : QObject(parent),
      m_directory(directory.isEmpty() ? QDir::homePath() + "/.local/state/omarchy/current" : directory),
      m_config(directory.isEmpty() ? QDir::homePath() + "/.config/omarchy" : directory),
      m_hyprland(hyprland) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_debounce, &QTimer::timeout, this, &Theme::reload);

    // Hyprland says when its configuration changes, so it is asked only then.
    // Without Hyprland the corners stay sharp, like Omarchy's default.
    if (const QString running = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE"); hyprland.isEmpty() && directory.isEmpty() && !running.isEmpty())
        m_hyprland = qEnvironmentVariable("XDG_RUNTIME_DIR") + "/hypr/" + running;
    if (!m_hyprland.isEmpty()) {
        connect(&m_events, &QLocalSocket::readyRead, this, [this] {
            while (m_events.canReadLine())
                if (m_events.readLine().startsWith("configreloaded")) refreshRounding();
        });
        // Asked on every connection, since a reload may have come between; and
        // one that drops is tried again, less often each time.
        m_reconnect.setSingleShot(true);
        m_reconnect.setInterval(1000);
        connect(&m_events, &QLocalSocket::connected, this, [this] {
            m_reconnect.setInterval(1000);
            refreshRounding();
        });
        connect(&m_events, &QLocalSocket::disconnected, &m_reconnect, qOverload<>(&QTimer::start));
        connect(&m_events, &QLocalSocket::errorOccurred, &m_reconnect, qOverload<>(&QTimer::start));
        const auto listen = [this] {
            m_reconnect.setInterval(std::min(m_reconnect.interval() * 2, 60000));
            m_events.abort();
            m_events.connectToServer(m_hyprland + "/.socket2.sock", QIODevice::ReadOnly);
        };
        connect(&m_reconnect, &QTimer::timeout, this, listen);
        listen();
    }
    reload();
}

// Corners follow Hyprland's effective rounding, which themes and personal
// overrides can both set, so ask it rather than reading its config.
void Theme::refreshRounding() {
    if (m_hyprland.isEmpty()) return;
    auto *asked = new QLocalSocket(this);
    connect(asked, &QLocalSocket::connected, asked, [asked] { asked->write("j/getoption decoration:rounding"); });
    connect(asked, &QLocalSocket::errorOccurred, asked, &QObject::deleteLater);
    connect(asked, &QLocalSocket::disconnected, this, [this, asked] {
        const auto value = QJsonDocument::fromJson(asked->readAll()).object().value("int");
        if (value.toInt(-1) < 0 || value.toInt() == m_radius) return;
        m_radius = value.toInt();
        emit changed();
    });
    asked->connectToServer(m_hyprland + "/.socket.sock");
}

// Omarchy's default, Tokyo Night, stands in until the file holds a usable pair,
// and selection falls back to the lighter background, as the plugin does.
QHash<QString, QString> Theme::readColors(const QString &path) {
    QHash<QString, QString> colors{{"accent", "#7aa2f7"}, {"background", "#1a1b26"},
                                   {"foreground", "#a9b1d6"}, {"selection", "#292e42"}};
    QFile file(path);
    if (!QFileInfo::exists(path) || !file.open(QIODevice::ReadOnly))
        return colors;
    static const QRegularExpression pair(R"re(^\s*([a-z0-9_]+)\s*=\s*["']?(#[0-9a-fA-F]{6})\b)re",
                                         QRegularExpression::MultilineOption);
    QHash<QString, QString> found;
    for (auto it = pair.globalMatch(QString::fromUtf8(file.readAll())); it.hasNext();) {
        const auto match = it.next();
        found.insert(match.captured(1), match.captured(2).toLower());
    }
    // Older and hand-made themes have other names for some.
    static const QList<QStringList> others{{"background", "bg", "color0"}, {"foreground", "fg", "color7"},
                                           {"red", "color1"}, {"green", "color2"}, {"yellow", "color3"},
                                           {"selection", "selection_background", "lighter_background", "background"},
                                           {"accent", "foreground"}};
    for (const auto &names : others)
        for (const auto &name : names)
            if (found.contains(name) && !found.contains(names.first())) found.insert(names.first(), found.value(name));
    if (!found.contains("background") || !found.contains("foreground"))
        return colors;
    return found;
}

int Theme::readTextSize(const QString &path) {
    QFile file(path);
    if (!QFileInfo::exists(path) || !file.open(QIODevice::ReadOnly)) return 0;
    static const QRegularExpression size(R"re(^\s*\[font\][^\[]*^\s*base-size\s*=\s*(\d+))re", QRegularExpression::MultilineOption);
    return size.match(QString::fromUtf8(file.readAll())).captured(1).toInt();
}

// Black or white, whichever reads on the accent (WCAG relative luminance).
QString Theme::accentForeground() const {
    const QColor c(accent());
    auto linear = [](double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    const double luminance = .2126 * linear(c.redF()) + .7152 * linear(c.greenF()) + .0722 * linear(c.blueF());
    return luminance > .179 ? "black" : "white";
}

QString Theme::fragment() const {
    // window=clear: this window paints the desktop's background where the page leaves a plain wall clear.
    QString said = "omarchy-colors&window=clear";
    for (const auto &[name, ours] : {std::pair("background", "background"), {"foreground", "foreground"}, {"accent", "accent"},
                                     {"color1", "red"}, {"color2", "green"}, {"color3", "yellow"}})
        if (const QString hex = color(ours).mid(1); !hex.isEmpty())
            said += QStringLiteral("&%1=%2").arg(name, hex);
    return said;
}

void Theme::reload() {
    refreshRounding();
    const auto paths = m_watcher.files() + m_watcher.directories();
    if (!paths.isEmpty())
        m_watcher.removePaths(paths);

    // A theme switch replaces symlinks and files, so watch the parents too and
    // re-arm after every change. Watching the nearest existing ancestor means
    // installing Omarchy later works without restarting the app.
    QString ancestor = m_directory;
    while (!QFileInfo::exists(ancestor) && ancestor != "/")
        ancestor = QFileInfo(ancestor).absolutePath();
    QStringList candidates{ancestor, QFileInfo(ancestor).absolutePath(), m_directory,
                           m_directory + "/theme", m_directory + "/theme/colors.toml",
                           m_config, m_config + "/shell.toml"};
    candidates.removeDuplicates();
    for (const auto &path : candidates)
        if (QFileInfo::exists(path))
            m_watcher.addPath(path);

    const auto colors = readColors(m_directory + "/theme/colors.toml");
    const QString wallpaper = QFileInfo(m_directory + "/background").canonicalFilePath();
    // Yours over the theme's, as Omarchy has it.
    const int size = readTextSize(m_config + "/shell.toml"), themes = readTextSize(m_directory + "/theme/shell.toml");
    const qreal textScale = (size ? size : themes ? themes : 12) / 12.0;
    if (colors != m_colors || wallpaper != m_wallpaper || textScale != m_textScale) {
        m_colors = colors;
        m_wallpaper = wallpaper;
        m_textScale = textScale;
        emit changed();
    }
}

QString Theme::wallpaper() const {
    return m_wallpaper.isEmpty() ? QString() : QUrl::fromLocalFile(m_wallpaper).toString();
}
