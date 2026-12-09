import QtQuick
import QtQuick.Controls
import Lumen

// Every effect as a small live card; the playing one is outlined in the
// accent. A card moves while the pointer is over it or while it plays.
Item {
    id: gallery

    GridView {
        id: grid
        objectName: "effectGrid"
        anchors.fill: parent
        anchors.margins: 10
        clip: true
        model: backend.effects
        cellWidth: Math.floor(width / 2)
        cellHeight: cellWidth * 0.62 + 30
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        delegate: Item {
            id: card
            required property var modelData
            readonly property bool current: modelData.id === backend.effect
            width: grid.cellWidth
            height: grid.cellHeight

            Rectangle {
                id: frame
                anchors.fill: parent
                anchors.margins: 5
                radius: Math.min(8, theme.radius)
                color: theme.colors.lighter_background || theme.colors.selection
                border.width: card.current ? 2 : 1
                border.color: card.current ? theme.accent
                                           : hover.hovered ? (Qt.alpha(theme.foreground, 0.62))
                                                           : (theme.colors.selection || theme.background)

                EffectView {
                    id: thumb
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 4
                    height: parent.height - 30
                    source: backend
                    effect: card.modelData.id
                    params: card.current ? backend.effectValues : card.modelData.defaults
                    resolution: Qt.size(48, 30)
                    radius: Math.max(0, Math.min(6, theme.radius) - 2)
                    animated: backend.previewing && (hover.hovered || card.current)
                }

                Label {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    height: 26
                    verticalAlignment: Text.AlignVCenter
                    horizontalAlignment: Text.AlignLeft
                    text: card.modelData.name
                    font.pixelSize: 13
                    font.bold: card.current
                    color: card.current ? theme.accent : theme.foreground
                    elide: Text.ElideRight
                }

                HoverHandler {
                    id: hover
                    cursorShape: Qt.PointingHandCursor
                }
                TapHandler {
                    onTapped: backend.selectEffect(card.modelData.id)
                }
                ToolTip.visible: hover.hovered
                ToolTip.delay: 600
                ToolTip.text: card.modelData.description
            }
        }
    }
}
