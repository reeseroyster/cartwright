import QtQuick
import QtQuick.Templates as T

// The one button. `primary` fills it with the current game's colors.
T.AbstractButton {
    id: root
    property string glyph
    property bool primary: false
    property bool danger: false
    property color from: Theme.from
    property color to: Theme.to
    // 0 to 1 while working, or -1.
    property real progress: -1
    property int tall: 44
    implicitHeight: tall
    implicitWidth: Math.max(tall, row.implicitWidth + (text ? tall * 0.95 : 0))
    focusPolicy: Qt.StrongFocus
    opacity: enabled ? 1 : 0.45
    scale: pressed ? 0.97 : 1
    Behavior on scale { NumberAnimation { duration: 90 } }
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()
    Accessible.name: text || glyph
    HoverHandler { cursorShape: Qt.PointingHandCursor }

    background: Rectangle {
        radius: height / 2
        color: root.hovered ? Theme.glassHover : Theme.glass
        border { width: 1; color: root.danger ? Theme.alpha(Theme.bad, 0.4) : Theme.line }
        clip: true
        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            visible: root.primary
            opacity: root.progress >= 0 ? 0.35 : root.hovered ? 1 : 0.92
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: root.from }
                GradientStop { position: 1; color: root.to }
            }
        }
        Rectangle {
            visible: root.progress >= 0
            height: parent.height
            width: Math.max(height, parent.width * root.progress)
            radius: parent.radius
            Behavior on width { NumberAnimation { duration: 160 } }
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: root.from }
                GradientStop { position: 1; color: root.to }
            }
        }
        Rectangle {
            anchors { fill: parent; margins: -4 }
            radius: height / 2
            color: "transparent"
            visible: root.visualFocus
            border { width: 2; color: "white" }
        }
    }
    contentItem: Item {
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 9
            Glyph { visible: root.glyph !== ""; name: root.glyph; size: Math.round(root.tall * 0.42); anchors.verticalCenter: parent.verticalCenter }
            Text {
                visible: root.text !== ""
                text: root.text
                color: root.danger ? Theme.bad : Theme.text
                // Dark edges keep white readable on the lighter gradients.
                style: root.primary ? Text.Raised : Text.Normal
                styleColor: "#40000000"
                font { family: "Nunito"; pixelSize: Math.round(root.tall * 0.35); weight: root.primary ? Font.ExtraBold : Font.Bold }
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }
}
