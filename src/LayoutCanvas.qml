import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import Lumen

// The room, flattened: each device's lights where they are in the case.
// The effect plays across the whole canvas, and every LED takes the color
// under it.
Item {
    id: root

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 12

        // The canvas keeps its shape and takes as much room as it can.
        Item {
            id: room
            Layout.fillWidth: true
            Layout.fillHeight: true

            Rectangle {
                id: canvas
                objectName: "canvasArea"
                readonly property real unit: width / backend.canvasWidth
                width: Math.min(room.width, room.height * backend.canvasWidth / backend.canvasHeight)
                height: width * backend.canvasHeight / backend.canvasWidth
                anchors.centerIn: parent
                radius: Math.min(10, theme.radius)
                color: "#07080b"
                border.width: drop.containsDrag ? 2 : 1
                border.color: drop.containsDrag ? theme.accent : (theme.colors.selection || theme.foreground)
                clip: true
                // The canvas is a map of the case, not text: it reads left to
                // right in every language.
                LayoutMirroring.enabled: false
                LayoutMirroring.childrenInherit: true

                // The effect itself, faint, so it's clear what the LEDs pick
                // their colors from.
                EffectView {
                    anchors.fill: parent
                    anchors.margins: 1
                    opacity: backend.lightsOn ? 0.32 : 0.06
                    source: backend
                    effect: backend.effect
                    params: backend.effectValues
                    animated: backend.previewing && backend.lightsOn
                    resolution: Qt.size(96, 60)
                    radius: canvas.radius
                }

                // A faint grid, for lining things up.
                Repeater {
                    model: 7
                    Rectangle {
                        required property int index
                        x: (index + 1) * canvas.width / 8
                        width: 1
                        height: canvas.height
                        color: Qt.rgba(1, 1, 1, 0.04)
                    }
                }
                Repeater {
                    model: 4
                    Rectangle {
                        required property int index
                        y: (index + 1) * canvas.height / 5
                        height: 1
                        width: canvas.width
                        color: Qt.rgba(1, 1, 1, 0.04)
                    }
                }

                // A click on the empty canvas lets go of the selection.
                TapHandler {
                    onTapped: backend.clearSelection()
                }

                // Screen glow's monitor, under the pieces so LEDs on or
                // around it stay easy to grab.
                MonitorFrame {
                    visible: backend.effect === "screen"
                    canvasItem: canvas
                    unit: canvas.unit
                }

                LedCanvas {
                    anchors.fill: parent
                    source: backend
                }

                Repeater {
                    model: backend.pieces
                    PieceFrame {
                        canvasItem: canvas
                        unit: canvas.unit
                    }
                }

                DropArea {
                    id: drop
                    objectName: "canvasDrop"
                    anchors.fill: parent
                    keys: ["lumen-piece"]
                    onDropped: (event) => {
                        const ghost = event.source as PieceGhost
                        if (!ghost)
                            return
                        backend.beginGesture()
                        backend.setPlaced(ghost.pieceId, true)
                        backend.movePiece(ghost.pieceId, event.x / canvas.unit, event.y / canvas.unit)
                        backend.endGesture()
                        event.accept()
                    }
                }

                Label {
                    anchors.centerIn: parent
                    width: parent.width * 0.7
                    visible: backend.status === "connected" && backend.deviceCount > 0 && backend.placedCount === 0
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: qsTr("Drag your devices here from the Devices list, where they sit in your case.")
                    color: Qt.rgba(1, 1, 1, 0.6)
                    font.pixelSize: 16
                }
            }

            StatusCard {
                anchors.centerIn: canvas
                width: Math.min(440, canvas.width - 40)
            }
        }

        // What the canvas is about, and the one thing it can't show.
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Label {
                Layout.fillWidth: true
                text: qsTr("Drag to move. Pull the round handle to turn, the corner to resize.")
                color: Qt.alpha(theme.foreground, 0.62)
                font.pixelSize: 12
                elide: Text.ElideRight
            }
            Label {
                visible: backend.deviceCount > 0
                text: qsTr("%1 of %2 on the canvas").arg(backend.placedCount.toLocaleString(Qt.locale(), 'f', 0))
                                                    .arg(backend.pieceCount.toLocaleString(Qt.locale(), 'f', 0))
                color: Qt.alpha(theme.foreground, 0.62)
                font.pixelSize: 12
            }
            Button {
                objectName: "arrangeButton"
                text: qsTr("Arrange")
                flat: true
                enabled: backend.placedCount > 0
                Material.roundedScale: theme.radius
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Arrange everything on the canvas") + "  (A)"
                onClicked: backend.arrange()
            }
        }
    }
}
