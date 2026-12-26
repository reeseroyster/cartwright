import QtQuick

Image {
    property string name
    property int size: 20
    width: size; height: size
    sourceSize: Qt.size(size, size)
    source: name ? "icons/" + name + ".svg" : ""
    smooth: true
}
