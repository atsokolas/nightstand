import QtQuick
import QtQml.Models
import QtQuick.Controls
import QtQuick.Controls.Material

// The reading window: your nightstand on the left, the piece on the right, in
// the theme's page and ink. The keyboard does the reading.
ApplicationWindow {
    id: win
    width: 1120
    height: 780
    minimumWidth: 420
    minimumHeight: 320
    visible: true
    title: reader.title ? reader.title + " — nightstand" : "nightstand"
    color: theme.background

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.foreground: theme.foreground
    Material.background: theme.background
    Material.roundedScale: theme.radius

    property bool help: false
    property bool noting: false
    readonly property real muted: 0.62
    readonly property bool wide: width >= 760
    readonly property int gutter: 24
    readonly property var keys: [
        ["j  k", qsTr("Next and previous paragraph")],
        ["n  p", qsTr("Next and previous piece")],
        ["h", qsTr("Keep this paragraph")],
        ["a", qsTr("Keep it with a note")],
        ["o", qsTr("Open it on noeis.io")],
        ["Ctrl+O", qsTr("Open a book or document")],
        // noeis.io's rooms, by their names there.
        ["1–5", "Library, Think, Wiki, Judgment, Editions"],
        ["q", qsTr("Quit")],
        ["?", qsTr("These keys")]
    ]

    onClosing: reader.stopHere()

    // Reading keys rest while a note is being written.
    component ReadingKey: Shortcut {
        context: Qt.ApplicationShortcut
        enabled: !win.noting
    }
    ReadingKey { sequences: ["J", "Down"]; onActivated: { reader.step(1); win.reveal() } }
    ReadingKey { sequences: ["K", "Up"]; onActivated: { reader.step(-1); win.reveal() } }
    ReadingKey { sequence: "N"; onActivated: reader.turn(1) }
    ReadingKey { sequence: "P"; onActivated: reader.turn(-1) }
    ReadingKey { sequence: "H"; onActivated: reader.keep("") }
    ReadingKey { sequence: "A"; enabled: !win.noting && reader.blocks.length > 0; onActivated: { win.noting = true; note.forceActiveFocus() } }
    ReadingKey { sequence: "O"; onActivated: reader.visit(0) }
    ReadingKey { sequence: "Ctrl+O"; onActivated: reader.choose() }
    Instantiator {
        model: 5
        delegate: ReadingKey {
            required property int index
            sequence: String(index + 1)
            onActivated: reader.visit(index + 1)
        }
    }
    ReadingKey { sequence: "?"; onActivated: win.help = !win.help }
    ReadingKey { sequence: "Escape"; enabled: win.help; onActivated: win.help = false }
    ReadingKey { sequence: "Q"; onActivated: win.close() }

    // The paragraph you are on sits a third of the way down the page.
    function reveal() {
        const block = blocks.itemAt(reader.cursor)
        if (!block) return flick.contentY = 0
        const top = block.y + article.y - flick.height / 3
        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, top))
    }

    Connections {
        target: reader
        function onCursorChanged() { Qt.callLater(win.reveal) }
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        // ---- The list, beside the piece when there is room.
        Column {
            id: list
            visible: win.wide
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.margins: win.gutter
            width: win.wide ? 260 : 0
            spacing: 4

            Label {
                text: qsTr("NIGHTSTAND")
                opacity: win.muted
                font.pixelSize: 12
                font.letterSpacing: 1.2
                bottomPadding: 6
            }

            Repeater {
                model: reader.rows

                Rectangle {
                    id: row
                    required property var modelData
                    required property int index
                    width: list.width
                    height: rowText.implicitHeight + 12
                    radius: Math.min(4, theme.radius)
                    color: reader.index === index ? theme.selection : "transparent"

                    Column {
                        id: rowText
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.margins: 8
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2

                        Label {
                            width: parent.width
                            text: row.modelData.title
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                        Label {
                            width: parent.width
                            visible: text !== ""
                            text: [row.modelData.detail, row.modelData.minutes ? qsTr("%1 min").arg(row.modelData.minutes) : ""]
                                .filter(part => part).join("  ·  ")
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            opacity: win.muted
                            font.pixelSize: 12
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: reader.select(row.index)
                    }
                }
            }

            Label {
                text: library.waiting ? qsTr("%n waiting to sync", "", library.waiting) : qsTr("? for keys")
                textFormat: Text.PlainText
                opacity: win.muted * 0.8
                topPadding: 10
                font.pixelSize: 12
            }
        }

        // ---- The piece.
        Flickable {
            id: flick
            anchors.left: win.wide ? list.right : parent.left
            anchors.leftMargin: win.wide ? win.gutter : 0
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: noteBar.visible ? noteBar.top : parent.bottom
            contentHeight: article.y + article.height + win.gutter * 2
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Behavior on contentY {
                NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
            }

            Column {
                id: article
                // A line a reader's eye can follow, centred in what is left.
                width: Math.min(flick.width - win.gutter * 2, 680)
                anchors.horizontalCenter: parent.horizontalCenter
                y: win.gutter
                spacing: 14

                Label {
                    width: parent.width
                    visible: text !== ""
                    text: reader.line
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    opacity: win.muted
                }

                Label {
                    width: parent.width
                    visible: text !== ""
                    text: reader.title
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    font.pixelSize: 28
                    font.weight: Font.DemiBold
                }

                Label {
                    width: parent.width
                    visible: text !== ""
                    text: reader.byline
                    textFormat: Text.PlainText
                    opacity: win.muted
                }

                Repeater {
                    id: blocks
                    model: reader.blocks

                    Item {
                        id: block
                        required property var modelData
                        required property int index
                        readonly property bool quote: modelData.kind === "quote"
                        readonly property bool heading: modelData.kind === "heading"
                        readonly property bool kept: reader.kept.indexOf(index) !== -1
                        width: article.width
                        height: blockText.implicitHeight

                        // The paragraph you are on, marked in the margin; a kept one
                        // keeps a dot there.
                        Rectangle {
                            anchors.right: parent.left
                            anchors.rightMargin: 12
                            width: 2
                            height: parent.height
                            radius: 1
                            color: theme.accent
                            visible: reader.cursor === block.index
                        }
                        Rectangle {
                            anchors.right: parent.left
                            anchors.rightMargin: 20
                            y: 9
                            width: 6
                            height: 6
                            radius: 3
                            color: theme.accent
                            visible: block.kept
                        }
                        Rectangle {
                            visible: block.quote
                            anchors.left: parent.left
                            width: 2
                            height: parent.height
                            color: theme.foreground
                            opacity: 0.25
                        }

                        Label {
                            id: blockText
                            anchors.left: parent.left
                            anchors.leftMargin: block.quote ? 16 : 0
                            anchors.right: parent.right
                            text: (block.modelData.kind === "item" ? "•  " : "") + block.modelData.text
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            lineHeight: block.heading ? 1.1 : 1.45
                            font.pixelSize: block.heading ? 22 : 18
                            font.weight: block.heading ? Font.DemiBold : Font.Normal
                            font.italic: block.quote
                            topPadding: block.heading ? 10 : 0
                        }

                        Label {
                            visible: block.modelData.page > 0 && (block.index === 0 || reader.blocks[block.index - 1].page !== block.modelData.page)
                            anchors.right: parent.left
                            anchors.rightMargin: 34
                            text: block.modelData.page
                            textFormat: Text.PlainText
                            opacity: win.muted * 0.8
                            font.pixelSize: 11
                        }
                    }
                }
            }
        }

        // ---- A note, written under the paragraph it goes with.
        Rectangle {
            id: noteBar
            visible: win.noting
            anchors.bottom: parent.bottom
            anchors.left: flick.left
            anchors.right: flick.right
            height: 64
            color: theme.selection

            TextField {
                id: note
                anchors.fill: parent
                anchors.margins: 8
                placeholderText: qsTr("A note to keep with this paragraph")
                Keys.onReturnPressed: { reader.keep(text); text = ""; win.noting = false }
                Keys.onEscapePressed: { text = ""; win.noting = false }
            }
        }

        // ---- The keys, on ?.
        Rectangle {
            visible: win.help
            anchors.centerIn: parent
            width: sheet.implicitWidth + 40
            height: sheet.implicitHeight + 32
            radius: theme.radius
            color: theme.selection
            border.color: theme.accent
            border.width: 1

            Grid {
                id: sheet
                anchors.centerIn: parent
                columns: 2
                columnSpacing: 24
                rowSpacing: 8

                Repeater {
                    model: win.keys.length * 2

                    Label {
                        required property int index
                        text: win.keys[Math.floor(index / 2)][index % 2]
                        textFormat: Text.PlainText
                        color: index % 2 ? theme.foreground : theme.accent
                    }
                }
            }
        }

        // A book dropped on the window opens in it.
        DropArea {
            anchors.fill: parent
            onDropped: drop => { if (drop.hasUrls) reader.openFile(decodeURIComponent(drop.urls[0].toString().replace(/^file:\/\//, ""))) }
        }
    }
}
