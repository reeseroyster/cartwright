pragma Singleton
import QtQuick

// One look, dark on purpose. The color comes from the game on screen.
QtObject {
    readonly property color ink: "#0a0b12"
    readonly property color sheet: "#151724"
    readonly property color text: "#f3f2fa"
    readonly property color soft: "#a9a8bf"
    readonly property color faint: "#75758c"
    readonly property color glass: "#0fffffff"
    readonly property color glassHover: "#1cffffff"
    readonly property color line: "#17ffffff"
    readonly property color good: "#5fe3a1"
    readonly property color warn: "#ffc46b"
    readonly property color bad: "#ff8080"

    // The current game's colors. Main sets these; everything else follows.
    property color from: "#8f7bff"
    property color to: "#d14fd0"
    Behavior on from { ColorAnimation { duration: 500 } }
    Behavior on to { ColorAnimation { duration: 500 } }

    property bool compact: false
    readonly property int gap: compact ? 12 : 18
    readonly property int edge: compact ? 16 : 36
    readonly property int radius: 18

    function alpha(c, a) { return Qt.rgba(c.r, c.g, c.b, a) }
    function shot(id, n, mode, radius) { return "image://shot/" + id.replace(":", "~") + "/" + n + "/" + mode + "/" + radius }
    function short(n) { return n >= 1e6 ? (n / 1e6).toFixed(1) + "M" : n >= 1e4 ? Math.round(n / 1e3) + "k" : n >= 1e3 ? (n / 1e3).toFixed(1) + "k" : String(n) }
}
