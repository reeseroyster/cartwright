import QtQuick

// A screenshot, asked for only once it is on screen and has a size.
Item {
    id: root
    property string hackId
    property int n: 0
    property bool available: true
    property bool crop: true
    property real radius: 14
    property color from: Theme.from
    property color to: Theme.to
    readonly property alias status: image.status
    // A site hears about a picture only once someone can see it, so pages that
    // were never opened and shelves below the fold ask for nothing.
    property bool near: true
    property bool seen: false
    readonly property bool showing: visible && near && available
    onShowingChanged: if (showing) seen = true
    Component.onCompleted: if (showing) seen = true
    // Sizes go up in steps, so resizing the window doesn't redo every picture.
    readonly property int stepW: Math.ceil(width * Screen.devicePixelRatio / 48) * 48

    Rectangle {
        anchors.fill: parent
        radius: root.radius
        visible: image.status !== Image.Ready
        gradient: Gradient {
            GradientStop { position: 0; color: Theme.alpha(root.from, 0.34) }
            GradientStop { position: 1; color: Theme.alpha(root.to, 0.16) }
        }
        Glyph { anchors.centerIn: parent; name: "chip"; size: Math.min(40, parent.height * 0.3); opacity: 0.35 }
    }
    Image {
        id: image
        anchors.fill: parent
        asynchronous: true
        fillMode: root.crop ? Image.Stretch : Image.PreserveAspectFit
        sourceSize: root.width > 0 ? Qt.size(root.stepW, Math.round(root.stepW * root.height / root.width)) : undefined
        source: root.seen && root.available && root.hackId && root.width > 0 ? Theme.shot(root.hackId, root.n, root.crop ? "crop" : "fit", Math.round(root.radius * Screen.devicePixelRatio)) : ""
        opacity: status === Image.Ready ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 220 } }
    }
}
