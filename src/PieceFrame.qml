import QtQuick
import QtQuick.Controls

// One device, fan or strip on the canvas: drag it to move it, pull the round
// handle to turn it and the corner to resize it. The LEDs themselves are
// drawn underneath by the LedCanvas; this is only the frame you hold.
Item {
    id: frame
    required property string pieceId
    required property string label
    required property string shape
    required property real cx
    required property real cy
    required property real w
    required property real h
    required property real angle
    required property bool placed
    required property bool selected
    required property bool controlled

    // The canvas the piece sits on, and its pixels per canvas unit.
    property Item canvasItem
    property real unit: 1

    readonly property bool round: shape === "ring" || shape === "dot"
    readonly property bool active: selected || body.containsMouse || body.pressed

    objectName: "piece:" + pieceId
    visible: placed
    x: (cx - w / 2) * unit
    y: (cy - h / 2) * unit
    width: w * unit
    height: h * unit
    rotation: angle
    z: selected ? 2 : body.containsMouse ? 1 : 0

    function canvasPoint(item: Item, x: real, y: real): point {
        return item.mapToItem(frame.canvasItem, x, y)
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: -5
        radius: frame.round ? Math.min(width, height) / 2 : Math.min(4, theme.radius)
        color: frame.selected ? Qt.alpha(theme.accent, 0.10) : "transparent"
        border.width: frame.selected ? 2 : 1
        border.color: frame.selected ? theme.accent : Qt.rgba(1, 1, 1, frame.active ? 0.55 : 0.14)
    }

    // The body: a thin strip still gets a hand-sized place to hold.
    MouseArea {
        id: body
        anchors.fill: parent
        anchors.leftMargin: -Math.max(5, (18 - frame.width) / 2)
        anchors.rightMargin: -Math.max(5, (18 - frame.width) / 2)
        anchors.topMargin: -Math.max(5, (18 - frame.height) / 2)
        anchors.bottomMargin: -Math.max(5, (18 - frame.height) / 2)
        hoverEnabled: true
        preventStealing: true
        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor

        property point pressedAt
        property real startX
        property real startY

        onPressed: (mouse) => {
            backend.select(frame.pieceId)
            pressedAt = frame.canvasPoint(body, mouse.x, mouse.y)
            startX = frame.cx
            startY = frame.cy
            backend.beginGesture()
        }
        onPositionChanged: (mouse) => {
            if (!pressed)
                return
            const p = frame.canvasPoint(body, mouse.x, mouse.y)
            backend.movePiece(frame.pieceId, startX + (p.x - pressedAt.x) / frame.unit,
                              startY + (p.y - pressedAt.y) / frame.unit)
        }
        onReleased: backend.endGesture()
        onCanceled: backend.endGesture()
        onDoubleClicked: backend.identify(frame.pieceId)
    }

    // Turn: the handle above the piece points the way the piece's top does.
    Rectangle {
        visible: frame.selected
        x: frame.width / 2 - 0.5
        y: -24
        width: 1
        height: 19
        color: theme.accent
    }
    Rectangle {
        id: rotateHandle
        objectName: "rotateHandle"
        visible: frame.selected
        width: 14
        height: 14
        radius: 7
        x: frame.width / 2 - width / 2
        y: -24 - height
        color: theme.accent
        border.color: theme.accentForeground
        border.width: 2

        MouseArea {
            id: rotateArea
            anchors.fill: parent
            anchors.margins: -6
            preventStealing: true
            cursorShape: Qt.CrossCursor
            onPressed: backend.beginGesture()
            onPositionChanged: (mouse) => {
                if (!pressed)
                    return
                const p = frame.canvasPoint(rotateArea, mouse.x, mouse.y)
                let degrees = Math.atan2(p.y - frame.cy * frame.unit, p.x - frame.cx * frame.unit) * 180 / Math.PI + 90
                // Steps of 15 degrees unless Shift is held, for a free angle.
                if (!(mouse.modifiers & Qt.ShiftModifier))
                    degrees = Math.round(degrees / 15) * 15
                backend.setRotation(frame.pieceId, degrees)
            }
            onReleased: backend.endGesture()
            onCanceled: backend.endGesture()
        }
    }

    // Resize from the corner; the middle stays where it is.
    Rectangle {
        objectName: "resizeHandle"
        visible: frame.selected && frame.shape !== "dot"
        width: 12
        height: 12
        radius: Math.min(3, theme.radius)
        x: frame.width + 5 - width / 2
        y: frame.height + 5 - height / 2
        color: theme.background
        border.color: theme.accent
        border.width: 2

        MouseArea {
            id: resizeArea
            anchors.fill: parent
            anchors.margins: -6
            preventStealing: true
            cursorShape: Qt.SizeFDiagCursor

            property point pressedAt
            property real startW
            property real startH

            onPressed: (mouse) => {
                pressedAt = frame.canvasPoint(resizeArea, mouse.x, mouse.y)
                startW = frame.w
                startH = frame.h
                backend.beginGesture()
            }
            onPositionChanged: (mouse) => {
                if (!pressed)
                    return
                const p = frame.canvasPoint(resizeArea, mouse.x, mouse.y)
                // The pull in the piece's own directions, so a turned strip
                // still grows along its length.
                const a = -frame.angle * Math.PI / 180
                const dx = p.x - pressedAt.x, dy = p.y - pressedAt.y
                const along = dx * Math.cos(a) - dy * Math.sin(a)
                const across = dx * Math.sin(a) + dy * Math.cos(a)
                backend.resizePiece(frame.pieceId, startW + 2 * along / frame.unit, startH + 2 * across / frame.unit)
            }
            onReleased: backend.endGesture()
            onCanceled: backend.endGesture()
        }
    }

    // The name, upright under the piece however it's turned.
    Item {
        x: frame.width / 2
        y: frame.height / 2
        rotation: -frame.angle
        visible: frame.active

        readonly property real reach: {
            const a = frame.angle * Math.PI / 180
            return (Math.abs(frame.width * Math.sin(a)) + Math.abs(frame.height * Math.cos(a))) / 2
        }

        Rectangle {
            x: -width / 2
            y: parent.reach + 10
            width: nameLabel.implicitWidth + 16
            height: nameLabel.implicitHeight + 6
            radius: Math.min(4, theme.radius)
            color: Qt.rgba(0, 0, 0, 0.72)

            Label {
                id: nameLabel
                anchors.centerIn: parent
                text: frame.label
                color: "white"
                font.pixelSize: 12
            }
        }
    }
}
