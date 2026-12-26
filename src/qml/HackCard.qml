import QtQuick

FocusScope {
    id: root
    property var hack
    property bool showGame: false
    property bool current: false
    property bool showBest: false
    // A card in the library: that it is installed goes without saying.
    property bool owned: false
    property bool near: true
    readonly property var job: app.jobs[hack.id]
    readonly property bool installed: app.installed[hack.id] === true
    signal opened()

    Rectangle {
        id: card
        anchors { fill: parent; margins: 6 }
        radius: 20
        color: hover.hovered || root.current ? Theme.glassHover : Theme.glass
        border { width: 1; color: Theme.line }
        scale: root.current || hover.hovered ? 1.025 : 1
        Behavior on scale { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
        Behavior on color { ColorAnimation { duration: 140 } }

        Rectangle {
            anchors { fill: parent; margins: -3 }
            radius: 23
            color: "transparent"
            visible: root.current
            border { width: 3; color: Theme.from }
        }
        Shot {
            id: shot
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 8 }
            height: parent.height - 74
            hackId: root.hack.id
            near: root.near
            available: root.hack.hasShot && app.pictures === "all"
            from: root.hack.from || Theme.from
            to: root.hack.to || Theme.to
        }
        Row {
            anchors { left: shot.left; bottom: shot.bottom; margins: 8 }
            spacing: 6
            Badge { visible: root.installed && !root.owned; glyph: "check"; text: "Installed"; tint: Theme.good }
            Badge { glyph: "starfill"; text: root.installed ? "" : root.showBest ? "Hall of Fame" : ""; visible: root.hack.best === true && root.showBest; tint: Theme.warn }
        }
        Badge {
            visible: root.hack.web === true && !root.installed
            anchors { right: shot.right; top: shot.top; margins: 8 }
            glyph: "globe"
        }
        Rectangle {
            visible: root.job !== undefined && (root.job.phase === "download" || root.job.phase === "patch")
            anchors { left: shot.left; right: shot.right; bottom: shot.bottom; margins: 8 }
            height: 6; radius: 3
            color: "#90000000"
            Rectangle {
                height: parent.height; radius: 3
                width: parent.width * (root.job && root.job.progress >= 0 ? root.job.progress : 1)
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: Theme.from }
                    GradientStop { position: 1; color: Theme.to }
                }
            }
        }
        Text {
            id: title
            anchors { left: parent.left; right: parent.right; top: shot.bottom; leftMargin: 14; rightMargin: 14; topMargin: 9 }
            text: root.hack.title
            color: Theme.text
            elide: Text.ElideRight
            textFormat: Text.PlainText
            font { family: "Nunito"; pixelSize: 15; weight: Font.ExtraBold }
        }
        Item {
            anchors { left: title.left; right: title.right; top: title.bottom; topMargin: 3 }
            height: 18
            Text {
                anchors { left: parent.left; right: score.left; rightMargin: 8 }
                text: root.showGame ? root.hack.game : [root.hack.difficulty, root.hack.author].filter(x => x).join("  ·  ")
                color: Theme.soft
                elide: Text.ElideRight
                textFormat: Text.PlainText
                font { family: "Nunito"; pixelSize: 13; weight: Font.DemiBold }
            }
            Row {
                id: score
                visible: !root.owned
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                spacing: 4
                Glyph { visible: root.hack.rating > 0; name: "starfill"; size: 12; anchors.verticalCenter: parent.verticalCenter; opacity: 0.8 }
                Glyph { visible: !(root.hack.rating > 0); name: "download"; size: 12; anchors.verticalCenter: parent.verticalCenter; opacity: 0.6 }
                Text {
                    text: root.hack.rating > 0 ? Number(root.hack.rating).toFixed(1) : Theme.short(root.hack.downloads || 0)
                    color: Theme.soft
                    font { family: "Nunito"; pixelSize: 13; weight: Font.Bold }
                }
            }
        }
        HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: root.opened() }
    }
    Accessible.role: Accessible.Button
    Accessible.name: hack.title
}
