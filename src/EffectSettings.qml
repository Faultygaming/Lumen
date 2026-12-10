import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The playing effect: what it does and how to tune it. Changes play at once.
Item {
    id: page

    readonly property var info: backend.effects.find(e => e.id === backend.effect) || ({ name: "", description: "" })

    Flickable {
        anchors.fill: parent
        contentHeight: column.implicitHeight + 40
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: column
            x: 20
            y: 20
            width: page.width - 40
            spacing: 14

            Label {
                text: qsTr("Effect")
                font.pixelSize: 12
                font.capitalization: Font.AllUppercase
                font.letterSpacing: 1
                color: Qt.alpha(theme.foreground, 0.62)
            }
            Label {
                objectName: "effectName"
                Layout.fillWidth: true
                Layout.topMargin: -10
                text: page.info.name
                font.pixelSize: 22
                font.bold: true
                elide: Text.ElideRight
            }
            Label {
                Layout.fillWidth: true
                Layout.topMargin: -6
                text: page.info.description
                wrapMode: Text.Wrap
                color: Qt.alpha(theme.foreground, 0.62)
            }

            // Screen glow: how sharing the screen is going, in words, and a
            // way to pick the screen again.
            ColumnLayout {
                id: screenStatus
                objectName: "screenStatus"
                visible: backend.effect === "screen"
                Layout.fillWidth: true
                spacing: 8

                readonly property string sharing: backend.screenState
                Label {
                    objectName: "screenMessage"
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    color: screenStatus.sharing === "refused" || screenStatus.sharing === "unavailable" || screenStatus.sharing === "failed"
                           ? (theme.colors.red || theme.foreground) : theme.foreground
                    text: {
                        switch (screenStatus.sharing) {
                        case "asking": return qsTr("Waiting for the desktop to share your screen. Pick a screen if it asks.")
                        case "live": return qsTr("Following your screen.")
                        case "refused": return qsTr("No screen was picked, so the canvas shows a stand-in picture.")
                        case "unavailable": return qsTr("This desktop can't share its screen with Lumen. It needs xdg-desktop-portal with screen sharing, and PipeWire.")
                        case "failed": return qsTr("Sharing the screen stopped: %1").arg(backend.screenDetail)
                        default: return backend.demo ? qsTr("The demo shows a stand-in picture instead of your screen.")
                                      : backend.lightsOn ? qsTr("Not sharing the screen.")
                                                         : qsTr("Turn the lights on to follow the screen.")
                        }
                    }
                }
                Button {
                    objectName: "chooseScreen"
                    visible: screenStatus.sharing === "live" || screenStatus.sharing === "refused" || screenStatus.sharing === "failed"
                    Layout.fillWidth: true
                    text: screenStatus.sharing === "live" ? qsTr("Choose another screen") : qsTr("Choose a screen")
                    Material.roundedScale: theme.radius
                    onClicked: backend.chooseScreen()
                }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    font.pixelSize: 12
                    color: Qt.alpha(theme.foreground, 0.62)
                    text: qsTr("Move the screen frame on the canvas to where your monitor is. The picture stays on this computer and is never saved.")
                }
            }

            Repeater {
                model: backend.effectParams
                ParamControl {
                    required property var modelData
                    Layout.fillWidth: true
                    param: modelData
                    value: backend.effectValues[modelData.key]
                }
            }

            Button {
                objectName: "resetEffect"
                Layout.topMargin: 4
                Layout.fillWidth: true
                text: qsTr("Reset to the defaults")
                flat: true
                Material.roundedScale: theme.radius
                onClicked: backend.resetEffect()
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                Layout.topMargin: 6
                color: theme.colors.selection || theme.foreground
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Every LED takes the color the effect has where the LED sits on the canvas. Click a device on the canvas to change how it sits.")
                wrapMode: Text.Wrap
                font.pixelSize: 12
                color: Qt.alpha(theme.foreground, 0.62)
            }
        }
    }
}
