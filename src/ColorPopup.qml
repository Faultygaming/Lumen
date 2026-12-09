import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Pick a color: shade on the square, hue on the bar, one of the theme's
// colors, or a hex code. The lights follow as it changes.
Popup {
    id: popup
    property color color: "white"
    signal picked(color picked)

    // Hue, saturation and value, kept apart so a gray keeps its hue while
    // the square is dragged through it.
    property real hue: 0
    property real sat: 1
    property real val: 1

    padding: 14
    focus: true
    Material.roundedScale: theme.radius
    background: Rectangle {
        color: theme.background
        border.color: theme.colors.selection || theme.foreground
        radius: theme.radius
    }

    onAboutToShow: {
        if (popup.color.hsvHue >= 0)
            hue = popup.color.hsvHue
        sat = popup.color.hsvSaturation
        val = popup.color.hsvValue
        hex.text = popup.color.toString().toUpperCase()
    }

    function choose(h: real, s: real, v: real) {
        hue = Math.max(0, Math.min(1, h))
        sat = Math.max(0, Math.min(1, s))
        val = Math.max(0, Math.min(1, v))
        const c = Qt.hsva(hue, sat, val, 1)
        hex.text = c.toString().toUpperCase()
        popup.picked(c)
    }

    ColumnLayout {
        spacing: 12
        // A popup doesn't inherit the window's mirroring; its content opts in.
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        // Saturation across, brightness down.
        Rectangle {
            id: square
            objectName: "colorSquare"
            Layout.preferredWidth: 232
            Layout.preferredHeight: 150
            radius: Math.min(4, theme.radius)
            color: Qt.hsva(popup.hue, 1, 1, 1)
            LayoutMirroring.enabled: false

            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "white" }
                    GradientStop { position: 1; color: "transparent" }
                }
            }
            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                gradient: Gradient {
                    GradientStop { position: 0; color: "transparent" }
                    GradientStop { position: 1; color: "black" }
                }
            }
            Rectangle {
                width: 14
                height: 14
                radius: 7
                x: popup.sat * square.width - 7
                y: (1 - popup.val) * square.height - 7
                color: "transparent"
                border.color: popup.val > 0.5 ? "black" : "white"
                border.width: 2
            }
            MouseArea {
                anchors.fill: parent
                preventStealing: true
                function pick(x: real, y: real) { popup.choose(popup.hue, x / square.width, 1 - y / square.height) }
                onPressed: (mouse) => pick(mouse.x, mouse.y)
                onPositionChanged: (mouse) => pick(mouse.x, mouse.y)
            }
        }

        Rectangle {
            id: hueBar
            objectName: "hueBar"
            Layout.preferredWidth: 232
            Layout.preferredHeight: 14
            radius: Math.min(7, theme.radius)
            LayoutMirroring.enabled: false
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0 / 6; color: "#ff0000" }
                GradientStop { position: 1 / 6; color: "#ffff00" }
                GradientStop { position: 2 / 6; color: "#00ff00" }
                GradientStop { position: 3 / 6; color: "#00ffff" }
                GradientStop { position: 4 / 6; color: "#0000ff" }
                GradientStop { position: 5 / 6; color: "#ff00ff" }
                GradientStop { position: 6 / 6; color: "#ff0000" }
            }
            Rectangle {
                width: 6
                height: parent.height + 6
                y: -3
                x: popup.hue * hueBar.width - 3
                radius: 3
                color: "white"
                border.color: "black"
            }
            MouseArea {
                anchors.fill: parent
                anchors.margins: -4
                preventStealing: true
                function pick(x: real) { popup.choose((x - 4) / hueBar.width, Math.max(popup.sat, 0.05), Math.max(popup.val, 0.05)) }
                onPressed: (mouse) => pick(mouse.x)
                onPositionChanged: (mouse) => pick(mouse.x)
            }
        }

        // The theme's own colors first, then plain white.
        Flow {
            Layout.preferredWidth: 232
            spacing: 6
            Repeater {
                model: [theme.accent, theme.colors.red, theme.colors.orange, theme.colors.yellow, theme.colors.green,
                        theme.colors.cyan, theme.colors.blue, theme.colors.magenta, "#ffffff"]
                Rectangle {
                    required property var modelData
                    width: 20
                    height: 20
                    radius: Math.min(4, theme.radius)
                    color: modelData
                    border.color: theme.colors.selection || theme.foreground
                    TapHandler {
                        onTapped: {
                            const c = Qt.color(parent.color)
                            popup.choose(c.hsvHue >= 0 ? c.hsvHue : popup.hue, c.hsvSaturation, c.hsvValue)
                        }
                    }
                }
            }
        }

        TextField {
            id: hex
            objectName: "hexField"
            Layout.preferredWidth: 232
            placeholderText: qsTr("Hex code")
            font.family: "monospace"
            Material.roundedScale: theme.radius
            validator: RegularExpressionValidator { regularExpression: /#?[0-9a-fA-F]{0,6}/ }
            onEditingFinished: {
                const code = text.startsWith("#") ? text : "#" + text
                if (/^#[0-9a-fA-F]{6}$/.test(code)) {
                    const c = Qt.color(code)
                    popup.choose(c.hsvHue >= 0 ? c.hsvHue : popup.hue, c.hsvSaturation, c.hsvValue)
                }
            }
        }
    }
}
