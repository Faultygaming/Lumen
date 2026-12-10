import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import Lumen

// Where the monitor sits among the lights, for Screen glow: drag it to move
// it and pull its corner to resize it. It shows the picture on the screen;
// the effect carries that picture out past its edges onto the LEDs.
Item {
    id: frame
    objectName: "monitorFrame"
    property Item canvasItem
    property real unit: 1
    readonly property var place: backend.screenFrame
    readonly property bool active: body.containsMouse || body.pressed || resizeArea.pressed

    x: (place.x - place.w / 2) * unit
    y: (place.y - place.h / 2) * unit
    width: place.w * unit
    height: place.h * unit

    function canvasPoint(item: Item, x: real, y: real): point {
        return item.mapToItem(frame.canvasItem, x, y)
    }

    // The picture itself, at full strength inside the frame: the same effect
    // the canvas shows faintly, cut to the frame.
    Item {
        anchors.fill: parent
        clip: true
        EffectView {
            x: -frame.x
            y: -frame.y
            width: frame.canvasItem ? frame.canvasItem.width : 0
            height: frame.canvasItem ? frame.canvasItem.height : 0
            source: backend
            effect: "screen"
            params: backend.effectValues
            animated: backend.previewing
            resolution: Qt.size(96, 60)
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "transparent"
        radius: Math.min(4, theme.radius)
        border.width: frame.active ? 2 : 1
        border.color: frame.active ? theme.accent : Qt.rgba(1, 1, 1, 0.55)
    }

    Label {
        anchors.left: parent.left
        anchors.bottom: parent.top
        anchors.bottomMargin: 3
        text: qsTr("Screen")
        font.pixelSize: 11
        color: Qt.rgba(1, 1, 1, 0.75)
    }

    MouseArea {
        id: body
        anchors.fill: parent
        hoverEnabled: true
        preventStealing: true
        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
        property point pressedAt
        property real startX
        property real startY
        onPressed: (mouse) => {
            backend.clearSelection()
            pressedAt = frame.canvasPoint(body, mouse.x, mouse.y)
            startX = frame.place.x
            startY = frame.place.y
            backend.beginGesture()
        }
        onPositionChanged: (mouse) => {
            if (!pressed)
                return
            const p = frame.canvasPoint(body, mouse.x, mouse.y)
            backend.moveScreen(startX + (p.x - pressedAt.x) / frame.unit, startY + (p.y - pressedAt.y) / frame.unit)
        }
        onReleased: backend.endGesture()
        onCanceled: backend.endGesture()
    }

    // Resize from the corner; the middle stays where it is.
    Rectangle {
        objectName: "monitorResize"
        width: 12
        height: 12
        radius: Math.min(3, theme.radius)
        x: frame.width - width / 2
        y: frame.height - height / 2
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
                startW = frame.place.w
                startH = frame.place.h
                backend.beginGesture()
            }
            onPositionChanged: (mouse) => {
                if (!pressed)
                    return
                const p = frame.canvasPoint(resizeArea, mouse.x, mouse.y)
                backend.resizeScreen(startW + 2 * (p.x - pressedAt.x) / frame.unit,
                                     startH + 2 * (p.y - pressedAt.y) / frame.unit)
            }
            onReleased: backend.endGesture()
            onCanceled: backend.endGesture()
        }
    }
}
