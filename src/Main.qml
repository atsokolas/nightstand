import QtQuick
import QtQml.Models
import QtQuick.Controls
import QtQuick.Controls.Material
import QtCore

// The bar, and under it a room of noeis.io or, once you open a piece there, the
// reading window: what waits on the left, the piece on the right, in the theme's page and ink,
// and what it added after the last paragraph. The keyboard does the reading.
ApplicationWindow {
    id: win
    width: 1120
    height: 780
    minimumWidth: 420
    minimumHeight: 320
    visible: true
    title: place && room.item ? (room.item.title || "Noeis") : reader.title ? reader.title + " — Noeis" : "Noeis"
    color: theme.background

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.foreground: theme.foreground
    Material.background: theme.background
    Material.roundedScale: theme.radius

    // The reading window, which a piece opens and the bar leaves out, then
    // noeis.io's rooms and pages, by their names and addresses there.
    readonly property list<var> places: [
        { name: qsTr("Reading"), path: "" },
        { name: "Home", path: "/" },
        { name: "Library", path: "/library" },
        { name: "Books", path: "/books" },
        { name: "Think", path: "/think" },
        { name: "Wiki", path: "/wiki" },
        { name: "Editions", path: "/editions" },
        { name: "Judgment", path: "/judgment" },
        { name: "Museum", path: "/museum" },
        { name: "Work", path: "/work" },
        { name: "Connections", path: "/connections" },
        { name: "Settings", path: "/settings" },
        { name: "Handed off", path: "/away" },
        { name: "Help", path: "/how-to-use" }
    ]
    readonly property int rooms: 9
    property int place: 0
    readonly property bool reading: place === 0
    // The room you are in, or read from and go back to.
    readonly property int here: room.item ? placeOf(String(room.item.url).slice(site.length)) || 1 : 1

    // The wall you hang at noeis.io hangs here too, by noeis.io's rule for its
    // pictures (note-taker-ui/src/settings/backdrops.js and roomHours.js): a
    // painting at /walls/<id>.webp, a sky at /skies/<landscape>/<style> by day,
    // at golden hour or by night. A plain wall is your Omarchy background. A
    // room paints its own wall, leaving a plain one clear for the window's.
    readonly property bool walled: reading || Boolean(room.item && room.item.clear)
    readonly property real veil: 0.72
    property int hour: new Date().getHours()
    Timer { interval: 60000; running: true; repeat: true; onTriggered: win.hour = new Date().getHours() }
    readonly property string picture: {
        const wall = reader.wall
        if (!wall) return theme.wallpaper
        if (!wall.includes("/")) return site + "/walls/" + wall + ".webp"
        return site + "/skies/" + wall + (hour < 5 || hour >= 21 ? "-night" : hour < 8 || hour >= 17 ? "" : "-day") + ".webp"
    }

    // To a place by its number, or to a page within one. The room you read from
    // is as you left it.
    function visit(number, path) {
        if (reader.noting) return note.forceActiveFocus()
        reader.stopHere()
        help = false
        const back = reading && number === here && !path && room.item && !room.item.failed
        place = number
        if (!number) return
        room.active = true
        if (!back) room.item.go(path || places[number].path)
        room.item.forceActiveFocus()
    }
    onPlaceChanged: {
        if (place) return
        reader.readWall()
        reader.refreshReading()
        bar.forceActiveFocus()
    }
    function placeOf(path) {
        const route = path.split(/[?#]/)[0]
        const at = places.findIndex(one => one.path && (route === one.path || route.startsWith(one.path + "/")))
        return at > 0 ? at : place
    }

    property bool help: false
    readonly property bool noting: reader.noting
    readonly property string draft: noting ? note.text : ""
    readonly property real muted: 0.62
    readonly property bool wide: width >= 760
    readonly property int gutter: 24
    readonly property var keys: [
        ["j  k", qsTr("Next and previous paragraph")],
        ["n  p", qsTr("Next and previous piece")],
        ["h", qsTr("Keep this paragraph")],
        ["a", qsTr("Keep it with a note")],
        ["i  x", qsTr("Ink or strike what it added")],
        ["o", qsTr("Open it on noeis.io")],
        ["+  −", qsTr("Larger and smaller type")],
        ["[  ]", qsTr("Narrower and wider page")],
        ["f", qsTr("Book or desktop typeface")],
        ["Ctrl+O", qsTr("Open a book or document")],
        ["1–" + rooms, places.slice(1, rooms + 1).map(one => one.name).join(", ")],
        ["Ctrl+0", qsTr("Reading")],
        ["Esc", places[here].name],
        ["q", qsTr("Quit")],
        ["?", qsTr("These keys")]
    ]

    // How the page is set: a book's face or the desktop's own, its size, and how
    // many ems wide a line runs.
    Settings {
        id: page
        location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/nightstand/page.ini"
        property bool book: true
        property int size: 19
        property int ems: 34
    }
    readonly property string face: page.book ? "Noto Serif" : Qt.application.font.family
    function sized(by) { page.size = Math.max(14, Math.min(32, page.size + by)) }
    function widened(by) { page.ems = Math.max(22, Math.min(50, page.ems + by)) }

    onClosing: reader.stopHere()

    // Reading keys rest while a note is being written, and in a room.
    component ReadingKey: Shortcut {
        context: Qt.ApplicationShortcut
        enabled: win.reading && !win.noting
    }
    ReadingKey { sequences: ["J", "Down"]; onActivated: { reader.step(1); win.reveal() } }
    ReadingKey { sequences: ["K", "Up"]; onActivated: { reader.step(-1); win.reveal() } }
    ReadingKey { sequence: "N"; onActivated: reader.turn(1) }
    ReadingKey { sequence: "P"; onActivated: reader.turn(-1) }
    ReadingKey { sequence: "H"; onActivated: reader.keep("") }
    ReadingKey { sequence: "A"; enabled: win.reading && !win.noting && reader.cursor < reader.length; onActivated: { reader.noting = true; note.forceActiveFocus() } }
    ReadingKey { sequence: "O"; onActivated: if (reader.path()) win.visit(win.placeOf(reader.path()) || 2, reader.path()) }
    ReadingKey { sequence: "I"; onActivated: reader.ink() }
    ReadingKey { sequence: "X"; onActivated: reader.strike() }
    ReadingKey { sequences: ["+", "="]; onActivated: win.sized(1) }
    ReadingKey { sequence: "-"; onActivated: win.sized(-1) }
    ReadingKey { sequence: "["; onActivated: win.widened(-2) }
    ReadingKey { sequence: "]"; onActivated: win.widened(2) }
    ReadingKey { sequence: "F"; onActivated: page.book = !page.book }
    ReadingKey { sequence: "Ctrl+O"; onActivated: reader.choose() }
    Instantiator {
        model: win.rooms
        delegate: ReadingKey {
            required property int index
            sequence: String(index + 1)
            onActivated: win.visit(index + 1)
        }
    }
    // With Ctrl, from anywhere, a room's own typing included.
    Instantiator {
        model: win.rooms + 1
        delegate: Shortcut {
            required property int index
            context: Qt.ApplicationShortcut
            sequence: "Ctrl+" + index
            onActivated: win.visit(index)
        }
    }
    ReadingKey { sequence: "?"; onActivated: win.help = !win.help }
    ReadingKey { sequence: "Escape"; onActivated: win.help ? win.help = false : win.visit(win.here) }
    ReadingKey { sequence: "Q"; onActivated: win.close() }

    // The paragraph you are on sits a third of the way down the page.
    function reveal() {
        flick.headerItem.forceLayout()
        const end = reader.cursor - reader.length
        // Only what is near the page is built, so go near it first.
        if (!flick.itemAtIndex(Math.min(reader.cursor, reader.length - 1)))
            flick.positionViewAtIndex(Math.min(reader.cursor, reader.length - 1), ListView.Beginning)
        const on = end < 0 ? flick.itemAtIndex(reader.cursor) : flick.footerItem.connections.itemAt(end)
        if (!on) return flick.contentY = flick.originY
        const top = on.mapToItem(flick.contentItem, 0, 0).y - flick.height / 3
        flick.contentY = Math.max(flick.originY, Math.min(flick.originY + flick.contentHeight - flick.height, top))
    }

    // Scrolling is reading too: where the page settles, the paragraph a third of
    // the way down is the one you are on, and the last one at the end.
    property bool scrolled: false
    function settle() {
        const x = flick.width / 2, y = flick.contentY + flick.height / 3
        const on = flick.atYEnd || y >= flick.footerItem.y ? reader.length - 1
                 : Math.max(0, flick.indexAt(x, y), flick.indexAt(x, y - flick.spacing))
        scrolled = true
        reader.moveTo(on)
        scrolled = false
    }

    Connections {
        target: reader
        function onVisit(path) { win.visit(win.placeOf(path) || 2, path) }
        // The page never moves under a reader who scrolled it.
        function onCursorChanged() { if (!win.scrolled) Qt.callLater(win.reveal) }
    }

    Image {
        anchors.fill: parent
        visible: win.walled
        source: win.picture
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
    }
    // The veil over the wall, as on noeis.io; a room's page veils its own, so
    // there it lies behind the bar alone.
    Rectangle {
        width: parent.width
        height: win.reading ? parent.height : bar.height
        visible: win.walled
        color: theme.background
        opacity: win.veil
    }

    TopBar {
        id: bar
        anchors.left: parent.left
        anchors.right: parent.right
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        places: win.places
        current: win.here
        searchable: !win.reading
        onChosen: number => win.visit(number)
        onSearched: room.item.search()
    }

    // A room starts with the first one opened, so reading never waits on it.
    Loader {
        id: room
        active: false
        visible: !win.reading
        anchors.top: bar.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        source: "Room.qml"
    }
    Connections {
        target: room.item
        function onUrlChanged() { if (!win.reading) win.place = win.here }
        // A piece opened in a room is read here, and the room stays where it was.
        function onOpened(article, passage) {
            if (!reader.openPiece(article, passage)) return
            win.place = 0
            room.item.back()
        }
        // Without the network there is still what waits, kept here.
        function onFailedChanged() { if (room.item.failed) win.place = 0 }
    }

    Item {
        anchors.top: bar.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        visible: win.reading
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

            ListView {
                width: parent.width
                height: Math.max(0, list.parent.height - 3 * win.gutter)
                clip: true
                currentIndex: reader.index
                model: reader.rows
                delegate: Rectangle {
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
                            text: [row.modelData.detail, row.modelData.minutes ? (row.modelData.started ? qsTr("%1 min left") : qsTr("%1 min")).arg(row.modelData.minutes) : ""]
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
                        enabled: !win.noting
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

        // Paper under the words, as on noeis.io while a wall hangs.
        Rectangle {
            color: theme.background
            anchors.top: flick.top
            anchors.bottom: flick.bottom
            x: flick.x + flick.margin - win.gutter
            width: flick.column + win.gutter * 2
        }

        // ---- The piece.
        ListView {
            id: flick
            anchors.left: win.wide ? list.right : parent.left
            anchors.leftMargin: win.wide ? win.gutter : 0
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: noteBar.visible ? noteBar.top : parent.bottom
            // A line a reader's eye can follow, centred in what is left.
            readonly property real column: Math.min(width - win.gutter * 4, page.size * page.ems)
            readonly property real margin: (width - column) / 2
            spacing: Math.round(page.size * 0.8)
            currentIndex: -1
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            onMovementEnded: win.settle()
            // At the top it stays at the top, as what stands over the piece comes and goes.
            property real start: 0
            onOriginYChanged: {
                if (contentY <= start) contentY = originY
                start = originY
            }

            Behavior on contentY {
                NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
            }

            header: Column {
                x: flick.margin
                width: flick.column
                topPadding: win.gutter
                bottomPadding: flick.spacing
                spacing: flick.spacing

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
                    font.family: win.face
                    font.pixelSize: Math.round(page.size * 1.6)
                    font.weight: Font.DemiBold
                }

                Label {
                    width: parent.width
                    visible: text !== ""
                    text: reader.byline
                    textFormat: Text.PlainText
                    opacity: win.muted
                }
            }

            model: reader.blocks

            delegate: Item {
                id: block
                required property var modelData
                required property int index
                readonly property bool quote: modelData.kind === "quote"
                readonly property bool heading: modelData.kind === "heading"
                readonly property bool kept: reader.kept.indexOf(index) !== -1
                width: flick.width
                height: blockText.implicitHeight

                Item {
                    x: flick.margin
                    width: flick.column
                    height: parent.height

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
                        y: Math.round(page.size * 0.6)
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
                        lineHeight: block.heading ? 1.1 : 1.2
                        font.family: win.face
                        font.pixelSize: block.heading ? Math.round(page.size * 1.2) : page.size
                        font.weight: block.heading ? Font.DemiBold : Font.Normal
                        font.italic: block.quote
                        topPadding: block.heading ? 10 : 0
                    }

                    Label {
                        visible: block.modelData.page > 0
                        anchors.right: parent.left
                        anchors.rightMargin: 34
                        text: block.modelData.page
                        textFormat: Text.PlainText
                        opacity: win.muted * 0.8
                        font.pixelSize: 11
                    }
                }
            }

            footer: Column {
                readonly property alias connections: added
                x: flick.margin
                width: flick.column
                topPadding: flick.spacing
                bottomPadding: win.gutter * 2
                spacing: flick.spacing

                // ---- What it added to what you keep: in pencil until you ink it,
                //      gone once struck. Nothing connected is nothing shown.
                Label {
                    width: parent.width
                    visible: reader.added.length > 0 && reader.length > 0
                    text: qsTr("WHAT IT ADDED")
                    opacity: win.muted
                    font.pixelSize: 12
                    font.letterSpacing: 1.2
                    topPadding: win.gutter * 2
                }

                Repeater {
                    id: added
                    model: reader.length ? reader.added : []

                    Item {
                        id: connection
                        required property var modelData
                        required property int index
                        readonly property bool on: reader.cursor === reader.length + index
                        width: flick.column
                        height: said.implicitHeight

                        Rectangle {
                            anchors.right: parent.left
                            anchors.rightMargin: 12
                            width: 2
                            height: parent.height
                            radius: 1
                            color: theme.accent
                            visible: connection.on
                        }

                        Column {
                            id: said
                            width: parent.width
                            spacing: 4
                            bottomPadding: 10

                            Label {
                                width: parent.width
                                text: connection.modelData.lead
                                color: theme.accent
                                font.pixelSize: 13
                            }
                            Label {
                                width: parent.width
                                text: connection.modelData.text
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                lineHeight: 1.12
                                font.family: win.face
                                opacity: connection.modelData.inked ? 1 : 0.8
                                font.pixelSize: page.size - 2
                                font.italic: !connection.modelData.inked
                            }
                            Label {
                                width: parent.width
                                visible: text !== ""
                                text: connection.modelData.source
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                opacity: win.muted
                                font.pixelSize: 13
                            }
                            Label {
                                width: parent.width
                                visible: connection.modelData.says !== ""
                                text: qsTr("Here: “%1”").arg(connection.modelData.says)
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                lineHeight: 1.12
                                font.family: win.face
                                font.pixelSize: page.size - 2
                            }
                            Label {
                                width: parent.width
                                visible: connection.on && !connection.modelData.inked
                                text: "i  x   " + qsTr("Ink or strike what it added")
                                opacity: win.muted
                                font.pixelSize: 12
                            }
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
                function finish(keep) {
                    if (keep) reader.keep(text)
                    text = ""
                    // A hidden editor can still consume the next reading shortcut.
                    bar.forceActiveFocus()
                    reader.noting = false
                }
                Keys.onReturnPressed: finish(true)
                Keys.onEscapePressed: finish(false)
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
            enabled: !win.noting
            anchors.fill: parent
            onDropped: drop => { if (drop.hasUrls) reader.openFile(decodeURIComponent(drop.urls[0].toString().replace(/^file:\/\//, ""))) }
        }
    }
}
