import QtQuick

FocusScope {
    id: root
    signal add()

    component Title: Text { color: Theme.text; font { family: "Nunito"; pixelSize: 19; weight: Font.ExtraBold } }
    component Note: Text { color: Theme.soft; wrapMode: Text.Wrap; textFormat: Text.PlainText; font { family: "Nunito"; pixelSize: 14; weight: Font.DemiBold } }
    component Card: Rectangle {
        default property alias content: inner.data
        width: parent.width
        height: inner.height + 40
        radius: 24
        color: Theme.glass
        border { width: 1; color: Theme.line }
        Column { id: inner; x: 22; y: 20; width: parent.width - 44; spacing: 13 }
    }

    Flickable {
        id: scroll
        anchors.fill: parent
        contentHeight: column.height + (Theme.compact ? 30 : 120)
        boundsBehavior: Flickable.StopAtBounds
        focus: true
        Keys.onDownPressed: contentY = Math.max(0, Math.min(contentHeight - height, contentY + 140))
        Keys.onUpPressed: contentY = Math.max(0, contentY - 140)
        Behavior on contentY { enabled: !scroll.moving; NumberAnimation { duration: 160 } }

        Column {
            id: column
            width: Math.min(parent.width - Theme.edge * 2, 900)
            anchors.horizontalCenter: parent.horizontalCenter
            topPadding: Theme.compact ? 18 : 30
            spacing: 18
            Text { text: "Settings"; color: Theme.text; font { family: "Nunito"; pixelSize: Theme.compact ? 28 : 36; weight: Font.Black } }

            Card {
                Title { text: "Your ROMs" }
                Note { width: parent.width; text: "Cartwright looks in this folder and recognizes each game by its contents, so names don't matter. It only ever reads your ROMs." }
                Note { width: parent.width; color: Theme.text; text: app.romFolder; elide: Text.ElideMiddle; wrapMode: Text.NoWrap }
                Flow {
                    width: parent.width; spacing: 8
                    PillButton { tall: 40; glyph: "folder"; text: "Change folder"; onClicked: files.folder(url => app.setRomFolder(url)) }
                    PillButton { visible: !app.phone; tall: 40; text: "Open folder"; onClicked: app.openFolder(app.romFolder) }
                    PillButton { tall: 40; glyph: "refresh"; text: app.scanning ? "Looking" : "Look again"; enabled: !app.scanning; onClicked: app.rescan() }
                }
                Flow {
                    width: parent.width; spacing: 10
                    Repeater {
                        model: app.games.filter(g => g.featured || g.ready)
                        Rectangle {
                            id: owned
                            required property var modelData
                            width: Theme.compact ? parent.width : (parent.width - 10) / 2
                            height: 60; radius: 18
                            color: over.hovered ? Theme.glassHover : Theme.glass
                            GameIcon { id: gi; x: 10; anchors.verticalCenter: parent.verticalCenter; size: 40; icon: owned.modelData.icon; label: owned.modelData.short; from: owned.modelData.from; to: owned.modelData.to; opacity: owned.modelData.ready ? 1 : 0.5 }
                            Column {
                                anchors { left: gi.right; right: mark.left; margins: 12; verticalCenter: parent.verticalCenter }
                                Text { width: parent.width; elide: Text.ElideRight; text: owned.modelData.short; color: Theme.text; font { family: "Nunito"; pixelSize: 15; weight: Font.ExtraBold } }
                                Text { width: parent.width; elide: Text.ElideRight; text: owned.modelData.ready ? owned.modelData.rom : "Choose a ROM"; color: owned.modelData.ready ? Theme.good : Theme.faint; font { family: "Nunito"; pixelSize: 12; weight: Font.Bold } }
                            }
                            Glyph {
                                id: mark
                                anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                                name: owned.modelData.custom ? "trash" : owned.modelData.ready ? "check" : "plus"; size: 18; opacity: 0.7
                                TapHandler { enabled: owned.modelData.custom; margin: 10; onTapped: app.removeGame(owned.modelData.id) }
                            }
                            HoverHandler { id: over; cursorShape: Qt.PointingHandCursor }
                            TapHandler { onTapped: files.rom(owned.modelData.id) }
                        }
                    }
                }
                PillButton { tall: 40; glyph: "plus"; text: "Add another game"; onClicked: root.add() }
            }

            Card {
                Title { text: "Finished games" }
                Note { width: parent.width; text: "One folder per console and game, so any other frontend can use them too." }
                Note { width: parent.width; color: Theme.text; text: app.gameFolder; elide: Text.ElideMiddle; wrapMode: Text.NoWrap }
                Flow {
                    width: parent.width; spacing: 8
                    PillButton { tall: 40; glyph: "folder"; text: "Change folder"; onClicked: files.folder(url => app.setGameFolder(url)) }
                    PillButton { visible: !app.phone; tall: 40; text: "Open folder"; onClicked: app.openFolder(app.gameFolder) }
                }
            }

            Card {
                visible: app.phone
                Title { text: "Emulators" }
                Note { width: parent.width; text: "Play opens the game in Snes9x EX+, M64Plus FZ, Lemuroid or RetroArch if you have one, and otherwise asks Android which app to use." }
            }

            Card {
                visible: !app.phone
                Title { text: "Emulators" }
                Note { width: parent.width; text: "Leave these empty to use an emulator Cartwright finds by itself. %1 stands for the game." }
                Repeater {
                    model: [["snes", "Super Nintendo", "snes9x-gtk %1"], ["n64", "Nintendo 64", "RMG %1"], ["gba", "Game Boy Advance", "mgba-qt %1"], ["nes", "NES", "mesen %1"], ["gb", "Game Boy", "sameboy %1"], ["genesis", "Genesis", "blastem %1"]]
                    Item {
                        id: emu
                        required property var modelData
                        width: parent.width; height: Theme.compact ? 66 : 42
                        Note { id: which; text: emu.modelData[1]; color: Theme.text; y: Theme.compact ? 0 : 11; width: 160 }
                        Rectangle {
                            x: Theme.compact ? 0 : 170; y: Theme.compact ? 24 : 0
                            width: parent.width - x; height: 42; radius: 14
                            color: "#30000000"
                            border { width: input.activeFocus ? 2 : 1; color: input.activeFocus ? Theme.from : Theme.line }
                            TextInput {
                                id: input
                                anchors { left: parent.left; right: parent.right; margins: 14; verticalCenter: parent.verticalCenter }
                                clip: true; selectByMouse: true
                                color: Theme.text; selectionColor: Theme.from
                                text: app.emulators[emu.modelData[0]] || ""
                                font { family: "monospace"; pixelSize: 14 }
                                onEditingFinished: if (text !== (app.emulators[emu.modelData[0]] || "")) app.setEmulator(emu.modelData[0], text)
                                Accessible.name: emu.modelData[1] + " emulator"
                                Text { visible: !input.text; text: emu.modelData[2]; color: Theme.faint; font: input.font }
                            }
                        }
                    }
                }
            }

            Card {
                Title { text: "Catalog" }
                Note { width: parent.width; text: Number(app.hackCount).toLocaleString(Qt.locale("en_US"), "f", 0) + " hacks, indexed " + app.catalogDate + ". Browsing and searching happen on this device. A site is contacted for a screenshot the first time you see it, and for a patch when you install it." }
                Flow {
                    width: parent.width; spacing: 8
                    PillButton { tall: 40; glyph: "refresh"; text: app.checking ? "Checking" : "Check for new hacks"; enabled: !app.checking; onClicked: app.checkForNew() }
                    PillButton { tall: 40; text: "Clear screenshots"; onClicked: app.clearPictures() }
                }
                Note { text: "Load screenshots" }
                Flow {
                    width: parent.width; spacing: 8
                    Repeater {
                        model: [["all", "Everywhere"], ["details", "Only on a hack's page"], ["none", "Never"]]
                        Chip { required property var modelData; text: modelData[1]; on: app.pictures === modelData[0]; onClicked: app.pictures = modelData[0] }
                    }
                }
            }

            Card {
                Title { text: "Where the hacks come from" }
                Note { width: parent.width; text: "Every hack is the work of its author, and these communities keep them alive. Visit them, leave a rating, join in." }
                Flow {
                    width: parent.width; spacing: 8
                    Repeater {
                        model: [["SMW Central", "https://www.smwcentral.net"], ["Metroid Construction", "https://metroidconstruction.com"], ["Romhacking.com", "https://romhacking.com"], ["Hylian Modding", "https://hylianmodding.com"], ["ROMhacking.net", "https://www.romhacking.net"], ["Internet Archive", "https://archive.org"]]
                        PillButton { required property var modelData; tall: 38; glyph: "globe"; text: modelData[0]; onClicked: app.openPage(modelData[1]) }
                    }
                }
            }
        }
    }
    Files { id: files }
}
