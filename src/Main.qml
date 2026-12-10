import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1320
    height: 820
    minimumWidth: 1000
    minimumHeight: 640
    visible: true
    title: "Lumen"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    // The side pane shows the effects (0) or the devices (1).
    property int sideTab: 0
    readonly property bool hasSelection: backend.selected !== ""
    // Single-key shortcuts are off while a field (a hex color, an LED count)
    // has the keyboard.
    readonly property bool typing: activeFocusItem instanceof TextInput || activeFocusItem instanceof TextEdit
    readonly property bool keys: !typing && !help.opened && !profileDialog.opened

    // Previews only move while the window is in front.
    Binding {
        target: backend
        property: "previewing"
        value: win.visible && win.active
    }

    Shortcut { sequence: "?"; enabled: !win.typing; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; enabled: win.keys; onActivated: win.close() }
    Shortcut { sequence: "Shift+Q"; enabled: win.keys; onActivated: backend.quit() }
    Shortcut { sequence: "Space"; enabled: win.keys; onActivated: backend.toggleLights() }
    Shortcut { sequence: "E"; enabled: win.keys; onActivated: win.sideTab = 0 }
    Shortcut { sequence: "D"; enabled: win.keys; onActivated: win.sideTab = 1 }
    Shortcut { sequence: "]"; enabled: win.keys; onActivated: backend.stepEffect(1) }
    Shortcut { sequence: "P"; enabled: win.keys; onActivated: topBar.openProfiles() }
    Shortcut { sequence: "["; enabled: win.keys; onActivated: backend.stepEffect(-1) }
    Shortcut { sequences: ["+", "="]; enabled: win.keys; onActivated: backend.brightness = Math.min(100, backend.brightness + 10) }
    Shortcut { sequence: "-"; enabled: win.keys; onActivated: backend.brightness = Math.max(0, backend.brightness - 10) }
    Shortcut { sequence: "A"; enabled: win.keys; onActivated: backend.arrange() }
    Shortcut { sequence: "Tab"; enabled: win.keys; onActivated: backend.selectNext(1) }
    Shortcut { sequence: "Shift+Tab"; enabled: win.keys; onActivated: backend.selectNext(-1) }
    Shortcut { sequence: "Left"; enabled: win.keys && win.hasSelection; onActivated: backend.nudge(-1, 0) }
    Shortcut { sequence: "Right"; enabled: win.keys && win.hasSelection; onActivated: backend.nudge(1, 0) }
    Shortcut { sequence: "Up"; enabled: win.keys && win.hasSelection; onActivated: backend.nudge(0, -1) }
    Shortcut { sequence: "Down"; enabled: win.keys && win.hasSelection; onActivated: backend.nudge(0, 1) }
    Shortcut { sequence: "Shift+Left"; enabled: win.keys && win.hasSelection; onActivated: backend.nudge(-10, 0) }
    Shortcut { sequence: "Shift+Right"; enabled: win.keys && win.hasSelection; onActivated: backend.nudge(10, 0) }
    Shortcut { sequence: "Shift+Up"; enabled: win.keys && win.hasSelection; onActivated: backend.nudge(0, -10) }
    Shortcut { sequence: "Shift+Down"; enabled: win.keys && win.hasSelection; onActivated: backend.nudge(0, 10) }
    Shortcut { sequence: "R"; enabled: win.keys && win.hasSelection; onActivated: backend.rotateSelected(15) }
    Shortcut { sequence: "Shift+R"; enabled: win.keys && win.hasSelection; onActivated: backend.rotateSelected(-15) }
    Shortcut { sequence: "I"; enabled: win.keys && win.hasSelection; onActivated: backend.identify(backend.selected) }
    Shortcut { sequences: ["Delete", "Backspace"]; enabled: win.keys && win.hasSelection; onActivated: backend.setPlaced(backend.selected, false) }
    Shortcut { sequence: "Escape"; enabled: win.keys && win.hasSelection; onActivated: backend.clearSelection() }
    Shortcut { sequences: [StandardKey.Undo]; enabled: !win.typing; onActivated: backend.undo() }
    Shortcut { sequences: [StandardKey.Redo, "Ctrl+Shift+Z"]; enabled: !win.typing; onActivated: backend.redo() }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            TopBar {
                id: topBar
                Layout.fillWidth: true
                onHelpRequested: help.open()
                onProfileRequested: mode => profileDialog.ask(mode)
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                SidePane {
                    objectName: "sidePane"
                    Layout.preferredWidth: 300
                    Layout.fillHeight: true
                    tab: win.sideTab
                    ghost: dragGhost
                    onTabChosen: (index) => win.sideTab = index
                }

                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.fillHeight: true
                    color: theme.colors.selection || Qt.lighter(theme.background, 1.4)
                }

                LayoutCanvas {
                    objectName: "canvas"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                }

                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.fillHeight: true
                    color: theme.colors.selection || Qt.lighter(theme.background, 1.4)
                }

                Inspector {
                    Layout.preferredWidth: 310
                    Layout.fillHeight: true
                }
            }
        }
    }

    // Follows the pointer while a device is dragged from the list to the
    // canvas; out here so it draws over every pane.
    PieceGhost {
        id: dragGhost
        objectName: "ghost"
    }

    ProfileDialog {
        id: profileDialog
        rightToLeft: win.rightToLeft
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 28
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection || theme.foreground
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 8
            // A popup is not an Item and doesn't inherit the window's
            // mirroring, so its content opts in.
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                text: qsTr("Keyboard shortcuts")
                font.pixelSize: 18
                font.bold: true
                Layout.bottomMargin: 8
            }

            Repeater {
                model: [
                    { keys: "Space", action: qsTr("Turn the lights on or off") },
                    { keys: "[  ]", action: qsTr("Previous or next effect") },
                    { keys: "+  −", action: qsTr("Brighter or dimmer") },
                    { keys: "E  D", action: qsTr("Show the effects or the devices") },
                    { keys: "P", action: qsTr("Pick a profile") },
                    { keys: "Tab", action: qsTr("Select the next device on the canvas") },
                    { keys: "← → ↑ ↓", action: qsTr("Move the selected device (with Shift, further)") },
                    { keys: "R", action: qsTr("Turn the selected device (with Shift, the other way)") },
                    { keys: "I", action: qsTr("Flash the selected device's lights") },
                    { keys: "Delete", action: qsTr("Take the selected device off the canvas") },
                    { keys: "A", action: qsTr("Arrange everything on the canvas") },
                    { keys: "Esc", action: qsTr("Deselect") },
                    { keys: "Ctrl+Z", action: qsTr("Undo a layout change (Ctrl+Shift+Z redoes it)") },
                    { keys: "?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q", action: qsTr("Close the window; the lights keep running") },
                    { keys: "Shift+Q", action: qsTr("Quit Lumen and hand the lights back to the devices") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 96
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
}
