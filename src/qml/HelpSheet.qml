import QtQuick

Sheet {
    title: "Keys"
    Grid {
        columns: 2
        columnSpacing: 26; rowSpacing: 10
        Repeater {
            model: ["Arrows", "Move around", "Enter", "Open, install or play", "Esc", "Back", "/", "Search", "1 to 4", "Switch page", "PgUp, PgDn", "Previous or next page", "Q", "Quit",
                    "Controller", "A opens, B goes back, Y searches, shoulders switch page"]
            Text {
                required property string modelData
                required property int index
                width: index % 2 ? 300 : implicitWidth
                wrapMode: Text.Wrap
                text: modelData
                color: index % 2 ? Theme.soft : Theme.text
                font { family: "Nunito"; pixelSize: 15; weight: index % 2 ? Font.DemiBold : Font.ExtraBold }
            }
        }
    }
}
