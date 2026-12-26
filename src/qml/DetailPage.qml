import QtQuick

// Everything about one hack, and the button that makes it a game.
FocusScope {
    id: root
    property bool open: false
    property string hackId
    property int shotIndex: 0
    signal closed()
    signal needRom()
    // A patch the user added from a file has no catalog entry, only a library one.
    readonly property var owned: app.library.find(o => o.id === hackId)
    readonly property var info: { app.games; const h = app.hack(hackId); return h.id ? h : owned ? Object.assign({text: "", tags: [], files: [], shots: 0, romReady: true}, owned) : ({tags: [], files: [], shots: 0}) }
    readonly property var job: app.jobs[hackId] || ({phase: ""})
    readonly property bool busy: job.phase === "download" || job.phase === "patch"

    function show(id) { hackId = id; shotIndex = 0; versions.open = false; open = true; scroll.contentY = 0; main.forceActiveFocus() }
    function close() { if (!open) return; app.dismiss(hackId); open = false; closed() }

    enabled: open
    visible: opacity > 0
    opacity: open ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: 190 } }
    transform: Translate { y: root.open ? 0 : 26; Behavior on y { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } } }

    component Label: Text {
        color: Theme.soft
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        font { family: "Nunito"; pixelSize: 15; weight: Font.DemiBold }
    }
    component Panel: Rectangle {
        default property alias content: inner.data
        width: parent ? parent.width : 0
        height: inner.height + 32
        radius: 20
        color: Theme.glass
        border { width: 1; color: Theme.line }
        Column { id: inner; x: 18; y: 16; width: parent.width - 36; spacing: 12 }
    }

    Flickable {
        id: scroll
        anchors.fill: parent
        contentHeight: body.height + 60
        boundsBehavior: Flickable.StopAtBounds
        Behavior on contentY { enabled: !scroll.moving; NumberAnimation { duration: 180 } }

        Item {
            id: body
            readonly property bool wide: root.width > 980
            width: Math.min(root.width, 1280)
            anchors.horizontalCenter: parent.horizontalCenter
            height: Math.max(media.y + media.height, side.y + side.height)

            PillButton {
                id: back
                x: Theme.edge; y: Theme.compact ? 14 : 26
                glyph: "back"; text: "Back"; tall: 40
                onClicked: root.close()
                KeyNavigation.down: main
            }

            Column {
                id: media
                x: Theme.edge
                y: back.y + back.height + 18
                width: body.wide ? (body.width - Theme.edge * 2) * 0.56 : body.width - Theme.edge * 2
                spacing: 14
                Shot {
                    width: parent.width
                    height: Math.round(width * (body.wide ? 0.72 : 0.66))
                    radius: 24
                    hackId: root.open ? root.hackId : ""
                    n: root.shotIndex
                    available: root.open && root.info.shots > 0 && app.pictures !== "none"
                    TapHandler { onTapped: if (root.info.shots > 1) root.shotIndex = (root.shotIndex + 1) % root.info.shots }
                }
                Flow {
                    width: parent.width
                    spacing: 10
                    visible: root.info.shots > 1 && app.pictures !== "none"
                    Repeater {
                        model: root.open && root.info.shots > 1 && app.pictures !== "none" ? root.info.shots : 0
                        Shot {
                            required property int index
                            n: index
                            width: 84; height: 64; radius: 12
                            hackId: root.hackId
                            opacity: root.shotIndex === index ? 1 : 0.55
                            Rectangle { anchors.fill: parent; radius: 12; color: "transparent"; visible: root.shotIndex === parent.index; border { width: 2.5; color: "white" } }
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                            TapHandler { onTapped: root.shotIndex = parent.index }
                        }
                    }
                }
            }

            Column {
                id: side
                x: body.wide ? media.x + media.width + 34 : Theme.edge
                y: body.wide ? media.y : media.y + media.height + 22
                width: body.wide ? body.width - x - Theme.edge : body.width - Theme.edge * 2
                spacing: 16

                Column {
                    width: parent.width
                    spacing: 5
                    Text {
                        width: parent.width
                        text: root.info.title || ""
                        color: Theme.text
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        lineHeight: 0.98
                        font { family: "Nunito"; pixelSize: Theme.compact ? 26 : 34; weight: Font.Black }
                    }
                    Label { width: parent.width; visible: !!root.info.author; text: "by " + root.info.author; font.pixelSize: 16 }
                }
                Flow {
                    width: parent.width
                    spacing: 7
                    Repeater {
                        model: [root.info.game, root.info.difficulty, root.info.kind, root.info.length, root.info.demo ? "Demo" : "", root.info.best ? "Hall of Fame" : ""].filter(x => x)
                        Rectangle {
                            required property string modelData
                            height: 28; width: Math.min(tag.implicitWidth + 22, side.width); radius: 14
                            color: Theme.alpha(Theme.from, 0.2)
                            Text { id: tag; anchors.centerIn: parent; text: parent.modelData; color: Theme.text; font { family: "Nunito"; pixelSize: 13; weight: Font.Bold } }
                        }
                    }
                }

                // One button: install, then play.
                Flow {
                    width: parent.width
                    spacing: 10
                    PillButton {
                        id: main
                        focus: true
                        primary: true
                        tall: 54
                        width: Math.max(implicitWidth, Theme.compact ? side.width : 250)
                        enabled: !root.busy && root.job.phase !== "browser"
                        progress: root.job.phase === "download" ? Math.max(0.04, root.job.progress) : root.job.phase === "patch" ? 1 : -1
                        glyph: root.busy ? "" : root.owned ? "play" : root.info.web ? "globe" : "download"
                        text: root.job.phase === "download" ? "Downloading" : root.job.phase === "patch" ? "Patching" : root.owned ? "Play" : root.info.romReady === false ? "Install" : "Patch and install"
                        onClicked: root.owned ? app.play(root.hackId) : app.install(root.hackId)
                        KeyNavigation.up: back
                        KeyNavigation.right: update.visible ? update : page
                        KeyNavigation.down: page
                    }
                    PillButton { id: update; tall: 54; visible: root.owned !== undefined && root.owned.update === true && !root.busy; glyph: "refresh"; text: "Update"; onClicked: app.install(root.hackId); KeyNavigation.left: main; KeyNavigation.down: page }
                }

                Panel {
                    visible: root.job.phase === "norom"
                    Label { width: parent.width; color: Theme.text; font.weight: Font.ExtraBold; text: "This needs your own " + (root.info.gameTitle || "") + " ROM" }
                    Label { width: parent.width; text: "Put it in " + app.romFolder + " and Cartwright finds it by itself, or pick the file here. It has to be a clean, unmodified dump. Most hacks want the first one listed." }
                    Repeater {
                        model: root.job.phase === "norom" ? app.neededRoms(root.info.gameId).slice(0, 2) : []
                        Label { required property var modelData; width: parent.width; font.pixelSize: 13; text: modelData.name + "\nCRC32 " + modelData.crc + ", " + modelData.size }
                    }
                    Flow {
                        width: parent.width; spacing: 8
                        PillButton { primary: true; tall: 40; glyph: "chip"; text: "Choose ROM"; onClicked: files.rom(root.info.gameId) }
                        PillButton { visible: !app.phone; tall: 40; glyph: "folder"; text: "Open folder"; onClicked: app.openFolder(app.romFolder) }
                    }
                }
                Panel {
                    visible: root.job.phase === "browser"
                    Label { width: parent.width; color: Theme.text; font.weight: Font.ExtraBold; text: root.job.text || "" }
                    Label { width: parent.width; text: "Open the page and press its download link. " + (app.phone ? "Then come back here, and Cartwright patches the file it finds in Downloads." : "Cartwright watches your Downloads folder and patches the file as soon as it arrives.") + "" }
                    Flow {
                        width: parent.width; spacing: 8
                        PillButton { primary: true; tall: 40; glyph: "globe"; text: "Open the page"; onClicked: app.openPage(root.job.page) }
                        PillButton { tall: 40; text: "Cancel"; onClicked: app.stopWaiting() }
                    }
                }
                Panel {
                    visible: root.job.phase === "choose"
                    Label { width: parent.width; color: Theme.text; font.weight: Font.ExtraBold; text: "This download has several versions. Which one?" }
                    Repeater {
                        model: root.job.phase === "choose" ? root.job.choices : []
                        PillButton {
                            required property var modelData
                            width: parent.width; tall: 42
                            primary: modelData.recommended
                            enabled: !modelData.mismatch
                            text: { const s = modelData.label + (modelData.mismatch ? " (needs another ROM)" : ""); return s.length > 46 ? s.slice(0, 44) + "…" : s }
                            onClicked: app.install(root.hackId, root.job.file, modelData.name)
                        }
                    }
                }
                Panel {
                    visible: root.job.phase === "failed"
                    border.color: Theme.alpha(Theme.bad, 0.5)
                    Label { width: parent.width; color: Theme.text; text: root.job.text || "" }
                    PillButton { tall: 40; glyph: "refresh"; text: "Try again"; onClicked: app.install(root.hackId) }
                }
                // IPS patches can't say how they were made, so own up to a guess.
                Panel {
                    visible: root.owned !== undefined && root.owned.headerSure === false && !root.busy
                    Label { width: parent.width; text: "Does it start with a black or garbled screen? This patch doesn't say whether it was made for a ROM with a copier header. Cartwright made it " + (root.owned && root.owned.headered ? "with" : "without") + " one." }
                    PillButton { tall: 40; glyph: "refresh"; text: root.owned && root.owned.headered ? "Try without a header" : "Try with a header"; onClicked: app.install(root.hackId, root.owned.fileIndex, "", root.owned.headered ? "no" : "yes") }
                }

                Flow {
                    width: parent.width
                    spacing: 8
                    PillButton { id: page; visible: !!root.info.page; tall: 40; glyph: "globe"; text: root.info.source || ""; onClicked: app.openPage(root.info.page); KeyNavigation.up: main; KeyNavigation.right: folder.visible ? folder : null }
                    PillButton { id: folder; visible: root.owned !== undefined && !app.phone; tall: 40; glyph: "folder"; text: "Show file"; onClicked: app.showInFolder(root.hackId); KeyNavigation.up: main; KeyNavigation.right: remove }
                    PillButton {
                        id: remove
                        property bool sure: false
                        visible: root.owned !== undefined
                        tall: 40; glyph: "trash"; danger: true
                        text: sure ? (app.phone ? "Delete it?" : "Move to trash?") : "Remove"
                        onClicked: if (sure) { sure = false; app.uninstall(root.hackId); if (!root.info.page) root.close() } else { sure = true; unsure.restart() }
                        KeyNavigation.up: main
                        Timer { id: unsure; interval: 3000; onTriggered: remove.sure = false }
                    }
                }

                Panel {
                    Grid {
                        width: parent.width
                        columns: 2
                        columnSpacing: 18; rowSpacing: 7
                        Repeater {
                            model: {
                                const i = root.info, o = root.owned, rows = []
                                const add = (k, v) => { if (v) rows.push(k, String(v)) }
                                add("Rating", i.rating > 0 ? Number(i.rating).toFixed(1) + " of 5" + (i.votes ? ", " + i.votes + " votes" : "") : "")
                                add("Downloads", i.downloads ? Number(i.downloads).toLocaleString(Qt.locale("en_US"), "f", 0) : "")
                                add("Released", i.date)
                                add("Version", i.version)
                                add("From", i.archived ? "Internet Archive copy of ROMhacking.net" : i.source)
                                add("Warnings", i.warnings)
                                if (o) { add("Patched from", o.rom); add("Patch", o.patch + " (" + o.format + ")"); add("Checked", o.verified ? "Matches its checksum exactly" : "The patch has no checksum") }
                                return rows
                            }
                            Label {
                                required property string modelData
                                required property int index
                                width: index % 2 ? Math.min(implicitWidth, side.width - 170) : 110
                                text: modelData
                                color: index % 2 ? Theme.text : Theme.faint
                                font.pixelSize: 14
                            }
                        }
                    }
                }
                Label { width: parent.width; visible: !!root.info.text; text: root.info.text || ""; lineHeight: 1.25; font.pixelSize: 15 }
                Label { width: parent.width; visible: root.info.tags.length > 0; text: root.info.tags.join("  ·  "); color: Theme.faint; font.pixelSize: 13 }

                Column {
                    id: versions
                    property bool open: false
                    width: parent.width
                    spacing: 8
                    visible: root.info.files.length > 1
                    Chip { text: versions.open ? "Hide versions" : root.info.files.length + " versions"; on: versions.open; onClicked: versions.open = !versions.open }
                    Repeater {
                        model: versions.open ? root.info.files : []
                        Rectangle {
                            required property var modelData
                            required property int index
                            width: versions.width; height: 44; radius: 14
                            color: over.hovered ? Theme.glassHover : Theme.glass
                            Label { anchors { left: parent.left; right: go.left; margins: 14; verticalCenter: parent.verticalCenter } text: parent.modelData.name; elide: Text.ElideMiddle; wrapMode: Text.NoWrap; font.pixelSize: 14 }
                            Glyph { id: go; name: parent.modelData.web ? "globe" : "download"; size: 17; anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter } }
                            HoverHandler { id: over; cursorShape: Qt.PointingHandCursor }
                            TapHandler { onTapped: { scroll.contentY = 0; app.install(root.hackId, parent.index) } }
                        }
                    }
                }
            }
        }
    }
    Keys.onUpPressed: scroll.contentY = Math.max(0, scroll.contentY - 120)
    Keys.onDownPressed: scroll.contentY = Math.max(0, Math.min(scroll.contentHeight - scroll.height, scroll.contentY + 120))
    // Install by itself once the missing ROM turns up.
    Connections {
        target: app
        function onGamesChanged() { if (root.open && root.job.phase === "norom" && app.hack(root.hackId).romReady) app.install(root.hackId) }
    }
    Files { id: files }
}
