import QtQuick

// A game's tile: its own two colors, a drawing or its initials, and a soft
// shine along the top.
Item {
    id: root
    property string icon
    property string label
    property color from: "#777"
    property color to: "#333"
    property int size: 64
    width: size; height: size

    Rectangle {
        anchors.fill: parent
        radius: root.size * 0.26
        gradient: Gradient {
            orientation: Gradient.Vertical
            GradientStop { position: 0; color: root.from }
            GradientStop { position: 1; color: root.to }
        }
        Rectangle {
            anchors { fill: parent; margins: Math.max(1, root.size * 0.02) }
            radius: parent.radius * 0.95
            color: "transparent"
            border { width: Math.max(1, root.size * 0.018); color: "#38ffffff" }
        }
        Rectangle {
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: root.size * 0.05 }
            height: root.size * 0.45
            radius: parent.radius * 0.85
            gradient: Gradient {
                GradientStop { position: 0; color: "#40ffffff" }
                GradientStop { position: 1; color: "#00ffffff" }
            }
        }
    }
    Glyph {
        visible: root.icon !== ""
        anchors.centerIn: parent
        name: root.icon
        size: Math.round(root.size * 0.6)
    }
    Text {
        visible: root.icon === ""
        anchors.centerIn: parent
        text: {
            const words = root.label.replace(/^(The|Super) /, "").split(/[^A-Za-z0-9]+/).filter(w => w)
            return words.length > 1 ? words[0][0] + words[1][0] : (words[0] || "?").slice(0, 2)
        }
        color: "white"
        font { family: "Nunito"; pixelSize: Math.round(root.size * 0.38); weight: Font.Black; capitalization: Font.AllUppercase }
    }
}
