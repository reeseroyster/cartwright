import QtQuick

Rectangle {
    id: root
    property int page: 0
    signal picked(int n)
    height: 62
    width: row.implicitWidth + 20
    radius: 31
    color: "#e6161826"
    border { width: 1; color: Theme.line }

    Rectangle {
        x: row.x + root.page * 84; anchors.verticalCenter: parent.verticalCenter
        width: 76; height: 46; radius: 23
        Behavior on x { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: Theme.from }
            GradientStop { position: 1; color: Theme.to }
        }
    }
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 8
        Repeater {
            model: [["home", "Home"], ["search", "Browse"], ["library", "Library"], ["settings", "Settings"]]
            Item {
                id: tab
                required property var modelData
                required property int index
                width: 76; height: 46
                Accessible.role: Accessible.PageTab
                Accessible.name: modelData[1]
                Column {
                    anchors.centerIn: parent
                    spacing: 1
                    Glyph { name: tab.modelData[0]; size: 20; anchors.horizontalCenter: parent.horizontalCenter; opacity: root.page === tab.index ? 1 : 0.6 }
                    Text {
                        text: tab.modelData[1]
                        color: root.page === tab.index ? "white" : Theme.soft
                        font { family: "Nunito"; pixelSize: 11; weight: Font.ExtraBold }
                        anchors.horizontalCenter: parent.horizontalCenter
                    }
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: root.picked(tab.index) }
            }
        }
    }
}
