import QtQuick
import QtQuick.Controls

// The line down the page's margin, as on noeis.io: how far through the piece
// you are and the minutes left, a tick for each passage you keep, and a handle
// to pull the page by.
Item {
    id: rail
    property bool roomy: false
    property real through: 0
    property int minutes: 0
    signal sought(real to)
    signal letGo()
    width: roomy ? 100 : 14

    Rectangle {
        x: 6
        width: 2
        height: parent.height
        color: theme.foreground
        opacity: 0.2
    }
    Rectangle {
        x: 6
        width: 2
        height: handle.y
        color: theme.accent
    }
    Rectangle {
        id: handle
        x: 3
        y: rail.through * (parent.height - height)
        width: 7
        height: 24
        radius: Math.min(4, theme.radius)
        color: theme.accent
    }
    MouseArea {
        width: 14
        height: parent.height
        cursorShape: Qt.SizeVerCursor
        function seek(y) { rail.sought(Math.max(0, Math.min(1, (y - handle.height / 2) / (height - handle.height)))) }
        onPressed: mouse => seek(mouse.y)
        onPositionChanged: mouse => seek(mouse.y)
        onReleased: rail.letGo()
    }

    Repeater {
        model: reader.kept
        Rectangle {
            required property int modelData
            x: rail.roomy ? -14 : 0
            y: reader.through(modelData) * (rail.height - handle.height) + handle.height / 2 - height / 2
            width: rail.roomy ? 12 : 5
            height: over.hovered ? 7 : 4
            radius: 1
            color: theme.accent
            opacity: 0.7
            HoverHandler { id: over; margin: 5; cursorShape: Qt.PointingHandCursor }
            TapHandler { margin: 5; onTapped: reader.moveTo(parent.modelData) }
        }
    }

    Column {
        visible: rail.roomy
        x: 20
        y: Math.max(0, Math.min(rail.height - height, handle.y + (handle.height - height) / 2))
        Label {
            text: Math.floor(rail.through * 100) + "%"
            font.weight: Font.DemiBold
        }
        Label {
            visible: rail.through < 1
            text: rail.minutes ? qsTr("%1 min left").arg(rail.minutes) : "< " + qsTr("%1 min left").arg(1)
            textFormat: Text.PlainText
            opacity: 0.62
            font.pixelSize: 12 * theme.textScale
        }
    }
}
