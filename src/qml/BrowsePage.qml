import QtQuick

FocusScope {
    id: root
    signal opened(string id)
    readonly property var model: app.browse
    readonly property var games: app.games
    function search() { field.forceActiveFocus(); field.selectAll() }

    Column {
        id: top
        z: 1
        width: parent.width
        topPadding: Theme.compact ? 14 : 28
        spacing: 12

        Item {
            width: parent.width
            height: 46
            Rectangle {
                anchors { left: parent.left; right: count.left; leftMargin: Theme.edge; rightMargin: 16 }
                height: 46; radius: 23
                color: Theme.glass
                border { width: field.activeFocus ? 2 : 1; color: field.activeFocus ? Theme.from : Theme.line }
                Glyph { id: lens; name: "search"; size: 19; opacity: 0.7; anchors { left: parent.left; leftMargin: 17; verticalCenter: parent.verticalCenter } }
                TextInput {
                    id: field
                    anchors { left: lens.right; right: clear.left; margins: 11; verticalCenter: parent.verticalCenter }
                    color: Theme.text
                    clip: true
                    selectByMouse: true
                    selectionColor: Theme.from
                    font { family: "Nunito"; pixelSize: 16; weight: Font.DemiBold }
                    onTextChanged: root.model.query = text
                    Keys.onDownPressed: grid.forceActiveFocus()
                    Keys.onReturnPressed: grid.forceActiveFocus()
                    Keys.onEscapePressed: { text = ""; grid.forceActiveFocus() }
                    Accessible.name: "Search"
                    Text { visible: !field.text; text: "Search by title, author or tag"; color: Theme.faint; font: field.font; elide: Text.ElideRight; width: parent.width }
                }
                Glyph {
                    id: clear
                    name: "close"; size: 16; visible: field.text !== ""; opacity: 0.7
                    anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                    TapHandler { margin: 12; onTapped: field.text = "" }
                }
            }
            Text {
                id: count
                anchors { right: parent.right; rightMargin: Theme.edge; verticalCenter: parent.verticalCenter }
                text: root.model.count.toLocaleString(Qt.locale("en_US"), "f", 0) + (Theme.compact ? "" : root.model.count === 1 ? " hack" : " hacks")
                color: Theme.soft
                font { family: "Nunito"; pixelSize: 15; weight: Font.Bold }
            }
        }

        ListView {
            id: gameRow
            width: parent.width
            height: 46
            orientation: ListView.Horizontal
            spacing: 8
            leftMargin: Theme.edge; rightMargin: Theme.edge
            boundsBehavior: Flickable.StopAtBounds
            model: [{id: "", short: "All games", from: "#8f7bff", to: "#d14fd0", icon: "library"}].concat(root.games.filter(g => g.count > 0))
            cacheBuffer: 200
            // Bring the chosen game into view when it was picked elsewhere.
            function follow() { const at = model.findIndex(g => g.id === root.model.game); if (at >= 0) positionViewAtIndex(at, ListView.Contain) }
            Connections { target: root.model; function onFilterChanged() { gameRow.follow() } }
            delegate: Rectangle {
                id: pill
                required property var modelData
                readonly property bool on: root.model.game === modelData.id
                width: label.implicitWidth + 60; height: 44; radius: 22
                color: on ? Theme.alpha(modelData.from, 0.3) : over.hovered ? Theme.glassHover : Theme.glass
                border { width: 1; color: on ? modelData.from : Theme.line }
                GameIcon { x: 6; anchors.verticalCenter: parent.verticalCenter; size: 32; icon: pill.modelData.icon || ""; label: pill.modelData.short; from: pill.modelData.from; to: pill.modelData.to }
                Text { id: label; x: 46; anchors.verticalCenter: parent.verticalCenter; text: pill.modelData.short; color: pill.on ? "white" : Theme.soft; font { family: "Nunito"; pixelSize: 14; weight: Font.Bold } }
                HoverHandler { id: over; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: { root.model.game = pill.modelData.id; root.model.type = ""; root.model.difficulty = ""; if (pill.modelData.id) win.gameId = pill.modelData.id } }
                Accessible.role: Accessible.Button
                Accessible.name: modelData.short
            }
        }

        Flickable {
            width: parent.width
            height: 36
            contentWidth: chips.width + Theme.edge * 2
            boundsBehavior: Flickable.StopAtBounds
            Row {
                id: chips
                x: Theme.edge
                spacing: 7
                Repeater {
                    model: [["popular", "Popular"], ["rated", "Top rated"], ["new", "Newest"], ["name", "A to Z"]]
                    Chip { required property var modelData; text: modelData[1]; on: root.model.sort === modelData[0]; onClicked: root.model.sort = modelData[0] }
                }
                Rectangle { width: 1; height: 22; color: Theme.line; anchors.verticalCenter: parent.verticalCenter }
                Chip { text: "One click"; glyph: "download"; on: root.model.oneClickOnly; onClicked: root.model.oneClickOnly = !on }
                Chip { text: "No demos"; on: root.model.finishedOnly; onClicked: root.model.finishedOnly = !on }
                Rectangle { width: 1; height: 22; color: Theme.line; anchors.verticalCenter: parent.verticalCenter; visible: root.model.difficulties.length > 0 }
                Repeater {
                    model: root.model.difficulties
                    Chip { required property string modelData; text: modelData; on: root.model.difficulty === modelData; onClicked: root.model.difficulty = on ? "" : modelData }
                }
                Rectangle { width: 1; height: 22; color: Theme.line; anchors.verticalCenter: parent.verticalCenter; visible: root.model.types.length > 0 }
                Repeater {
                    model: root.model.types
                    Chip { required property string modelData; text: modelData; on: root.model.type === modelData; onClicked: root.model.type = on ? "" : modelData }
                }
            }
        }
    }

    GridView {
        id: grid
        readonly property int columns: Math.max(Theme.compact ? 2 : 3, Math.floor((width - leftMargin * 2) / 250))
        anchors { left: parent.left; right: parent.right; top: top.bottom; bottom: parent.bottom; topMargin: 10 }
        leftMargin: Theme.edge - 6
        rightMargin: leftMargin
        bottomMargin: Theme.compact ? 12 : 100
        clip: true
        focus: true
        model: root.model
        cellWidth: Math.floor((width - leftMargin * 2) / columns)
        cellHeight: Math.round((cellWidth - 28) * 0.8) + 88
        cacheBuffer: cellHeight
        reuseItems: false
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationEnabled: true
        onModelChanged: currentIndex = 0
        Connections { target: root.model; function onModelReset() { grid.currentIndex = 0; grid.positionViewAtBeginning() } }
        Keys.onReturnPressed: root.opened(root.model.idAt(currentIndex))
        Keys.onUpPressed: event => { if (currentIndex < columns) field.forceActiveFocus(); else event.accepted = false }
        delegate: HackCard {
            required property int index
            required property string hackId
            required property string title
            required property string author
            required property string difficulty
            required property real rating
            required property int downloads
            required property string gameId
            required property bool hasShot
            required property bool web
            required property bool best
            readonly property var owner: root.model.game ? win.game : root.games.find(g => g.id === gameId) || ({})
            width: GridView.view.cellWidth
            height: GridView.view.cellHeight
            hack: ({id: hackId, title: title, author: author, difficulty: difficulty, rating: rating, downloads: downloads, hasShot: hasShot, web: web, best: best,
                    game: owner.short, from: owner.from, to: owner.to})
            showGame: root.model.game === ""
            showBest: true
            current: GridView.isCurrentItem && grid.activeFocus
            onOpened: { grid.currentIndex = index; root.opened(hackId) }
        }
    }
    Column {
        anchors.centerIn: grid
        visible: root.model.count === 0
        spacing: 10
        Text { anchors.horizontalCenter: parent.horizontalCenter; text: "No hacks match"; color: Theme.text; font { family: "Nunito"; pixelSize: 22; weight: Font.ExtraBold } }
        PillButton {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "Clear filters"
            onClicked: { field.text = ""; root.model.type = ""; root.model.difficulty = ""; root.model.oneClickOnly = false; root.model.finishedOnly = false }
        }
    }
}
