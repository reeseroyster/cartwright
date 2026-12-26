import QtQuick
import QtQuick.Shapes

// The backdrop: two pools of the current game's colors on near black. It only
// repaints when the colors change, so an idle window costs nothing.
Rectangle {
    color: Theme.ink
    component Pool: Shape {
        property color tint
        property real strength: 0.4
        property real across: 900
        width: across; height: across
        ShapePath {
            strokeWidth: -1
            fillGradient: RadialGradient {
                centerX: across / 2; centerY: across / 2; focalX: centerX; focalY: centerY; centerRadius: across / 2
                GradientStop { position: 0; color: Theme.alpha(tint, strength) }
                GradientStop { position: 0.5; color: Theme.alpha(tint, strength * 0.32) }
                GradientStop { position: 1; color: Theme.alpha(tint, 0) }
            }
            PathRectangle { width: across; height: across }
        }
    }
    Pool { across: Math.max(parent.width, 700) * 0.95; x: -across * 0.3; y: -across * 0.5; tint: Theme.from; strength: 0.42 }
    Pool { across: Math.max(parent.width, 700) * 1.05; x: parent.width - across * 0.62; y: parent.height - across * 0.55; tint: Theme.to; strength: 0.4 }
}
