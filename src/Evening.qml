import QtQuick
import QtQuick.Controls

// Five minutes with what you keep, one thing at a time, each answered with a
// key or passed, and then it ends.
Small {
    id: win
    readonly property var card: evening.card
    readonly property bool over: !evening.left

    Item {
        id: table
        anchors.fill: parent
        focus: true
        Keys.onPressed: event => {
            event.accepted = true
            if ([Qt.Key_Escape, Qt.Key_Q].includes(event.key) || win.over) return win.close()
            switch (event.text.toLowerCase()) {
            case "+": case "=": return evening.answer(true)
            case "-": return evening.answer(false)
            case "a": return win.card.passage ? why.start() : undefined
            case "o": return win.opened(win.card.article, win.card.passage ? win.card.id : "", win.card.file || "")
            case " ": return evening.pass()
            }
        }

        component Line: Label {
            width: parent.width
            visible: text !== ""
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            elide: Text.ElideRight
        }
        Column {
            visible: !win.over
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: 40
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: -24
            spacing: 12
            Line {
                text: win.card.passage ? win.card.when || "" : [win.card.from, win.card.lead].filter(part => part).join("  ·  ")
                color: theme.accent
                maximumLineCount: 2
                font.pixelSize: 13 * theme.textScale
            }
            Line {
                text: win.card.text || ""
                maximumLineCount: 9
                font.family: "Noto Serif"
                font.pixelSize: 19 * theme.textScale
                lineHeight: 1.3
            }
            Line { text: win.card.note || ""; color: theme.accent; maximumLineCount: 3 }
            Line {
                text: (win.card.passage ? win.card.title : win.card.source) || ""
                maximumLineCount: 2
                opacity: 0.62
                font.pixelSize: 13 * theme.textScale
            }
            Line {
                text: win.card.says ? qsTr("Here: “%1”").arg(win.card.says) : ""
                maximumLineCount: 4
                font.family: "Noto Serif"
                font.pixelSize: 16 * theme.textScale
            }
        }
        Label {
            anchors.centerIn: parent
            visible: win.over
            text: qsTr("That is all for tonight.")
            font.family: "Noto Serif"
            font.pixelSize: 19 * theme.textScale
        }
    }

    Field {
        id: why
        anchors.bottom: keys.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 16
        visible: false
        placeholderText: qsTr("Keep it with a note")
        function start() {
            visible = true
            forceActiveFocus()
        }
        function finish(keep) {
            if (keep) evening.note(text)
            text = ""
            visible = false
            table.forceActiveFocus()
        }
        Keys.onReturnPressed: finish(true)
        Keys.onEnterPressed: finish(true)
        Keys.onEscapePressed: finish(false)
    }
    Label {
        id: keys
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.margins: 16
        visible: !win.over
        text: (win.card.passage ? [["+", qsTr("Still true")], ["−", qsTr("Not any more")], ["a", qsTr("Keep it with a note")]]
                                : [["+", qsTr("Keep the connection")], ["−", qsTr("Strike it")]])
            .concat([["Space", qsTr("Not now")], ["o", qsTr("Open")]]).map(one => one.join("  ")).join("      ")
        opacity: 0.62
        font.pixelSize: 12 * theme.textScale
    }
    Label {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 16
        visible: !win.over
        text: evening.left
        opacity: 0.5
        font.pixelSize: 12 * theme.textScale
    }
}
