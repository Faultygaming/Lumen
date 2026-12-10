import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Names a new profile, renames the active one, or asks before deleting it.
// Escape or Cancel leaves everything as it was.
Popup {
    id: dialog
    objectName: "profileDialog"

    // "new", "rename" or "delete".
    property string mode: "new"
    property bool rightToLeft: false
    readonly property bool naming: mode !== "delete"
    readonly property bool canAccept: !naming || (backend.profiles.length > 0 && backend.profileNameFree(field.text))

    function ask(which) {
        mode = which
        field.text = which === "rename" ? backend.profile : ""
        open()
        if (naming) {
            field.forceActiveFocus()
            field.selectAll()
        }
    }

    function accept() {
        if (!canAccept)
            return
        if (mode === "new")
            backend.saveProfileAs(field.text)
        else if (mode === "rename")
            backend.renameProfile(field.text)
        else
            backend.deleteProfile(backend.profile)
        close()
    }

    anchors.centerIn: Overlay.overlay
    modal: true
    focus: true
    padding: 24
    width: 380
    background: Rectangle {
        color: theme.background
        border.color: theme.colors.selection || theme.foreground
        radius: theme.radius
    }

    ColumnLayout {
        width: parent.width
        spacing: 12
        // A popup doesn't inherit the window's mirroring.
        LayoutMirroring.enabled: dialog.rightToLeft
        LayoutMirroring.childrenInherit: true

        Label {
            Layout.fillWidth: true
            text: dialog.mode === "new" ? qsTr("Save as a new profile")
                : dialog.mode === "rename" ? qsTr("Rename the profile")
                : qsTr("Delete the profile “%1”?").arg(backend.profile)
            font.pixelSize: 16
            font.bold: true
            wrapMode: Text.Wrap
        }
        Label {
            Layout.fillWidth: true
            text: dialog.mode === "new"
                  ? qsTr("The new profile starts as a copy of what you have now: the effect, the canvas and which devices are on. Changes then go into it.")
                  : dialog.mode === "delete"
                  ? qsTr("Its effect, canvas and device choices are removed. The other profiles stay as they are.")
                  : ""
            visible: text !== ""
            wrapMode: Text.Wrap
            font.pixelSize: 12
            color: Qt.alpha(theme.foreground, 0.62)
        }
        TextField {
            id: field
            objectName: "profileName"
            Layout.fillWidth: true
            visible: dialog.naming
            placeholderText: qsTr("Name")
            Material.roundedScale: theme.radius
            onAccepted: dialog.accept()
        }
        Label {
            Layout.fillWidth: true
            visible: dialog.naming && field.text.trim() !== "" && !dialog.canAccept
                     && field.text.trim() !== (dialog.mode === "rename" ? backend.profile : "")
            text: qsTr("There's already a profile with that name.")
            wrapMode: Text.Wrap
            font.pixelSize: 12
            color: theme.colors.red || theme.foreground
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 8
            Button {
                text: qsTr("Cancel")
                flat: true
                Material.roundedScale: theme.radius
                onClicked: dialog.close()
            }
            Button {
                objectName: "profileAccept"
                text: dialog.mode === "new" ? qsTr("Save")
                    : dialog.mode === "rename" ? qsTr("Rename")
                    : qsTr("Delete")
                highlighted: true
                enabled: dialog.canAccept
                Material.roundedScale: theme.radius
                onClicked: dialog.accept()
            }
        }
    }
}
