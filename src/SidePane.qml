import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The left side: the effects to pick from, or the devices and what of
// them is on the canvas.
Rectangle {
    id: pane
    color: theme.colors.dark_background || theme.background

    property int tab: 0
    property PieceGhost ghost
    signal tabChosen(int index)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TabBar {
            id: tabs
            Layout.fillWidth: true
            currentIndex: pane.tab
            onCurrentIndexChanged: if (currentIndex !== pane.tab) pane.tabChosen(currentIndex)
            Material.background: pane.color

            TabButton {
                objectName: "effectsTab"
                text: qsTr("Effects")
            }
            TabButton {
                objectName: "devicesTab"
                text: backend.deviceCount > 0 ? qsTr("Devices (%1)").arg(backend.deviceCount.toLocaleString(Qt.locale(), 'f', 0))
                                              : qsTr("Devices")
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: pane.tab

            EffectGallery {}
            DevicePanel { ghost: pane.ghost }
        }
    }
}
