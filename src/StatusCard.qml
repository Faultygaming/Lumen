import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Over the canvas while there's nothing to light: what's wrong, in plain
// words, and what to do about it.
Rectangle {
    id: card
    objectName: "statusCard"
    readonly property bool busy: backend.status === "connecting" || backend.status === "starting"
    readonly property bool noDevices: backend.status === "connected" && backend.deviceCount === 0

    visible: backend.status !== "connected" || noDevices
    implicitHeight: column.implicitHeight + 48
    radius: Math.min(10, theme.radius)
    color: theme.background
    border.color: theme.colors.selection || theme.foreground

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.margins: 24
        spacing: 10

        BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: 40
            Layout.preferredHeight: 40
            visible: card.busy
            running: card.busy
        }

        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            font.pixelSize: 18
            font.bold: true
            text: {
                if (card.noDevices)
                    return qsTr("OpenRGB found no devices")
                switch (backend.status) {
                case "connecting": return qsTr("Connecting to OpenRGB…")
                case "starting": return qsTr("Starting OpenRGB…")
                case "missing": return qsTr("OpenRGB isn't installed")
                case "failed": return qsTr("OpenRGB didn't start")
                default: return qsTr("OpenRGB isn't running")
                }
            }
        }

        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: Qt.alpha(theme.foreground, 0.62)
            text: {
                if (card.noDevices)
                    return qsTr("Some devices need OpenRGB's udev rules, or the i2c modules loaded, before it can see them. OpenRGB's own window shows what it finds.")
                switch (backend.status) {
                case "connecting": return qsTr("Lumen reaches your devices through OpenRGB's server.")
                case "starting": return qsTr("It looks for your devices first, which can take a minute.")
                case "missing": return qsTr("Lumen reaches your devices through OpenRGB. Install it, and Lumen starts it when it needs it.")
                case "failed": return qsTr("This is what it said:")
                default: return qsTr("Start OpenRGB with its SDK server on, and Lumen connects by itself.")
                }
            }
        }

        // The install command, or what OpenRGB said when it gave up.
        Label {
            Layout.fillWidth: true
            visible: text !== ""
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            font.family: "monospace"
            font.pixelSize: 12
            color: theme.foreground
            text: backend.status === "missing" ? "omarchy-pkg-add openrgb"
                                               : backend.status === "failed" ? backend.failure : ""
        }

        Button {
            id: retryButton
            objectName: "retryButton"
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 6
            // With no devices there's nothing to retry: OpenRGB tells Lumen
            // when its list changes.
            visible: !card.busy && !card.noDevices
            highlighted: true
            Material.roundedScale: theme.radius
            text: qsTr("Try again")
            onClicked: backend.retry()
            contentItem: Label {
                text: retryButton.text
                color: theme.accentForeground
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                font.bold: true
            }
        }
    }
}
