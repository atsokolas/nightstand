import QtQuick
import QtQuick.Controls

// What you keep, over whatever you are doing: ask, choose, and it is pasted
// where you were, with its source; or keep the words you highlighted, and why.
Small {
    id: win
    // The words highlighted in the app you came from.
    property string heard: ""
    signal pasted(string quote)
    signal kept(string text, string note)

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
        placeholderText: recall.desk || qsTr("What do you keep about this?")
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
        if (open) opened(passage.article, passage.id, passage.file || "")
        else pasted(recall.quote(list.currentIndex))
    }

    ListView {
        id: list
        anchors.top: words.bottom
        anchors.bottom: why.top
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
        visible: (words.text || recall.desk) && !list.count
        text: recall.ready ? qsTr("Nothing you keep says that.") : qsTr("Opening…")
        opacity: 0.62
    }
    TextField {
        id: why
        readonly property string keeping: win.heard || words.text.trim()
        anchors.bottom: keys.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 16
        enabled: keeping.length > 2
        placeholderText: "Tab  " + qsTr("Keep it with a note")
        Keys.onEscapePressed: words.forceActiveFocus()
        Keys.onReturnPressed: win.kept(keeping, text)
        Keys.onEnterPressed: win.kept(keeping, text)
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
