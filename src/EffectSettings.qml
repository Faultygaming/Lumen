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
