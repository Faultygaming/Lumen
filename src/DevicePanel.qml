import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Every device OpenRGB found, with its lights: drag one onto the canvas,
// tick it on or off the canvas, and tell Lumen what is plugged into each
// addressable header.
Item {
    id: panel
    property PieceGhost ghost

    ListView {
        id: list
        objectName: "deviceList"
        anchors.fill: parent
        anchors.margins: 10
        clip: true
        spacing: 10
        // A model that updates cards in place, so the list keeps its place
        // when a header's strips change.
        model: backend.deviceModel
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        delegate: Rectangle {
            id: card
            required property var modelData
            width: ListView.view.width
            implicitHeight: content.implicitHeight + 20
            radius: Math.min(8, theme.radius)
            color: theme.colors.lighter_background || theme.colors.selection

            ColumnLayout {
                id: content
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 10
                spacing: 4

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Label {
                            Layout.fillWidth: true
                            text: card.modelData.name
                            font.bold: true
                            elide: Text.ElideRight
                        }
                        Label {
                            Layout.fillWidth: true
                            text: [card.modelData.typeName, card.modelData.vendor].filter(s => s !== "").join("  ·  ")
                            font.pixelSize: 12
                            color: Qt.alpha(theme.foreground, 0.62)
                            elide: Text.ElideRight
                        }
                    }
                    Switch {
                        objectName: "enable:" + card.modelData.key
                        checked: card.modelData.enabled
                        enabled: card.modelData.canDrive
                        onToggled: backend.setDeviceEnabled(card.modelData.key, checked)
                        ToolTip.visible: hovered
                        ToolTip.text: checked ? qsTr("Lumen sets this device's colors")
                                              : qsTr("Lumen leaves this device alone")
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: !card.modelData.canDrive
                    text: qsTr("OpenRGB can't set this device's colors one LED at a time, so Lumen leaves it alone.")
                    wrapMode: Text.Wrap
                    font.pixelSize: 12
                    color: theme.colors.yellow || theme.foreground
                }

                // What the device shows once Lumen lets go of it. Some
                // controllers can't say what they showed before, and then
                // nothing is remembered to go back to.
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    visible: card.modelData.canDrive && card.modelData.enabled
                    spacing: 2
                    Label {
                        text: qsTr("When Lumen quits")
                        font.pixelSize: 12
                        color: Qt.alpha(theme.foreground, 0.62)
                    }
                    ComboBox {
                        id: quitBox
                        objectName: "quit:" + card.modelData.key
                        Layout.fillWidth: true
                        Material.roundedScale: theme.radius
                        font.pixelSize: 12
                        implicitHeight: 36
                        topInset: 0
                        bottomInset: 0
                        textRole: "text"
                        valueRole: "value"
                        readonly property string remembered: card.modelData.restoreMode || ""
                        // The index comes from the list itself, not indexOfValue():
                        // a new box runs its bindings before it has a model, and
                        // indexOfValue() would never look again.
                        readonly property var choices: {
                            const items = [{ value: "", text: remembered !== ""
                                             ? qsTr("Back to %1").arg(remembered)
                                             : qsTr("Keep the last colors") }]
                            if (remembered !== "")
                                items.push({ value: "keep", text: qsTr("Keep the last colors") })
                            items.push({ value: "off", text: qsTr("Turn off") })
                            for (const name of card.modelData.modes || []) {
                                if (name !== remembered)
                                    items.push({ value: "mode:" + name, text: name })
                            }
                            return items
                        }
                        model: choices
                        currentIndex: {
                            const wanted = card.modelData.quitMode || ""
                            return Math.max(0, choices.findIndex(choice => choice.value === wanted))
                        }
                        onActivated: backend.setQuitMode(card.modelData.key, currentValue)
                    }
                }

                Repeater {
                    model: card.modelData.zones

                    ColumnLayout {
                        id: zoneBlock
                        required property var modelData
                        readonly property var zone: modelData
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        spacing: 2
                        opacity: card.modelData.enabled ? 1 : 0.5

                        // An addressable header: what's plugged into it is
                        // for the user to say, so it gets its own heading.
                        RowLayout {
                            Layout.fillWidth: true
                            visible: zoneBlock.zone.resizable
                            spacing: 4

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Label {
                                    Layout.fillWidth: true
                                    text: zoneBlock.zone.name
                                    font.pixelSize: 13
                                    font.bold: true
                                    // Header names differ only at the end
                                    // ("... Header 1", "... Header 2"), so cut
                                    // short they all look alike.
                                    wrapMode: Text.Wrap
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("%1 of %2 LEDs set up").arg(zoneBlock.zone.leds.toLocaleString(Qt.locale(), 'f', 0))
                                                                     .arg(zoneBlock.zone.max.toLocaleString(Qt.locale(), 'f', 0))
                                    font.pixelSize: 11
                                    color: Qt.alpha(theme.foreground, 0.62)
                                    elide: Text.ElideRight
                                }
                            }
                            Button {
                                objectName: "addFan:" + card.modelData.key + ":" + zoneBlock.zone.name
                                text: qsTr("+ Fan")
                                flat: true
                                font.pixelSize: 12
                                enabled: zoneBlock.zone.free > 0 && card.modelData.enabled
                                Material.roundedScale: theme.radius
                                onClicked: backend.addComponent(card.modelData.key, zoneBlock.zone.name, "fan")
                            }
                            Button {
                                objectName: "addStrip:" + card.modelData.key + ":" + zoneBlock.zone.name
                                text: qsTr("+ Strip")
                                flat: true
                                font.pixelSize: 12
                                enabled: zoneBlock.zone.free > 0 && card.modelData.enabled
                                Material.roundedScale: theme.radius
                                onClicked: backend.addComponent(card.modelData.key, zoneBlock.zone.name, "strip")
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            Layout.leftMargin: 8
                            visible: zoneBlock.zone.resizable && zoneBlock.zone.pieces.length === 0
                            text: qsTr("Nothing set up here yet. Add the fans and strips plugged into this header.")
                            wrapMode: Text.Wrap
                            font.pixelSize: 12
                            color: Qt.alpha(theme.foreground, 0.62)
                        }

                        Repeater {
                            model: zoneBlock.zone.pieces

                            // One thing on the canvas: click it to select it,
                            // drag it onto the canvas to put it there.
                            Rectangle {
                                id: row
                                required property var modelData
                                readonly property bool isSelected: modelData.id === backend.selected
                                readonly property bool placed: backend.placedIds.includes(modelData.id)
                                Layout.fillWidth: true
                                Layout.leftMargin: zoneBlock.zone.resizable ? 8 : 0
                                implicitHeight: 34
                                radius: Math.min(4, theme.radius)
                                color: isSelected ? (theme.colors.selection || theme.background)
                                                  : rowArea.containsMouse ? Qt.alpha(theme.foreground, 0.06) : "transparent"
                                border.width: isSelected ? 1 : 0
                                border.color: theme.accent

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 6
                                    anchors.rightMargin: 2
                                    spacing: 6

                                    Label {
                                        text: "⠿"
                                        color: Qt.alpha(theme.foreground, 0.62)
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: row.modelData.label
                                        elide: Text.ElideRight
                                    }
                                    Label {
                                        text: qsTr("%Ln LEDs", "", row.modelData.leds)
                                        font.pixelSize: 12
                                        color: Qt.alpha(theme.foreground, 0.62)
                                    }
                                    CheckBox {
                                        objectName: "place:" + row.modelData.id
                                        checked: row.placed
                                        onToggled: backend.setPlaced(row.modelData.id, checked)
                                        ToolTip.visible: hovered
                                        ToolTip.text: qsTr("Show on the canvas")
                                    }
                                }

                                MouseArea {
                                    id: rowArea
                                    // The checkbox keeps its own clicks.
                                    anchors.fill: parent
                                    anchors.rightMargin: 44
                                    hoverEnabled: true
                                    preventStealing: true
                                    cursorShape: dragging ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                    property point pressedAt
                                    property bool dragging: false

                                    onPressed: (mouse) => {
                                        pressedAt = Qt.point(mouse.x, mouse.y)
                                        dragging = false
                                    }
                                    onPositionChanged: (mouse) => {
                                        if (!pressed || !panel.ghost)
                                            return
                                        if (!dragging && Math.hypot(mouse.x - pressedAt.x, mouse.y - pressedAt.y) > 6) {
                                            dragging = true
                                            panel.ghost.begin(row.modelData.id, row.modelData.label)
                                        }
                                        if (dragging)
                                            panel.ghost.moveTo(mapToItem(panel.ghost.parent, mouse.x, mouse.y))
                                    }
                                    onReleased: {
                                        if (dragging)
                                            panel.ghost.finish()
                                        else if (row.placed)
                                            backend.select(row.modelData.id)
                                        else
                                            backend.setPlaced(row.modelData.id, true)
                                        dragging = false
                                    }
                                    onCanceled: {
                                        if (dragging)
                                            panel.ghost.cancel()
                                        dragging = false
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // Never a blank pane.
    Label {
        anchors.centerIn: parent
        width: parent.width - 48
        visible: list.count === 0
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: backend.status === "connected" ? qsTr("OpenRGB found no devices. They show up here as soon as it does.")
                                             : qsTr("Devices show up here once Lumen is connected to OpenRGB.")
        color: Qt.alpha(theme.foreground, 0.62)
    }
}
