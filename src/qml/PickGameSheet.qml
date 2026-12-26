import QtQuick

// For a dropped patch that doesn't say which ROM it needs.
Sheet {
    id: root
    title: "Which game is this patch for?"
    property url file
    function ask(url) { file = url; open() }
    readonly property var ready: app.games.filter(g => g.ready)
    Text {
        width: parent.width
        wrapMode: Text.Wrap
        text: root.ready.length ? decodeURIComponent(String(root.file).split("/").pop()) : "Add a ROM first, in Settings."
        color: Theme.soft
        font { family: "Nunito"; pixelSize: 15; weight: Font.DemiBold }
    }
    Flow {
        width: parent.width
        spacing: 12
        Repeater {
            model: root.ready
            Column {
                id: tile
                required property var modelData
                width: 84; spacing: 6
                GameIcon {
                    size: 72; anchors.horizontalCenter: parent.horizontalCenter
                    icon: tile.modelData.icon; label: tile.modelData.short; from: tile.modelData.from; to: tile.modelData.to
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: { root.close(); app.installFile(root.file, tile.modelData.id) } }
                }
                Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; text: tile.modelData.short; color: Theme.soft; font { family: "Nunito"; pixelSize: 12; weight: Font.Bold } }
            }
        }
    }
    PillButton { text: "Cancel"; onClicked: root.close() }
}
