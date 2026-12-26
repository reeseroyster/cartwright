import QtQuick

Sheet {
    id: root
    title: "Add a game"
    signal added(string id)
    property url rom
    property var found: ({})
    property string platform: "snes"
    property int look: 0
    readonly property var looks: [["#8f7bff", "#d14fd0"], ["#ff9d3d", "#e0326a"], ["#3ddc97", "#0b6e7f"], ["#5fd4ff", "#2447c9"], ["#ff8fc7", "#b03ce0"], ["#ffd25e", "#d0467c"], ["#9aa4c4", "#3b4266"]]
    onOpened: { rom = ""; found = {}; name.text = ""; name.forceActiveFocus() }

    component Note: Text { color: Theme.soft; wrapMode: Text.Wrap; font { family: "Nunito"; pixelSize: 14; weight: Font.DemiBold } }
    Note { width: parent.width; text: "For a game the catalog doesn't cover. Give it a ROM, then install patch files on it." }
    Row {
        spacing: 16
        width: parent.width
        GameIcon { size: 76; label: name.text; from: root.looks[root.look][0]; to: root.looks[root.look][1] }
        Column {
            width: parent.width - 92
            spacing: 10
            Rectangle {
                width: parent.width; height: 46; radius: 15
                color: "#30000000"
                border { width: name.activeFocus ? 2 : 1; color: name.activeFocus ? Theme.from : Theme.line }
                TextInput {
                    id: name
                    anchors { left: parent.left; right: parent.right; margins: 15; verticalCenter: parent.verticalCenter }
                    color: Theme.text; clip: true; selectByMouse: true; selectionColor: Theme.from
                    font { family: "Nunito"; pixelSize: 16; weight: Font.Bold }
                    Accessible.name: "Name"
                    Text { visible: !name.text; text: "Name"; color: Theme.faint; font: name.font }
                }
            }
            Row {
                spacing: 8
                Repeater {
                    model: root.looks
                    Rectangle {
                        required property var modelData
                        required property int index
                        width: 26; height: 26; radius: 13
                        gradient: Gradient { GradientStop { position: 0; color: modelData[0] } GradientStop { position: 1; color: modelData[1] } }
                        border { width: root.look === index ? 2.5 : 0; color: "white" }
                        TapHandler { onTapped: root.look = parent.index }
                    }
                }
            }
        }
    }
    PillButton {
        glyph: "chip"; tall: 42
        text: root.found.crc ? "Change ROM" : "Choose its ROM"
        onClicked: files.pickRom(url => {
            root.rom = url
            root.found = app.describeRom(url)
            if (root.found.platform && root.found.platform !== "other") root.platform = root.found.platform
            if (!name.text && root.found.title) name.text = root.found.title
        })
    }
    Note { width: parent.width; visible: !!root.found.crc; text: (root.found.name || "Not a dump Cartwright knows, which is fine") + "\nCRC32 " + root.found.crc }
    Note { width: parent.width; visible: !!root.found.gameId; color: Theme.warn; text: "This game is already in the catalog. Its ROM is recognized by itself from your ROM folder." }
    Flow {
        width: parent.width; spacing: 7
        Repeater {
            model: [["snes", "Super Nintendo"], ["n64", "Nintendo 64"], ["nes", "NES"], ["gb", "Game Boy"], ["gba", "GBA"], ["genesis", "Genesis"], ["other", "Other"]]
            Chip { required property var modelData; text: modelData[1]; on: root.platform === modelData[0]; onClicked: root.platform = modelData[0] }
        }
    }
    Row {
        spacing: 10
        PillButton {
            primary: true; text: "Add game"
            enabled: name.text.trim() !== "" && !!root.found.crc
            onClicked: { const id = app.addGame(name.text, root.platform, root.rom, root.looks[root.look][0], root.looks[root.look][1]); if (id) { root.close(); root.added(id) } }
        }
        PillButton { text: "Cancel"; onClicked: root.close() }
    }
    Files { id: files }
}
