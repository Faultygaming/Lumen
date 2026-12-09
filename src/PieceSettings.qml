import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The selected device, fan or strip: how its LEDs are laid out, and for a
// fan or strip on a header, how many LEDs it has.
Item {
    id: page
    readonly property var sel: backend.selection
    readonly property string pieceId: sel.id || ""

    component Heading: Label {
        Layout.topMargin: 6
        font.pixelSize: 12
        font.capitalization: Font.AllUppercase
        font.letterSpacing: 1
        color: Qt.alpha(theme.foreground, 0.62)
    }

    // A slider that is one step to undo however far it's dragged.
    component GestureSlider: Slider {
        Layout.fillWidth: true
        stepSize: 1
        onPressedChanged: pressed ? backend.beginGesture() : backend.endGesture()
    }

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
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                Heading {
                    Layout.topMargin: 0
                    Layout.fillWidth: true
                    text: page.sel.component ? (page.sel.kind === "fan" ? qsTr("Fan") : qsTr("Strip")) : qsTr("Device")
                }
                ToolButton {
                    objectName: "deselect"
                    text: "✕"
                    Material.roundedScale: theme.radius
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Back to the effect") + "  (Esc)"
                    onClicked: backend.clearSelection()
                }
            }
            Label {
                objectName: "pieceName"
                Layout.fillWidth: true
                Layout.topMargin: -12
                text: page.sel.label || ""
                font.pixelSize: 22
                font.bold: true
                elide: Text.ElideRight
            }
            Label {
                Layout.fillWidth: true
                text: [page.sel.deviceName, page.sel.zone !== page.sel.label ? page.sel.zone : ""].filter(s => s).join("  ·  ")
                wrapMode: Text.Wrap
                color: Qt.alpha(theme.foreground, 0.62)
            }
            Label {
                Layout.topMargin: -6
                text: qsTr("%Ln LEDs", "", page.sel.leds || 0)
                color: Qt.alpha(theme.foreground, 0.62)
            }
            Label {
                Layout.fillWidth: true
                visible: page.sel.controlled === false
                text: qsTr("Lumen isn't setting this device's colors. Turn it on in the Devices list.")
                wrapMode: Text.Wrap
                font.pixelSize: 12
                color: theme.colors.yellow || theme.foreground
            }

            // How many LEDs a fan or strip on a header has: only the user
            // can count them.
            Heading {
                visible: page.sel.component === true
                text: qsTr("LEDs")
            }
            RowLayout {
                Layout.fillWidth: true
                visible: page.sel.component === true
                spacing: 10
                SpinBox {
                    objectName: "ledCount"
                    from: 1
                    to: Math.max(1, page.sel.maxLeds || 1)
                    value: page.sel.leds || 1
                    editable: true
                    Material.roundedScale: theme.radius
                    onValueModified: backend.setComponentLeds(page.pieceId, value)
                }
                Label {
                    Layout.fillWidth: true
                    text: page.sel.kind === "fan" ? qsTr("It says on the box. Most fans have 8 to 24.")
                                                  : qsTr("It says on the box, or count them.")
                    wrapMode: Text.Wrap
                    font.pixelSize: 12
                    color: Qt.alpha(theme.foreground, 0.62)
                }
            }

            Heading { text: qsTr("Shape") }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: [
                        { id: "strip", name: qsTr("Line") },
                        { id: "ring", name: qsTr("Ring") },
                        { id: "grid", name: qsTr("Grid") },
                        { id: "dot", name: qsTr("Point") }
                    ]
                    Button {
                        id: shapeButton
                        required property var modelData
                        readonly property bool current: page.sel.shape === modelData.id
                        objectName: "shape:" + modelData.id
                        Layout.fillWidth: true
                        text: modelData.name
                        highlighted: current
                        flat: !current
                        leftPadding: 4
                        rightPadding: 4
                        Material.roundedScale: theme.radius
                        onClicked: backend.setShape(page.pieceId, modelData.id)
                        contentItem: Label {
                            text: shapeButton.text
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                            color: shapeButton.current ? theme.accentForeground : theme.foreground
                        }
                    }
                }
            }
            // The switch's own caption can't wrap, and a long translation
            // would push the pane wider than the window.
            RowLayout {
                Layout.fillWidth: true
                spacing: 4
                Switch {
                    id: reverseSwitch
                    objectName: "reverse"
                    checked: page.sel.reverse === true
                    onToggled: backend.setReverse(page.pieceId, checked)
                }
                Label {
                    Layout.fillWidth: true
                    text: qsTr("Run the LEDs the other way")
                    wrapMode: Text.Wrap
                    TapHandler {
                        onTapped: backend.setReverse(page.pieceId, !reverseSwitch.checked)
                    }
                }
            }

            Heading { text: qsTr("Turn") }
            RowLayout {
                Layout.fillWidth: true
                GestureSlider {
                    objectName: "rotation"
                    from: 0
                    to: 359
                    value: page.sel.rotation || 0
                    onMoved: backend.setRotation(page.pieceId, value)
                }
                Label {
                    Layout.preferredWidth: 44
                    text: qsTr("%1°").arg(Number(page.sel.rotation || 0).toLocaleString(Qt.locale(), 'f', 0))
                    color: Qt.alpha(theme.foreground, 0.62)
                    font.features: { "tnum": 1 }
                }
            }

            Heading {
                visible: page.sel.shape !== "dot"
                text: qsTr("Size")
            }
            GridLayout {
                Layout.fillWidth: true
                visible: page.sel.shape !== "dot"
                columns: 2
                columnSpacing: 10
                rowSpacing: 0
                Label { text: qsTr("Width") }
                GestureSlider {
                    objectName: "width"
                    from: 6
                    to: backend.canvasWidth
                    value: page.sel.w || 6
                    onMoved: backend.resizePiece(page.pieceId, value, page.sel.h)
                }
                Label { text: qsTr("Height") }
                GestureSlider {
                    objectName: "height"
                    from: 6
                    to: backend.canvasHeight
                    value: page.sel.h || 6
                    onMoved: backend.resizePiece(page.pieceId, page.sel.w, value)
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                Layout.topMargin: 8
                Layout.bottomMargin: 4
                color: theme.colors.selection || theme.foreground
            }

            Button {
                objectName: "identify"
                Layout.fillWidth: true
                text: qsTr("Flash its lights")
                Material.roundedScale: theme.radius
                ToolTip.visible: hovered
                ToolTip.text: qsTr("To find which one it is in your case") + "  (I)"
                onClicked: backend.identify(page.pieceId)
            }
            Button {
                objectName: "takeOff"
                Layout.fillWidth: true
                text: qsTr("Take it off the canvas")
                flat: true
                Material.roundedScale: theme.radius
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Its lights go dark; put it back from the Devices list") + "  (Delete)"
                onClicked: backend.setPlaced(page.pieceId, false)
            }
            Button {
                objectName: "removeComponent"
                Layout.fillWidth: true
                visible: page.sel.component === true
                text: page.sel.kind === "fan" ? qsTr("Remove this fan") : qsTr("Remove this strip")
                flat: true
                Material.roundedScale: theme.radius
                Material.foreground: theme.colors.red || theme.foreground
                onClicked: backend.removeComponent(page.pieceId)
            }
        }
    }
}
