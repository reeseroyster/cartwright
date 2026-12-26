import QtQuick
import QtQuick.Dialogs

// The file pickers, in one place.
Item {
    id: root
    property string gameId
    property var then
    // Android greys out file types it has no name for, so it shows them all.
    function rom(id) { if (!app.storageReady) return app.askForStorage(); gameId = id; romDialog.open() }
    function patch(id) { if (!app.storageReady) return app.askForStorage(); gameId = id; patchDialog.open() }
    function pickRom(done) { if (!app.storageReady) return app.askForStorage(); gameId = ""; then = done; romDialog.open() }
    function folder(done) { if (!app.storageReady) return app.askForStorage(); then = done; folderDialog.open() }

    FileDialog {
        id: romDialog
        title: "Choose a ROM"
        nameFilters: app.phone ? ["All files (*)"] : ["ROMs (*.sfc *.smc *.z64 *.n64 *.v64 *.nes *.gb *.gbc *.gba *.md *.gen *.zip *.7z)", "All files (*)"]
        onAccepted: if (root.gameId) app.assignRom(root.gameId, selectedFile); else if (root.then) root.then(selectedFile)
    }
    FileDialog {
        id: patchDialog
        title: "Choose a patch"
        nameFilters: app.phone ? ["All files (*)"] : ["Patches (*.bps *.ips *.ups *.xdelta *.vcdiff *.aps *.ppf *.zip *.7z *.rar)", "All files (*)"]
        onAccepted: app.installFile(selectedFile, root.gameId)
    }
    FolderDialog { id: folderDialog; onAccepted: if (root.then) root.then(selectedFolder) }
}
