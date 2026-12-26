import QtQuick

FocusScope {
    id: root
    signal opened(string id)
    signal browse()
    property string filter: ""
    readonly property var all: app.library
    readonly property var shown: filter ? all.filter(o => o.gameId === filter) : all
    readonly property var owners: { const seen = {}, out = []; for (const o of all) if (!seen[o.gameId]) { seen[o.gameId] = 1; out.push({id: o.gameId, name: o.game}) } return out }

    Column {
        id: top
        width: parent.width
        topPadding: Theme.compact ? 18 : 30
        spacing: 12
        Text { x: Theme.edge; text: "Library"; color: Theme.text; font { family: "Nunito"; pixelSize: Theme.compact ? 28 : 36; weight: Font.Black } }
        Flow {
            x: Theme.edge; width: parent.width - Theme.edge * 2; spacing: 7
            visible: root.owners.length > 1
            Chip { text: "All " + root.all.length; on: root.filter === ""; onClicked: root.filter = "" }
            Repeater { model: root.owners; Chip { required property var modelData; text: modelData.name; on: root.filter === modelData.id; onClicked: root.filter = modelData.id } }
        }
    }
    GridView {
        id: grid
        readonly property int columns: Math.max(Theme.compact ? 2 : 3, Math.floor((width - leftMargin * 2) / 250))
        anchors { left: parent.left; right: parent.right; top: top.bottom; bottom: parent.bottom; topMargin: 10 }
        leftMargin: Theme.edge - 6; rightMargin: leftMargin
        bottomMargin: Theme.compact ? 12 : 100
        clip: true
        focus: true
        model: root.shown
        cellWidth: Math.floor((width - leftMargin * 2) / columns)
        cellHeight: Math.round((cellWidth - 28) * 0.8) + 88
        boundsBehavior: Flickable.StopAtBounds
        // Return opens the page, where Play already has the focus.
        Keys.onReturnPressed: if (currentIndex >= 0 && root.shown[currentIndex]) root.opened(root.shown[currentIndex].id)
        delegate: HackCard {
            id: card
            required property var modelData
            required property int index
            width: GridView.view.cellWidth; height: GridView.view.cellHeight
            hack: modelData
            showGame: true
            owned: true
            current: GridView.isCurrentItem && grid.activeFocus
            onOpened: { grid.currentIndex = index; root.opened(hack.id) }
            PillButton {
                anchors { right: parent.right; bottom: parent.bottom; rightMargin: 20; bottomMargin: 88 }
                primary: true; tall: 46; glyph: "play"
                from: card.modelData.from; to: card.modelData.to
                focusPolicy: Qt.NoFocus
                Accessible.name: "Play " + card.modelData.title
                onClicked: app.play(card.modelData.id)
            }
        }
    }
    Column {
        anchors.centerIn: parent
        visible: root.all.length === 0
        width: Math.min(parent.width - 48, 420)
        spacing: 14
        Glyph { name: "library"; size: 56; opacity: 0.5; anchors.horizontalCenter: parent.horizontalCenter }
        Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: "Nothing installed yet"; color: Theme.text; font { family: "Nunito"; pixelSize: 24; weight: Font.Black } }
        Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; text: "Pick a hack and press one button. The finished game lands here, ready to play."; color: Theme.soft; font { family: "Nunito"; pixelSize: 15; weight: Font.DemiBold } }
        PillButton { primary: true; glyph: "search"; text: "Browse hacks"; anchors.horizontalCenter: parent.horizontalCenter; onClicked: root.browse() }
    }
}
