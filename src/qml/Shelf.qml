import QtQuick

// A titled row of cards that scrolls sideways.
FocusScope {
    id: root
    property string title
    property var hacks: []
    property bool showGame: false
    property alias list: list
    property bool near: true
    property bool owned: false
    signal opened(string id)
    visible: hacks.length > 0
    implicitHeight: visible ? 44 + list.height : 0
    activeFocusOnTab: visible

    Text {
        x: Theme.edge
        text: root.title
        color: Theme.text
        font { family: "Nunito"; pixelSize: 19; weight: Font.ExtraBold }
    }
    ListView {
        id: list
        y: 36
        width: parent.width
        height: Theme.compact ? 226 : 262
        orientation: ListView.Horizontal
        focus: true
        model: root.hacks
        leftMargin: Theme.edge - 6
        rightMargin: Theme.edge - 6
        cacheBuffer: 300
        boundsBehavior: Flickable.StopAtBounds
        highlightMoveDuration: 200
        preferredHighlightBegin: Theme.edge
        preferredHighlightEnd: width - Theme.edge - 240
        highlightRangeMode: ListView.ApplyRange
        delegate: HackCard {
            required property var modelData
            required property int index
            width: Theme.compact ? 208 : 248
            height: ListView.view.height
            hack: modelData
            showGame: root.showGame
            near: root.near
            owned: root.owned
            current: ListView.isCurrentItem && root.activeFocus
            onOpened: { list.currentIndex = index; root.opened(hack.id) }
        }
        Keys.onReturnPressed: if (currentIndex >= 0) root.opened(root.hacks[currentIndex].id)
    }
}
