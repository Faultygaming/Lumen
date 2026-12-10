import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The strip across the top: what Lumen is connected to, and the controls
// that apply to every light at once.
Rectangle {
    id: bar
    implicitHeight: 56
    color: theme.colors.darker_background || theme.colors.dark_background || theme.background

    signal helpRequested()
    // "new", "rename" or "delete": the profile dialog to show.
    signal profileRequested(string mode)

    function openProfiles() { profileMenu.open() }

    readonly property color statusColor: {
        switch (backend.status) {
        case "connected": return theme.colors.green || theme.accent
        case "connecting":
        case "starting": return theme.colors.yellow || theme.accent
        default: return theme.colors.red || theme.foreground
        }
    }
    readonly property string statusText: {
        switch (backend.status) {
        case "connected":
            return backend.deviceCount === 0 ? qsTr("Connected, no devices found")
                                             : qsTr("%Ln devices", "", backend.deviceCount) + "  ·  " + qsTr("%Ln LEDs", "", backend.ledCount)
        case "connecting": return qsTr("Connecting to OpenRGB…")
        case "starting": return qsTr("Starting OpenRGB…")
        case "missing": return qsTr("OpenRGB isn't installed")
        case "failed": return qsTr("OpenRGB didn't start")
        default: return qsTr("OpenRGB isn't running")
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 8
        spacing: 12

        Image {
            source: "qrc:/lumen.svg"
            sourceSize: Qt.size(26, 26)
            Layout.preferredWidth: 26
            Layout.preferredHeight: 26
        }
        Label {
            text: "Lumen"
            font.pixelSize: 18
            font.bold: true
        }

        // The connection, as a chip.
        Rectangle {
            objectName: "statusChip"
            Layout.leftMargin: 8
            Layout.preferredHeight: 28
            Layout.preferredWidth: chipRow.implicitWidth + 24
            radius: Math.min(14, theme.radius)
            color: theme.colors.lighter_background || theme.colors.selection

            RowLayout {
                id: chipRow
                anchors.centerIn: parent
                spacing: 8

                Rectangle {
                    Layout.preferredWidth: 8
                    Layout.preferredHeight: 8
                    radius: 4
                    color: bar.statusColor
                }
                Label {
                    text: bar.statusText
                    font.pixelSize: 13
                }
                Label {
                    visible: backend.demo
                    text: qsTr("Demo")
                    font.pixelSize: 11
                    font.bold: true
                    color: theme.accent
                }
            }
        }

        Item { Layout.fillWidth: true }

        // A new version is installed and runs from the next start; or, where
        // the AppImage can't be replaced, one is out to download.
        Button {
            objectName: "updateButton"
            visible: backend.updateState !== ""
            text: backend.updateState === "ready" ? qsTr("Restart to update") : qsTr("Update available")
            font.pixelSize: 13
            flat: true
            Material.foreground: theme.accent
            Material.roundedScale: theme.radius
            ToolTip.visible: hovered
            ToolTip.text: backend.updateState === "ready"
                          ? qsTr("Lumen %1 is installed. Restart to use it.").arg(backend.updateVersion)
                          : qsTr("Lumen %1 is out. Open its download page.").arg(backend.updateVersion)
            onClicked: {
                if (backend.updateState === "ready")
                    backend.restartToUpdate()
                else
                    Qt.openUrlExternally(backend.updatePage)
            }
        }

        ToolButton {
            objectName: "profileButton"
            text: backend.profile + "  ▾"
            font.pixelSize: 13
            Layout.maximumWidth: 240
            Material.roundedScale: theme.radius
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Profile: a whole saved setup")
            onClicked: profileMenu.open()

            Menu {
                id: profileMenu
                objectName: "profileMenu"
                y: parent.height
                width: {
                    let widest = 0
                    for (let i = 0; i < count; ++i) {
                        const entry = itemAt(i)
                        if (entry)
                            widest = Math.max(widest, entry.implicitWidth)
                    }
                    return Math.max(200, widest + leftPadding + rightPadding)
                }
                Material.roundedScale: theme.radius

                Instantiator {
                    model: backend.profiles
                    delegate: MenuItem {
                        required property string modelData
                        objectName: "profile:" + modelData
                        text: modelData
                        checkable: true
                        checked: modelData === backend.profile
                        onTriggered: {
                            backend.switchProfile(modelData)
                            // A click toggles the box; the active profile decides it.
                            checked = Qt.binding(() => modelData === backend.profile)
                        }
                    }
                    onObjectAdded: (index, object) => profileMenu.insertItem(index, object)
                    onObjectRemoved: (index, object) => profileMenu.removeItem(object)
                }
                MenuSeparator {}
                MenuItem {
                    objectName: "newProfile"
                    text: qsTr("Save as a new profile…")
                    onTriggered: bar.profileRequested("new")
                }
                MenuItem {
                    text: qsTr("Rename “%1”…").arg(backend.profile)
                    onTriggered: bar.profileRequested("rename")
                }
                MenuItem {
                    text: qsTr("Delete “%1”…").arg(backend.profile)
                    enabled: backend.profiles.length > 1
                    onTriggered: bar.profileRequested("delete")
                }
            }
        }

        ToolButton {
            objectName: "undoButton"
            text: "↶"
            font.pixelSize: 20
            enabled: backend.canUndo
            Material.roundedScale: theme.radius
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Undo") + "  (Ctrl+Z)"
            onClicked: backend.undo()
        }
        ToolButton {
            objectName: "redoButton"
            text: "↷"
            font.pixelSize: 20
            enabled: backend.canRedo
            Material.roundedScale: theme.radius
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Redo") + "  (Ctrl+Shift+Z)"
            onClicked: backend.redo()
        }

        Rectangle {
            Layout.preferredWidth: 1
            Layout.preferredHeight: 28
            color: theme.colors.selection || theme.foreground
        }

        Label {
            text: "☀"
            font.pixelSize: 16
            color: Qt.alpha(theme.foreground, 0.62)
        }
        Slider {
            id: brightness
            objectName: "brightness"
            Layout.preferredWidth: 150
            from: 0
            to: 100
            stepSize: 1
            value: backend.brightness
            enabled: backend.lightsOn
            onMoved: backend.brightness = value
        }
        Label {
            Layout.preferredWidth: 44
            text: qsTr("%1%").arg(backend.brightness.toLocaleString(Qt.locale(), 'f', 0))
            color: Qt.alpha(theme.foreground, 0.62)
            font.features: { "tnum": 1 }
        }

        Switch {
            objectName: "lightsSwitch"
            text: backend.lightsOn ? qsTr("On") : qsTr("Off")
            checked: backend.lightsOn
            onToggled: backend.lightsOn = checked
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Turn the lights on or off") + "  (Space)"
        }

        ToolButton {
            objectName: "menuButton"
            text: "⋮"
            font.pixelSize: 20
            Material.roundedScale: theme.radius
            onClicked: menu.open()

            Menu {
                id: menu
                objectName: "overflowMenu"
                y: parent.height
                // As wide as its widest item, so no item is cut short in any
                // language, and opening leftward from the button, which sits
                // at the window's right edge.
                width: {
                    let widest = 0
                    for (let i = 0; i < count; ++i) {
                        const entry = itemAt(i)
                        if (entry)
                            widest = Math.max(widest, entry.implicitWidth)
                    }
                    return Math.max(200, widest + leftPadding + rightPadding)
                }
                x: parent.width - width
                Material.roundedScale: theme.radius

                MenuItem {
                    text: qsTr("Arrange automatically")
                    enabled: backend.placedCount > 0
                    onTriggered: backend.arrange()
                }
                MenuItem {
                    objectName: "autoUpdateItem"
                    text: backend.updateInstalls ? qsTr("Update automatically") : qsTr("Check for updates")
                    checkable: true
                    checked: backend.autoUpdate
                    // Only the AppImage updates itself; the Windows installer's
                    // Lumen only checks.
                    visible: backend.canUpdate
                    height: visible ? implicitHeight : 0
                    onTriggered: backend.autoUpdate = checked
                }
                MenuItem {
                    text: qsTr("Start with the desktop")
                    checkable: true
                    checked: backend.startAtLogin
                    enabled: !backend.demo
                    onTriggered: backend.startAtLogin = checked
                }
                MenuSeparator {}
                MenuItem {
                    text: qsTr("Keyboard shortcuts")
                    onTriggered: bar.helpRequested()
                }
                MenuItem {
                    text: qsTr("Close the window")
                    onTriggered: bar.Window.window.close()
                }
                MenuItem {
                    text: qsTr("Quit Lumen")
                    onTriggered: backend.quit()
                }
            }
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: theme.colors.selection || theme.foreground
    }
}
