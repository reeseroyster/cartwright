import QtQuick
import QtQuick.Templates as T

T.AbstractButton {
    id: root
    property bool on: false
    property string glyph
    implicitHeight: 34
    implicitWidth: row.implicitWidth + 26
    focusPolicy: Qt.StrongFocus
    Keys.onReturnPressed: click()
    HoverHandler { cursorShape: Qt.PointingHandCursor }
    background: Rectangle {
        radius: height / 2
        color: root.on ? Theme.alpha(Theme.from, 0.28) : root.hovered ? Theme.glassHover : Theme.glass
        border { width: root.visualFocus ? 2 : 1; color: root.visualFocus ? "white" : root.on ? Theme.alpha(Theme.from, 0.8) : Theme.line }
    }
    contentItem: Item {
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 7
            Glyph { visible: root.glyph !== ""; name: root.glyph; size: 15; anchors.verticalCenter: parent.verticalCenter }
            Text { text: root.text; color: root.on ? "white" : Theme.soft; font { family: "Nunito"; pixelSize: 13; weight: Font.Bold } }
        }
    }
}
