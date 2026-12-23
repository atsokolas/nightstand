import QtQuick
import QtQuick.Shapes
import QtQuick.Controls
import QtQuick.Controls.Material

// The way from room to room, over noeis.io and the reading window alike.
Item {
    id: bar
    property list<var> places
    property int current: 0
    property bool searchable: false
    signal chosen(int place)
    signal searched()

    implicitHeight: 48

    // The woven N, its rear strand fainter than the one in front.
    Shape {
        id: mark
        readonly property real unit: 16 / 384
        anchors.left: parent.left
        anchors.leftMargin: 16
        anchors.verticalCenter: parent.verticalCenter
        width: 16
        height: 16
        LayoutMirroring.enabled: false
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeWidth: -1
            fillColor: Qt.alpha(theme.accent, 0.72)
            scale: Qt.size(mark.unit, mark.unit)
            PathSvg { path: "M0 384V282c0-63 36-103 99-130l57 75c-47 16-69 39-69 75v82ZM221 107C262 36 307 0 384 0v112c0 67-36 109-99 134Z" }
        }
        ShapePath {
            strokeWidth: -1
            fillColor: theme.accent
            scale: Qt.size(mark.unit, mark.unit)
            PathSvg { path: "M0 0c107 0 156 76 213 153 57 78 104 119 171 119v112c-107 0-163-76-219-153C110 155 68 112 0 112Z" }
        }
    }

    component Place: AbstractButton {
        id: place
        property bool here: false
        height: bar.height
        padding: 6
        focusPolicy: Qt.NoFocus
        hoverEnabled: true
        contentItem: Label {
            text: place.text
            textFormat: Text.PlainText
            verticalAlignment: Text.AlignVCenter
            font.pixelSize: 13
            color: place.here ? theme.accent : theme.foreground
            opacity: place.here || place.hovered ? 1 : 0.72
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }

    // In a window too narrow for every place, the row slides.
    ListView {
        id: row
        anchors.left: mark.right
        anchors.leftMargin: 11
        anchors.right: search.visible ? search.left : parent.right
        anchors.rightMargin: 8
        height: parent.height
        orientation: ListView.Horizontal
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        model: bar.places.slice(1)
        currentIndex: bar.current - 1
        highlightMoveDuration: 0
        delegate: Place {
            required property var modelData
            required property int index
            text: modelData.name
            here: index + 1 === bar.current
            onClicked: bar.chosen(index + 1)
        }
        WheelHandler {
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onWheel: event => row.contentX = Math.max(0, Math.min(row.contentWidth - row.width, row.contentX - event.angleDelta.y - event.angleDelta.x))
        }
    }

    Place {
        id: search
        visible: bar.searchable
        anchors.right: parent.right
        anchors.rightMargin: 10
        text: qsTr("Search")
        onClicked: bar.searched()
    }

    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: theme.foreground
        opacity: 0.12
    }
}
