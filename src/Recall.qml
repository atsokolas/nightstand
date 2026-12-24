import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// What you keep, over whatever you are doing: ask, choose, and it is pasted
// where you were, with its source. Its size is fixed, so Hyprland floats it.
ApplicationWindow {
    id: win
    // The words highlighted in the app you came from.
    property string heard: ""
    signal pasted(string quote)
    signal opened(string article, string passage)

    title: "Noeis"
    width: 720
    height: 520
    minimumWidth: width
    maximumWidth: width
    minimumHeight: height
    maximumHeight: height
    visible: true
    color: theme.background
    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.foreground: theme.foreground
    Material.background: theme.background
    Material.roundedScale: theme.radius
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    onHeardChanged: if (!words.text) {
        words.text = heard
        words.selectAll()
    }

    TextField {
        id: words
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 16
        focus: true
        placeholderText: qsTr("What do you keep about this?")
        onTextChanged: {
            recall.ask(text)
            list.currentIndex = 0
        }
        Keys.onDownPressed: list.incrementCurrentIndex()
        Keys.onUpPressed: list.decrementCurrentIndex()
        Keys.onEscapePressed: win.close()
        Keys.onReturnPressed: event => win.choose(event.modifiers & Qt.ControlModifier)
        Keys.onEnterPressed: event => win.choose(event.modifiers & Qt.ControlModifier)
    }
    function choose(open) {
        const passage = recall.found[list.currentIndex]
        if (!passage) return
        if (open) opened(passage.article, passage.id)
        else pasted(recall.quote(list.currentIndex))
    }

    ListView {
        id: list
        anchors.top: words.bottom
        anchors.bottom: keys.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 16
        spacing: 4
        clip: true
        model: recall.found
        highlightMoveDuration: 0
        delegate: Rectangle {
            id: row
            required property var modelData
            required property int index
            width: list.width
            height: column.implicitHeight + 20
            radius: Math.min(4, theme.radius)
            color: ListView.isCurrentItem ? theme.selection : "transparent"
            Column {
                id: column
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: 12
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                component Line: Label {
                    width: parent.width
                    visible: text !== ""
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                }
                Line {
                    text: row.modelData.text
                    wrapMode: Text.Wrap
                    maximumLineCount: row.ListView.isCurrentItem ? 8 : 2
                    font.family: "Noto Serif"
                    font.pixelSize: 16
                    lineHeight: 1.3
                }
                Line { text: row.modelData.note; color: theme.accent }
                Line {
                    text: [row.modelData.title, row.modelData.when].filter(part => part).join("  ·  ")
                    opacity: 0.62
                    font.pixelSize: 12
                }
            }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: { list.currentIndex = row.index; words.forceActiveFocus() }
                onDoubleClicked: win.choose(false)
            }
        }
    }
    Label {
        anchors.centerIn: list
        visible: words.text !== "" && !list.count
        text: recall.ready ? qsTr("Nothing you keep says that.") : qsTr("Opening…")
        opacity: 0.62
    }
    Label {
        id: keys
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.margins: 16
        text: "Enter  " + qsTr("Paste it with its source") + "      Ctrl+Enter  " + qsTr("Open")
        opacity: 0.5
        font.pixelSize: 12
    }
}
