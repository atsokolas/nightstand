import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A small window over whatever you are doing, in the theme. Its size is fixed,
// so Hyprland floats it.
ApplicationWindow {
    // A piece to read, at a passage of it, or the file here it is from.
    signal opened(string article, string passage, string file)

    title: "Noeis"
    width: 720
    height: 520
    minimumWidth: width
    maximumWidth: width
    minimumHeight: height
    maximumHeight: height
    visible: true
    color: theme.background
    font.pixelSize: 14 * theme.textScale
    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.foreground: theme.foreground
    Material.background: theme.background
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
}
