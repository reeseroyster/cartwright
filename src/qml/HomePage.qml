import QtQuick

FocusScope {
    id: root
    signal opened(string id)
    signal add()
    readonly property var game: win.game
    // Featured games, the user's own, and any other game with a ROM.
    readonly property var tiles: app.games.filter(g => g.featured || g.ready || g.installed > 0)
    property string shelfGame: win.gameId
    onGameChanged: settle.restart()
    // Wait for the selection to rest, so running along the tiles doesn't ask
    // for a dozen screenshots per game passed.
    Timer { id: settle; interval: 320; onTriggered: root.shelfGame = win.gameId }

    Flickable {
        id: scroll
        anchors.fill: parent
        contentHeight: column.height + (Theme.compact ? 24 : 110)
        boundsBehavior: Flickable.StopAtBounds
        function reveal(item) {
            const y = item.mapToItem(column, 0, 0).y
            contentY = Math.max(0, Math.min(contentHeight - height, y - (height - item.height) / 2))
        }
        Behavior on contentY { enabled: !scroll.moving; NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }

        Column {
            id: column
            width: parent.width
            topPadding: Theme.compact ? 20 : 34
            spacing: Theme.compact ? 20 : 26

            Rectangle {
                visible: !app.storageReady
                x: Theme.edge
                width: parent.width - Theme.edge * 2
                height: ask.height + 32
                radius: 22
                color: Theme.alpha(Theme.from, 0.2)
                border { width: 1; color: Theme.alpha(Theme.from, 0.6) }
                Column {
                    id: ask
                    x: 18; y: 16; width: parent.width - 36
                    spacing: 10
                    Text { width: parent.width; wrapMode: Text.Wrap; text: "Allow file access to install hacks"; color: Theme.text; font { family: "Nunito"; pixelSize: 17; weight: Font.ExtraBold } }
                    Text { width: parent.width; wrapMode: Text.Wrap; text: "Cartwright reads your ROMs from " + app.romFolder + " and puts finished games next to them, where emulators can open them."; color: Theme.soft; font { family: "Nunito"; pixelSize: 14; weight: Font.DemiBold } }
                    PillButton { primary: true; tall: 42; text: "Allow"; onClicked: app.askForStorage() }
                }
            }

            // The game under the cursor.
            Item {
                width: parent.width
                height: Theme.compact ? heroText.height : 210
                Shot {
                    id: heroShot
                    visible: !Theme.compact
                    width: 336; height: 210
                    radius: 24
                    anchors { right: parent.right; rightMargin: Theme.edge }
                    hackId: best.hacks.length ? best.hacks[0].id : popular.hacks.length ? popular.hacks[0].id : ""
                    available: hackId !== "" && app.pictures === "all"
                }
                Column {
                    id: heroText
                    anchors { left: parent.left; right: heroShot.visible ? heroShot.left : parent.right; margins: Theme.edge; verticalCenter: parent.verticalCenter }
                    spacing: 10
                    Text {
                        text: root.game.platformName || ""
                        color: Theme.alpha(Theme.text, 0.7)
                        font { family: "Nunito"; pixelSize: 14; weight: Font.ExtraBold; capitalization: Font.AllUppercase; letterSpacing: 1.4 }
                    }
                    Text {
                        width: parent.width
                        text: root.game.title || ""
                        color: Theme.text
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        lineHeight: 0.95
                        font { family: "Nunito"; pixelSize: Theme.compact ? 28 : 42; weight: Font.Black }
                    }
                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        text: (root.game.custom ? "Your own game" : Number(root.game.count || 0).toLocaleString(Qt.locale("en_US"), "f", 0) + (root.game.count === 1 ? " hack" : " hacks"))
                              + (root.game.installed ? "  ·  " + root.game.installed + " installed" : "")
                              + (app.scanning ? "  ·  looking for ROMs" : root.game.ready ? "  ·  ROM ready" : "  ·  no ROM yet")
                        color: root.game.ready ? Theme.good : Theme.warn
                        font { family: "Nunito"; pixelSize: 16; weight: Font.Bold }
                    }
                    Row {
                        spacing: 10
                        topPadding: 4
                        PillButton {
                            id: go
                            primary: true
                            glyph: "search"
                            text: "Browse hacks"
                            visible: !root.game.custom
                            onClicked: win.browseGame(root.game.id)
                            KeyNavigation.right: addRom
                            KeyNavigation.down: tileList
                        }
                        PillButton {
                            id: addRom
                            glyph: root.game.custom ? "plus" : "chip"
                            text: root.game.custom ? "Install a patch file" : "Add your ROM"
                            primary: root.game.custom === true
                            visible: root.game.custom === true || !root.game.ready
                            onClicked: root.game.custom ? files.patch(root.game.id) : files.rom(root.game.id)
                            KeyNavigation.left: go
                            KeyNavigation.down: tileList
                        }
                    }
                }
            }

            ListView {
                id: tileList
                width: parent.width
                height: Theme.compact ? 104 : 138
                orientation: ListView.Horizontal
                focus: true
                activeFocusOnTab: true
                model: root.tiles
                spacing: Theme.compact ? 12 : 16
                leftMargin: Theme.edge
                rightMargin: Theme.edge
                boundsBehavior: Flickable.StopAtBounds
                highlightRangeMode: ListView.ApplyRange
                highlightMoveDuration: 220
                preferredHighlightBegin: Theme.edge
                preferredHighlightEnd: width - Theme.edge - 120
                Component.onCompleted: currentIndex = Math.max(0, root.tiles.findIndex(g => g.id === win.gameId))
                onCurrentIndexChanged: if (activeFocus && root.tiles[currentIndex]) win.gameId = root.tiles[currentIndex].id
                // Rescans rebuild the list; stay on the same game.
                onModelChanged: { const at = root.tiles.findIndex(g => g.id === win.gameId); if (at >= 0) currentIndex = at }
                KeyNavigation.up: go.visible ? go : addRom
                KeyNavigation.down: recent.visible ? recent : best.visible ? best : popular
                Keys.onReturnPressed: root.game.custom ? files.patch(root.game.id) : win.browseGame(root.game.id)
                onActiveFocusChanged: if (activeFocus) scroll.contentY = 0
                delegate: Item {
                    id: tile
                    required property var modelData
                    required property int index
                    readonly property bool on: modelData.id === win.gameId
                    readonly property int size: Theme.compact ? 72 : 92
                    width: size + 12; height: ListView.view.height
                    GameIcon {
                        id: icon
                        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 10 }
                        size: tile.size
                        icon: tile.modelData.icon; label: tile.modelData.short; from: tile.modelData.from; to: tile.modelData.to
                        scale: tile.on ? 1.1 : hover.hovered ? 1.05 : 1
                        opacity: tile.on || tile.modelData.ready ? 1 : 0.62
                        Behavior on scale { NumberAnimation { duration: 180; easing.type: Easing.OutBack } }
                        Behavior on opacity { NumberAnimation { duration: 180 } }
                        Rectangle {
                            anchors { fill: parent; margins: -5 }
                            visible: tile.on
                            radius: width * 0.27
                            color: "transparent"
                            border { width: 3; color: tileList.activeFocus ? "white" : "#80ffffff" }
                        }
                        Rectangle {
                            visible: tile.modelData.ready
                            width: 16; height: 16; radius: 8
                            anchors { right: parent.right; bottom: parent.bottom; margins: -2 }
                            color: Theme.good
                            border { width: 3; color: Theme.ink }
                        }
                    }
                    Text {
                        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
                        width: parent.width + 10
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        text: tile.modelData.short
                        color: tile.on ? Theme.text : Theme.soft
                        font { family: "Nunito"; pixelSize: 12; weight: Font.Bold }
                    }
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.title
                    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                    TapHandler {
                        onTapped: { tileList.forceActiveFocus(); tileList.currentIndex = tile.index; win.gameId = tile.modelData.id }
                        onDoubleTapped: if (!tile.modelData.custom) win.browseGame(tile.modelData.id)
                    }
                }
                footer: Item {
                    width: (Theme.compact ? 72 : 92) + 28; height: tileList.height
                    Rectangle {
                        anchors { right: parent.right; top: parent.top; topMargin: 10 }
                        width: parent.width - 28; height: width
                        radius: width * 0.26
                        color: plus.hovered ? Theme.glassHover : Theme.glass
                        border { width: 1.5; color: "#38ffffff" }
                        Glyph { anchors.centerIn: parent; name: "plus"; size: 30 }
                        HoverHandler { id: plus; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: root.add() }
                        Accessible.role: Accessible.Button
                        Accessible.name: "Add a game"
                    }
                    Text { anchors { bottom: parent.bottom; right: parent.right; rightMargin: 12 } text: "Add a game"; color: Theme.soft; font { family: "Nunito"; pixelSize: 12; weight: Font.Bold } }
                }
            }

            Shelf {
                id: recent
                width: parent.width
                near: y < scroll.contentY + scroll.height
                title: "Jump back in"
                owned: true
                showGame: true
                hacks: app.library.slice(0, 12)
                KeyNavigation.up: tileList
                KeyNavigation.down: best.visible ? best : popular
                onActiveFocusChanged: if (activeFocus) scroll.reveal(this)
                onOpened: id => root.opened(id)
            }
            Shelf {
                id: best
                width: parent.width
                near: y < scroll.contentY + scroll.height
                title: "Hall of Fame"
                hacks: app.ready ? app.shelf("best", root.shelfGame, 14) : []
                KeyNavigation.up: recent.visible ? recent : tileList
                KeyNavigation.down: popular
                onActiveFocusChanged: if (activeFocus) scroll.reveal(this)
                onOpened: id => root.opened(id)
            }
            Shelf {
                id: popular
                width: parent.width
                near: y < scroll.contentY + scroll.height
                title: best.visible ? "Top rated" : "Popular"
                hacks: app.ready ? app.shelf(best.visible ? "rated" : "popular", root.shelfGame, 14) : []
                KeyNavigation.up: best.visible ? best : recent.visible ? recent : tileList
                KeyNavigation.down: fresh
                onActiveFocusChanged: if (activeFocus) scroll.reveal(this)
                onOpened: id => root.opened(id)
            }
            Shelf {
                id: fresh
                width: parent.width
                near: y < scroll.contentY + scroll.height
                title: "Newest"
                hacks: app.ready ? app.shelf("new", root.shelfGame, 14) : []
                KeyNavigation.up: popular
                onActiveFocusChanged: if (activeFocus) scroll.reveal(this)
                onOpened: id => root.opened(id)
            }
        }
    }
    Files { id: files }
}
