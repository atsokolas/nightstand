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
    font.pixelSize: 14 * theme.textScale

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.foreground: theme.foreground
    Material.background: theme.background
    // On the window, so what stands beside a mirrored item is mirrored with it.
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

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
    readonly property bool welcoming: library.alone && reader.index < 0
    // The room you are in, or read from and go back to.
    readonly property int here: room.item ? placeOf(room.item.path) || 1 : 1

    // The wall you hang at noeis.io hangs here too, by noeis.io's rule for its
    // pictures (note-taker-ui/src/settings/backdrops.js): a painting at
    // /walls/<id>.webp, a sky at /skies/<landscape>/<style> by its light, or in
    // rain or snow. A plain wall is your Omarchy background. A room paints its
    // own wall, leaving a plain one clear for the window's.
    readonly property bool walled: reading || Boolean(room.item && room.item.clear)
    readonly property real veil: 0.72
    readonly property bool painted: reader.wall.includes("/")
    onPaintedChanged: sky.watch(painted)
    Component.onCompleted: sky.watch(painted)
    readonly property string picture: {
        const wall = reader.wall
        if (!wall) return theme.wallpaper
        if (!painted) return site + "/walls/" + wall + ".webp"
        const falling = { rain: "-rain", storm: "-rain", snow: "-snow" }[sky.weather]
        return site + "/skies/" + wall + (falling || { day: "-day", golden: "", night: "-night" }[sky.light]) + ".webp"
    }
    // As dark as noeis.io makes it (--sky-grade in global.css): rain and snow
    // are painted by day, so a night of them is dimmed.
    readonly property real shade: !painted ? 0
        : sky.light === "night" && ["rain", "snow", "storm"].includes(sky.weather) ? 0.54
        : { storm: 0.38, overcast: 0.13, cloud: 0.04 }[sky.weather] || 0

    // To a place by its number, or to a page within one. The room you read from
    // is as you left it.
    function visit(number, path) {
        if (reader.noting) return note.forceActiveFocus()
        reader.stopHere()
        help = false
        const back = reading && number === here && !path && room.item && !room.item.lost
        place = number
        if (!number) return
        room.active = true
        if (!back) room.item.go(path || places[number].path)
        room.item.forceActiveFocus()
    }

    // ---- The desk: a question or a note held on the left, and what you read
    //      beside it. Holding the page you are on, or, from anywhere else, the
    //      one you held last.
    function sitDown() {
        if (desk.item) return desk.item.forceActiveFocus()
        const last = reader.desk(), holding = !reading && /^\/(think|wiki)/.test(room.item?.path || "")
        const path = holding ? room.item.path : last.path || "/think?tab=questions"
        room.active = true
        desk.setSource("Room.qml", { shared: room.item.profile })
        desk.item.go(path)
        // What you are reading stays; otherwise what was beside it, or the Library.
        if (!within()) visit(2, path === last.path && last.beside || "/library")
        desk.item.forceActiveFocus()
    }
    function standUp() {
        if (!desk.item) return
        reader.setDesk(desk.item.path, reading ? "" : room.item.path, false)
        desk.source = ""
        crossOver()
    }
    // To the other side of the desk.
    function crossOver() {
        if (desk.item && !desk.activeFocus) desk.item.forceActiveFocus()
        else if (reading) bar.forceActiveFocus()
        else room.item.forceActiveFocus()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+\\"
        onActivated: desk.item ? win.standUp() : win.sitDown()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "F6"
        onActivated: win.crossOver()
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
    property bool finding: false
    readonly property real muted: 0.62
    // A kept passage is inked: the theme's selection, a shade nearer its accent.
    readonly property color ink: Qt.tint(theme.background, Qt.alpha(theme.accent, 0.28))
    readonly property bool wide: width - desk.width >= 760
    readonly property int gutter: 24
    readonly property var keys: [
        ["j  k", qsTr("Next and previous paragraph")],
        ["n  p", qsTr("Next and previous piece")],
        ["Space", qsTr("Next and previous page")],
        ["/", qsTr("Search")],
        ["s", qsTr("Pick a sentence")],
        ["h", qsTr("Keep this paragraph")],
        ["a", qsTr("Keep it with a note")],
        ["i  x", qsTr("Ink or strike what it added")],
        ["v", qsTr("Does this bear on a view you hold?")],
        ["o", qsTr("Open it on noeis.io")],
        ["F11", qsTr("Read undisturbed")],
        ["Ctrl+\\", qsTr("Hold a page beside what you read")],
        ["+  −", qsTr("Larger and smaller type")],
        ["[  ]", qsTr("Narrower and wider page")],
        ["f", qsTr("Book or desktop typeface")],
        ["Ctrl+O", qsTr("Open a book or document")],
        ["1–" + rooms, places.slice(1, rooms + 1).map(one => one.name).join(", ")],
        ["Ctrl+0", qsTr("Reading")],
        ["Esc", places[library.alone ? 0 : here].name],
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

    onClosing: {
        reader.stopHere()
        standUp()
    }

    // Full screen is reading undisturbed: nothing but the page here, and the
    // desktop hushed (quiet.sh). Asked for from the desktop, it opens the next
    // piece, unless you are in one.
    readonly property bool quiet: visibility === Window.FullScreen
    function hush() { visibility = quiet ? Window.Windowed : Window.FullScreen }
    // In a piece, or a book of yours.
    function within() { return reading ? reader.mine() : /[?&]articleId=/.test(room.item.path) }
    function undisturbed() {
        if (!quiet && !within() && !reader.next()) visit(here)
        hush()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "F11"
        onActivated: win.hush()
    }

    // Reading keys rest while a note or a search is being written, in a room and
    // at the desk.
    readonly property bool keyed: reading && !noting && !finding && !desk.activeFocus
    component ReadingKey: Shortcut {
        context: Qt.ApplicationShortcut
        enabled: win.keyed
    }
    ReadingKey { sequences: ["J", "Down"]; onActivated: { reader.step(1); win.reveal() } }
    ReadingKey { sequences: ["K", "Up"]; onActivated: { reader.step(-1); win.reveal() } }
    ReadingKey { sequence: "N"; onActivated: reader.turn(1) }
    ReadingKey { sequence: "P"; onActivated: reader.turn(-1) }
    ReadingKey { sequences: ["Space", "PgDown"]; enabled: win.keyed && !win.welcoming; onActivated: flick.page(1) }
    ReadingKey { sequences: ["Shift+Space", "PgUp"]; onActivated: flick.page(-1) }
    ReadingKey { sequences: ["/", "Ctrl+F"]; onActivated: { win.finding = true; find.forceActiveFocus() } }
    ReadingKey { sequence: "S"; onActivated: reader.pickSentence() }
    ReadingKey { sequences: [StandardKey.Copy]; enabled: win.keyed && reader.pickedTo > 0; onActivated: flick.itemAtIndex(reader.cursor)?.copy() }
    ReadingKey { sequence: "H"; onActivated: reader.keep("") }
    ReadingKey { sequence: "A"; enabled: win.keyed && reader.cursor < reader.length; onActivated: { reader.noting = true; note.forceActiveFocus() } }
    ReadingKey { sequence: "V"; onActivated: reader.nextView() }
    ReadingKey { sequence: "O"; onActivated: if (reader.path()) win.visit(win.placeOf(reader.path()) || 2, reader.path()) }
    ReadingKey { sequence: "I"; onActivated: reader.ink() }
    ReadingKey { sequence: "X"; onActivated: reader.strike() }
    ReadingKey { sequences: ["+", "="]; onActivated: reader.view ? reader.bear(true) : win.sized(1) }
    ReadingKey { sequence: "-"; onActivated: reader.view ? reader.bear(false) : win.sized(-1) }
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
    ReadingKey { sequence: "Escape"; onActivated: win.help ? win.help = false : reader.pickedTo ? reader.pick(0, 0) : library.alone && !win.welcoming ? reader.shut() : win.visit(win.here) }
    ReadingKey { sequence: "Q"; onActivated: win.close() }

    // The paragraph you are on sits a third of the way down the page.
    function reveal() {
        flick.headerItem.forceLayout()
        const end = reader.cursor - reader.length
        // Only what is near the page is built, so go near it first.
        if (!flick.itemAtIndex(Math.min(reader.cursor, reader.length - 1)))
            flick.positionViewAtIndex(Math.min(reader.cursor, reader.length - 1), ListView.Beginning)
        const on = end < 0 ? flick.itemAtIndex(reader.cursor) : flick.footerItem.connections.itemAt(end)
        flick.glide(on ? on.mapToItem(flick.contentItem, 0, 0).y - flick.height / 3 : flick.originY)
    }

    // Scrolling is reading too: where the page settles, the paragraph a third of
    // the way down is the one you are on, and the last one at the end.
    property bool scrolled: false
    function settle() {
        const x = flick.width / 2, y = flick.contentY + flick.height / 3
        const on = flick.atYEnd || y >= flick.footerItem.y ? reader.length - 1
                 : Math.max(0, flick.indexAt(x, y), flick.indexAt(x, y - flick.spacing))
        stay(() => reader.moveTo(on))
    }
    // What moves the place without moving the page.
    function stay(move) {
        scrolled = true
        move()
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
        // No larger than the screen can show: a wallpaper may be many times that.
        sourceSize: Qt.size(Screen.width * Screen.devicePixelRatio, Screen.height * Screen.devicePixelRatio)
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        Rectangle {
            anchors.fill: parent
            color: "black"
            opacity: win.shade
        }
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
        visible: !win.quiet
        height: visible ? implicitHeight : 0
        places: win.places
        current: win.here
        searchable: !win.reading
        onChosen: number => win.visit(number)
        onSearched: room.item.search()
    }

    Loader {
        id: desk
        anchors.top: bar.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        width: item ? Math.round(parent.width / 2) : 0
        Rectangle {
            z: 1
            visible: parent.item
            anchors.right: parent.right
            width: 1
            height: parent.height
            color: Qt.alpha(theme.foreground, 0.2)
        }
    }
    Connections {
        target: desk.item
        // A piece opened from the page opens beside it.
        function onPathChanged() {
            const path = desk.item.path
            if (/^\/library\?.*articleId=/.test(path)) {
                desk.item.runJavaScript("history.back()")
                win.visit(2, path)
            } else if (path) reader.setDesk(path, "", true)
        }
    }

    // A room starts with the first one opened, so reading never waits on it.
    Loader {
        id: room
        active: false
        visible: !win.reading
        anchors.top: bar.bottom
        anchors.bottom: parent.bottom
        anchors.left: desk.right
        anchors.right: parent.right
        source: "Room.qml"
    }
    Connections {
        target: room.item
        function onPathChanged() { if (!win.reading) win.place = win.placeOf(room.item.path) }
        // Without the network there is still what waits, kept here, and the piece
        // that was asked for if this desktop has read it before.
        function onFailed(article, passage) {
            win.place = 0
            if (article) reader.openPiece(article, passage)
        }
    }

    Item {
        anchors.top: bar.bottom
        anchors.bottom: parent.bottom
        anchors.left: desk.right
        anchors.right: parent.right
        visible: win.reading

        // Touching the page takes the keyboard back from the desk.
        PointHandler { onActiveChanged: if (active && desk.activeFocus) win.crossOver() }

        // ---- The list, beside the piece when there is room.
        Column {
            id: list
            visible: win.wide && !win.quiet
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.margins: win.gutter
            width: visible ? 260 : 0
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
                            font.pixelSize: 12 * theme.textScale
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        enabled: !win.noting
                        onClicked: reader.open(row.index)
                    }
                }
            }

            Label {
                anchors.left: parent.left
                text: library.waiting ? qsTr("%n waiting to sync", "", library.waiting) : qsTr("? for keys")
                textFormat: Text.PlainText
                opacity: win.muted * 0.8
                topPadding: 10
                font.pixelSize: 12 * theme.textScale
            }
        }

        // Paper under the words, as on noeis.io while a wall hangs.
        Rectangle {
            visible: !win.welcoming
            color: theme.background
            anchors.top: flick.top
            anchors.bottom: flick.bottom
            x: flick.x + flick.margin - win.gutter
            width: flick.column + win.gutter * 2
        }

        // ---- The piece.
        ListView {
            id: flick
            visible: !win.welcoming
            anchors.left: win.wide ? list.right : parent.left
            anchors.leftMargin: win.wide ? win.gutter : 0
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: noteBar.visible ? noteBar.top : findBar.visible ? findBar.top : parent.bottom
            // A line a reader's eye can follow, centred in what is left.
            readonly property real column: Math.min(width - win.gutter * 4, page.size * page.ems)
            readonly property real margin: (width - column) / 2
            spacing: Math.round(page.size * 0.8)
            currentIndex: -1
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            onMovementEnded: win.settle()
            onMovementStarted: gliding.stop()
            // At the top it stays at the top, as what stands over the piece comes and goes.
            property real start: 0
            onOriginYChanged: {
                if (contentY <= start) contentY = originY
                start = originY
            }

            // One motion for the wheel, the touchpad and the keys: the page is drawn
            // to where it is headed as by a spring that never swings past it, so
            // it leaves and arrives softly, and turns without a jolt.
            property real heading: 0
            property real pull: 0
            function glide(to, hard = 20) {
                pull = hard
                heading = Math.max(originY, Math.min(originY + contentHeight - height, to))
                gliding.start()
            }
            function by(distance, hard) {
                gliding.byHand = true
                glide((gliding.running ? heading : contentY) + distance, hard)
            }
            function page(way) { by(way * height * 0.85) }
            FrameAnimation {
                id: gliding
                property bool byHand: false
                property real speed: 0  // in pixels a second
                onTriggered: {
                    const off = flick.contentY - flick.heading, sway = (speed + flick.pull * off) * frameTime
                    const fade = Math.exp(-flick.pull * frameTime), left = (off + sway) * fade
                    speed = (speed - flick.pull * sway) * fade
                    const there = Math.abs(left) < 0.5 && Math.abs(speed) < 20
                    flick.contentY = flick.heading + (there ? 0 : left)
                    if (there) stop()
                }
                onRunningChanged: {
                    if (running) return
                    speed = 0
                    if (byHand) win.settle()
                    byHand = false
                }
            }
            WheelHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: event => {
                    // Fingers hold the page closely, and it runs on when they lift.
                    if (event.pixelDelta.y) flick.by(-event.pixelDelta.y, 60)
                    else if (event.phase === Qt.ScrollEnd) flick.by(gliding.speed / 4, 4)
                    else if (event.angleDelta.y) flick.by(-event.angleDelta.y / 120 * Application.styleHints.wheelScrollLines * page.size * 1.7)
                }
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

            // How far through the piece the page is: its top at the top, its foot at
            // the end, and in between the line as far down the page as that.
            readonly property real through: {
                if (atYEnd) return 1
                if (!count || contentY <= originY) return 0
                const top = part(contentY)
                return part(contentY + top * height)
            }
            function part(y) {
                const at = indexAt(width / 2, y), on = itemAtIndex(at)
                return on ? reader.through(at, (y - on.y) / on.height) : reader.through(indexAt(width / 2, y + spacing))
            }

            model: reader.blocks

            delegate: Item {
                id: block
                required property var modelData
                required property int index
                readonly property bool quote: modelData.kind === "quote"
                readonly property bool heading: modelData.kind === "heading"
                readonly property bool pictured: modelData.image !== ""
                readonly property bool on: reader.cursor === index
                readonly property string html: (reader.kept, reader.html(index))
                readonly property bool kept: reader.kept.indexOf(index) !== -1
                width: flick.width
                height: pictured ? picture.height : words.implicitHeight
                function copy() { words.copy() }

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
                        visible: block.on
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
                        visible: block.modelData.kind === "item"
                        text: "•"
                        font.pixelSize: page.size
                    }

                    TextEdit {
                        id: words
                        // A selection is a hand's to tell the reader of, or the reader's to
                        // show here; never both at once.
                        property bool told: false
                        anchors.left: parent.left
                        anchors.leftMargin: block.quote || block.modelData.kind === "item" ? 16 : 0
                        anchors.right: parent.right
                        visible: !block.pictured
                        readOnly: true
                        selectByMouse: true
                        persistentSelection: true
                        activeFocusOnPress: false
                        textFormat: TextEdit.RichText
                        text: block.pictured ? "" : "<style>a { color: " + theme.accent + "} .kept { background-color: " + win.ink + " }</style><p style='white-space: pre-wrap; line-height: "
                            + (block.heading ? 110 : 120) + "%'>" + block.html + "</p>"
                        wrapMode: TextEdit.Wrap
                        color: theme.foreground
                        opacity: block.modelData.kind === "caption" ? win.muted : 1
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        font.family: win.face
                        font.pixelSize: block.heading ? Math.round(page.size * 1.2) : block.modelData.kind === "caption" ? page.size - 4 : page.size
                        font.weight: block.heading ? Font.DemiBold : Font.Normal
                        font.italic: block.quote
                        topPadding: block.heading ? 10 : 0
                        onLinkActivated: link => Qt.openUrlExternally(link)
                        onSelectedTextChanged: {
                            if (told || !block.on && !selectedText) return
                            const from = selectionStart, to = selectionEnd
                            told = true
                            win.stay(() => reader.moveTo(block.index))
                            if (block.on) reader.pick(from, to)
                            told = false
                        }
                        function show() {
                            if (told) return
                            told = true
                            if (block.on && reader.pickedTo) select(reader.pickedFrom, reader.pickedTo)
                            else deselect()
                            told = false
                        }
                        Component.onCompleted: show()
                        Connections {
                            target: reader
                            function onPickedChanged() { words.show() }
                        }
                    }

                    // The picture, at its own size or the page's width; what it
                    // shows, in words, until it is here or when it cannot be.
                    Loader {
                        id: picture
                        active: block.pictured
                        width: parent.width
                        sourceComponent: Image {
                            id: image
                            readonly property real shape: block.modelData.shape || (status === Image.Ready ? implicitHeight / implicitWidth : 0)
                            height: status === Image.Error || !shape ? missing.implicitHeight : (block.modelData.shape ? width : Math.min(width, implicitWidth)) * shape
                            source: block.modelData.image
                            sourceSize.width: Math.ceil(flick.column * Screen.devicePixelRatio)
                            asynchronous: true
                            fillMode: Image.PreserveAspectFit
                            Label {
                                id: missing
                                visible: image.status !== Image.Ready
                                width: parent.width
                                text: block.html
                                textFormat: Text.StyledText
                                wrapMode: Text.Wrap
                                opacity: win.muted
                            }
                            TapHandler { onTapped: Qt.openUrlExternally(image.source) }
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                        }
                    }

                    Label {
                        visible: block.modelData.page > 0
                        anchors.right: parent.left
                        anchors.rightMargin: 34
                        text: block.modelData.page
                        textFormat: Text.PlainText
                        opacity: win.muted * 0.8
                        font.pixelSize: 11 * theme.textScale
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
                    font.pixelSize: 12 * theme.textScale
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
                                font.pixelSize: 13 * theme.textScale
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
                                font.pixelSize: 13 * theme.textScale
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
                                font.pixelSize: 12 * theme.textScale
                            }
                        }
                    }
                }
            }
        }

        Flickable {
            visible: win.welcoming
            anchors.fill: parent
            anchors.margins: win.gutter
            anchors.bottomMargin: win.gutter * 2
            contentHeight: Math.max(height, welcome.height)
            clip: true
            Loader {
                id: welcome
                active: win.welcoming
                anchors.centerIn: parent
                width: Math.min(560, parent.width)
                sourceComponent: Welcome {
                    face: win.face
                    muted: win.muted
                    onChosen: reader.choose()
                }
            }
        }

        Rail {
            anchors.top: flick.top
            anchors.bottom: flick.bottom
            anchors.right: parent.right
            anchors.margins: win.gutter
            visible: reader.length > 0 && flick.contentHeight > flick.height
            roomy: flick.margin > 130
            through: flick.through
            minutes: Math.round(reader.words * (1 - through) / 230)
            onSought: to => {
                gliding.stop()
                const at = reader.blockAt(to), start = reader.through(at), end = reader.through(at, 1)
                if (to <= 0) return flick.positionViewAtBeginning()
                if (to >= 1) return flick.positionViewAtEnd()
                flick.positionViewAtIndex(at, ListView.Beginning)
                const on = flick.itemAtIndex(at)
                if (on && end > start) flick.contentY = Math.min(flick.originY + flick.contentHeight - flick.height,
                    on.y + on.height * Math.min(1, (to - start) / (end - start)) - to * flick.height)
            }
            onLetGo: win.settle()
        }

        // ---- A line to write on, under the piece: a note, or words to find.
        component Slip: Rectangle {
            anchors.bottom: parent.bottom
            anchors.left: flick.left
            anchors.right: flick.right
            height: 64
            color: theme.selection
        }
        Slip {
            id: noteBar
            visible: win.noting

            Field {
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
        Slip {
            id: findBar
            visible: win.finding

            Field {
                id: find
                property string found: ""
                anchors.fill: parent
                anchors.margins: 8
                rightPadding: count.width + 24
                placeholderText: qsTr("Search")
                onTextEdited: found = reader.seek(text, 0)
                Keys.onReturnPressed: event => found = reader.seek(text, event.modifiers & Qt.ShiftModifier ? -1 : 1)
                Keys.onEscapePressed: {
                    text = found = ""
                    reader.pick(0, 0)
                    bar.forceActiveFocus()
                    win.finding = false
                }
                Label {
                    id: count
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    text: find.found
                    opacity: win.muted
                }
            }
        }

        // ---- After keeping: the view it may bear on, let go by reading on.
        Slip {
            visible: reader.view !== "" && !win.noting && !win.finding
            height: asked.implicitHeight + 24
            Column {
                id: asked
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: 16
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                Label {
                    text: qsTr("Does this bear on a view you hold?")
                    opacity: win.muted
                    font.pixelSize: 12 * theme.textScale
                }
                Label {
                    width: parent.width
                    text: reader.view
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    font.family: win.face
                    font.pixelSize: 16 * theme.textScale
                }
                Label {
                    text: "+  " + qsTr("Supports it") + "      −  " + qsTr("Argues against it") + "      v  " + qsTr("Another view")
                    color: theme.accent
                    font.pixelSize: 12 * theme.textScale
                }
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
