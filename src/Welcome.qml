import QtQuick
import QtQuick.Controls

// With no account and nothing open: the one key to know, and what you already
// keep, which it then finds.
Column {
    id: welcome
    property string face
    property real muted
    signal chosen()

    spacing: 32
    component Line: Label {
        width: welcome.width
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
    }
    component Choice: Button {
        flat: true
        highlighted: true
        focusPolicy: Qt.TabFocus
        font.capitalization: Font.MixedCase
        Keys.onReturnPressed: click()
        Keys.onEnterPressed: click()
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }

    Line {
        text: qsTr("Keep what you read, and find it again from any app.")
        font.family: welcome.face
        font.pixelSize: 32
        lineHeight: 1.15
    }
    Column {
        visible: key.set || key.free
        spacing: 4
        Line { text: qsTr("Highlight some words anywhere, then press %1.").arg("Super+Alt+M") }
        Choice {
            visible: key.free
            text: qsTr("Set this key")
            onClicked: key.bind()
        }
    }
    Column {
        spacing: 4
        Line { text: qsTr("Bring in what you already keep") }
        Repeater {
            model: nearby
            Choice {
                required property var modelData
                text: modelData.name
                onClicked: reader.openFile(modelData.path)
            }
        }
        Line {
            text: qsTr("Drop a Kindle or Readwise export here, or a folder of notes.")
            opacity: welcome.muted
        }
    }
    Choice {
        text: qsTr("Open a book or document") + "  ·  Ctrl+O"
        onClicked: welcome.chosen()
    }
    Line {
        visible: text !== ""
        text: reader.line
        color: theme.accent
    }
    Line {
        text: qsTr("It stays on this desktop. Connect Noeis on the bar to sync your passages.")
        opacity: welcome.muted
        font.pixelSize: 12
    }
}
