import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs

ApplicationWindow {
    id: win
    width: 1360
    height: 850
    minimumWidth: 360
    minimumHeight: 480
    visible: true
    title: "Cartwright"
    color: Theme.ink

    property int page: 0
    readonly property var pages: [home, browse, library, settings]
    property string gameId: "snes-super-mario-world"
    readonly property var game: app.games.find(g => g.id === gameId) || app.games[0] || ({})
    readonly property bool typing: activeFocusItem && activeFocusItem.toString().indexOf("TextInput") >= 0
    readonly property bool covered: detail.open || addGame.opened || pickGame.opened || help.opened

    Binding { target: Theme; property: "compact"; value: win.width < 760 }
    onGameChanged: tint()
    Component.onCompleted: { tint(); home.forceActiveFocus() }
    // A hack's page wears its own game's colors.
    function tint() {
        const c = detail.open && detail.info.from ? detail.info : game
        if (c.from) { Theme.from = c.from; Theme.to = c.to }
    }

    function go(n) {
        if (covered) return
        page = (n + 4) % 4
        pages[page].forceActiveFocus()
    }
    function show(id) { detail.show(id) }
    function browseGame(id) { app.browse.game = id; if (id) gameId = id; go(1) }

    // Drives the window for screenshots: "browse", "detail:<id>", ...
    function look(what) {
        const [verb, ...rest] = String(what || "").split("=")
        const arg = rest.join("=")
        if (verb === "browse") { if (arg) browseGame(arg); else { app.browse.game = ""; go(1) } }
        else if (verb === "library") go(2)
        else if (verb === "settings") go(3)
        else if (verb === "game") gameId = arg
        else if (verb === "detail") show(arg)
        else if (verb === "install") { show(arg); app.install(arg) }
        else if (verb === "add") addGame.open()
        else if (verb === "help") help.open()
    }

    Shortcut { sequences: ["PgUp", "Ctrl+Shift+Tab"]; onActivated: win.go(win.page - 1) }
    Shortcut { sequences: ["PgDown", "Ctrl+Tab"]; onActivated: win.go(win.page + 1) }
    Shortcut { sequence: "1"; enabled: !win.typing; onActivated: win.go(0) }
    Shortcut { sequence: "2"; enabled: !win.typing; onActivated: win.go(1) }
    Shortcut { sequence: "3"; enabled: !win.typing; onActivated: win.go(2) }
    Shortcut { sequence: "4"; enabled: !win.typing; onActivated: win.go(3) }
    Shortcut { sequences: ["/", "Ctrl+F"]; enabled: !win.typing && !win.covered; onActivated: { win.go(1); browse.search() } }
    Shortcut { sequence: "?"; enabled: !win.typing; onActivated: help.open() }
    Shortcut { sequences: ["Escape", "Back"]; enabled: detail.open && !win.typing; onActivated: detail.close() }
    // Back from another page goes Home first. On Home it leaves the app.
    Shortcut { sequence: "Back"; enabled: !win.covered && win.page > 0; onActivated: win.go(0) }
    Shortcut { sequence: "Ctrl+Q"; onActivated: Qt.quit() }
    Shortcut { sequence: "Q"; enabled: !win.typing && !win.covered; onActivated: Qt.quit() }

    Ambient { anchors.fill: parent }

    Item {
        id: stage
        anchors { fill: parent; bottomMargin: Theme.compact ? dock.height + 8 : 0 }
        clip: Theme.compact
        enabled: !detail.open
        opacity: detail.open ? 0 : 1
        Behavior on opacity { NumberAnimation { duration: 180 } }

        component Page: FocusScope {
            property int at
            anchors.fill: parent
            visible: opacity > 0
            enabled: win.page === at
            opacity: win.page === at ? 1 : 0
            transform: Translate { y: win.page === at ? 0 : 14; Behavior on y { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } } }
            Behavior on opacity { NumberAnimation { duration: 200 } }
        }
        Page { at: 0; HomePage { id: home; anchors.fill: parent; focus: true; onOpened: id => win.show(id); onAdd: addGame.open() } }
        Page { at: 1; BrowsePage { id: browse; anchors.fill: parent; focus: true; onOpened: id => win.show(id) } }
        Page { at: 2; LibraryPage { id: library; anchors.fill: parent; focus: true; onOpened: id => win.show(id); onBrowse: win.go(1) } }
        Page { at: 3; SettingsPage { id: settings; anchors.fill: parent; focus: true; onAdd: addGame.open() } }
    }

    DetailPage { id: detail; anchors.fill: parent; onOpenChanged: win.tint(); onHackIdChanged: win.tint(); onClosed: win.pages[win.page].forceActiveFocus(); onNeedRom: { detail.close(); win.go(3) } }

    Dock {
        id: dock
        visible: !detail.open
        page: win.page
        anchors { bottom: parent.bottom; bottomMargin: Theme.compact ? 8 : 18; horizontalCenter: parent.horizontalCenter }
        onPicked: n => win.go(n)
    }

    AddGameSheet { id: addGame; onAdded: id => { win.gameId = id; win.go(0) } }
    PickGameSheet { id: pickGame }
    HelpSheet { id: help }

    // Drop a patch or a ZIP of one anywhere in the window.
    DropArea {
        anchors.fill: parent
        onDropped: drop => { if (drop.hasUrls) { win.openPatch(drop.urls[0]); drop.accept() } }
        Rectangle {
            anchors { fill: parent; margins: 14 }
            visible: parent.containsDrag
            radius: 28
            color: "#d0101119"
            border { width: 3; color: Theme.from }
            Text { anchors.centerIn: parent; text: "Drop a patch to install it"; color: Theme.text; font { family: "Nunito"; pixelSize: 26; weight: Font.Black } }
        }
    }
    function openPatch(url) {
        const id = app.gameForPatch(url)
        if (id) { win.gameId = id; app.installFile(url, id) }
        else pickGame.ask(url)
    }

    Rectangle {
        id: toast
        property bool problem: false
        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: toast.shown ? 18 : -70 }
        property bool shown: false
        Behavior on anchors.topMargin { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
        width: Math.min(win.width - 32, message.implicitWidth + 44)
        height: message.height + 24
        radius: 24
        color: "#f01d1f2e"
        border { width: 1; color: problem ? Theme.alpha(Theme.bad, 0.6) : Theme.alpha(Theme.good, 0.5) }
        Text {
            id: message
            anchors.centerIn: parent
            width: Math.min(implicitWidth, win.width - 76)
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            color: Theme.text
            font { family: "Nunito"; pixelSize: 15; weight: Font.Bold }
        }
        Timer { id: hide; interval: 4200; onTriggered: toast.shown = false }
        Connections {
            target: app
            function onSaid(text, problem) { message.text = text; toast.problem = problem; toast.shown = true; hide.restart() }
        }
    }
}
