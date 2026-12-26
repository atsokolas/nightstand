import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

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
        anchors.left: parent.left  // which mirrors, as a Column alone does not
        Material.roundedScale: theme.radius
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
        font.pixelSize: 32 * theme.textScale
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
        Choice {
            text: reader.borrowed ? qsTr("Give back the borrowed shelf") : qsTr("Nothing yet? Borrow a shelf of old books")
            onClicked: reader.borrow(!reader.borrowed)
        }
    }
    // Words to try the key on, which the shelf has an answer to.
    Column {
        visible: reader.borrowed && key.set
        spacing: 8
        Line { text: qsTr("Now highlight this line, and press %1.").arg("Super+Alt+M") }
        TextEdit {
            width: welcome.width
            text: "I never notice how much time I lose."
            readOnly: true
            selectByMouse: true
            persistentSelection: true
            wrapMode: Text.Wrap
            color: theme.accent
            selectionColor: theme.accent
            selectedTextColor: theme.background
            font.family: welcome.face
            font.pixelSize: 22 * theme.textScale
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
        font.pixelSize: 12 * theme.textScale
    }
}
