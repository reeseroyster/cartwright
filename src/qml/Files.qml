import QtQuick
import QtQuick.Dialogs

// The file pickers, in one place.
Item {
    id: root
    property string gameId
    property var then
    function rom(id) { gameId = id; romDialog.open() }
    function patch(id) { gameId = id; patchDialog.open() }
    function pickRom(done) { gameId = ""; then = done; romDialog.open() }
    function folder(done) { then = done; folderDialog.open() }

    FileDialog {
        id: romDialog
        title: "Choose a ROM"
        nameFilters: ["ROMs (*.sfc *.smc *.z64 *.n64 *.v64 *.nes *.gb *.gbc *.gba *.md *.gen *.zip *.7z)", "All files (*)"]
        onAccepted: if (root.gameId) app.assignRom(root.gameId, selectedFile); else if (root.then) root.then(selectedFile)
    }
    FileDialog {
        id: patchDialog
        title: "Choose a patch"
        nameFilters: ["Patches (*.bps *.ips *.ups *.xdelta *.vcdiff *.aps *.ppf *.zip *.7z *.rar)", "All files (*)"]
        onAccepted: app.installFile(selectedFile, root.gameId)
    }
    FolderDialog { id: folderDialog; onAccepted: if (root.then) root.then(selectedFolder) }
}
