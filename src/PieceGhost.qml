import QtQuick
import QtQuick.Controls

// What follows the pointer while a device is dragged from the list onto
// the canvas. One for the window, so it draws above every pane.
Rectangle {
    id: ghost
    property string pieceId
    property string label

    width: ghostLabel.implicitWidth + 28
    height: 32
    radius: Math.min(16, theme.radius)
    color: theme.accent
    opacity: 0.92
    visible: Drag.active
    z: 100

    Drag.keys: ["lumen-piece"]
    Drag.hotSpot.x: width / 2
    Drag.hotSpot.y: height / 2

    function begin(id: string, text: string) {
        pieceId = id
        label = text
        Drag.active = true
    }
    function moveTo(point: point) {
        x = point.x - width / 2
        y = point.y - height / 2
    }
    function finish() {
        if (Drag.active)
            Drag.drop()
        Drag.active = false
    }
    function cancel() {
        Drag.cancel()
        Drag.active = false
    }

    Label {
        id: ghostLabel
        anchors.centerIn: parent
        text: ghost.label
        color: theme.accentForeground
        font.bold: true
    }
}
