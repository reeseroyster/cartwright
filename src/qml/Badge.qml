import QtQuick

Rectangle {
    id: root
    property string text
    property string glyph
    property color tint: Theme.text
    height: 24
    width: row.implicitWidth + 16
    radius: 12
    color: "#c0101119"
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 5
        Glyph { visible: root.glyph !== ""; name: root.glyph; size: 13; anchors.verticalCenter: parent.verticalCenter }
        Text { visible: root.text !== ""; text: root.text; color: root.tint; font { family: "Nunito"; pixelSize: 12; weight: Font.ExtraBold } }
    }
}
