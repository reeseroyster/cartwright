import QtQuick
import QtQuick.Controls.Basic

Popup {
    id: root
    property string title
    default property alias body: column.data
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - 28 : 480, 520)
    height: Math.min(implicitHeight, parent ? parent.height - 28 : 700)
    padding: 26
    modal: true
    focus: true
    Overlay.modal: Rectangle { color: "#a0000000" }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 150 } NumberAnimation { property: "scale"; from: 0.96; to: 1; duration: 200; easing.type: Easing.OutCubic } }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: 120 } }
    background: Rectangle { radius: 28; color: Theme.sheet; border { width: 1; color: Theme.line } }
    contentItem: Flickable {
        implicitHeight: column.implicitHeight
        contentHeight: column.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Column {
            id: column
            width: parent.width
            spacing: 16
            Text { text: root.title; color: Theme.text; font { family: "Nunito"; pixelSize: 24; weight: Font.Black } }
        }
    }
}
