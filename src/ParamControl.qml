import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// One setting of an effect: a slider for a number or a direction, a swatch
// for a color.
ColumnLayout {
    id: control
    // {key, label, type: "number" | "angle" | "color", min, max}
    property var param: ({})
    property var value

    objectName: "param:" + (param.key || "")
    spacing: 2

    RowLayout {
        Layout.fillWidth: true

        Label {
            Layout.fillWidth: true
            text: control.param.label || ""
            elide: Text.ElideRight
        }
        Label {
            visible: control.param.type !== "color"
            readonly property string number: Number(control.value).toLocaleString(Qt.locale(), 'f', 0)
            text: control.param.type === "angle" ? qsTr("%1°").arg(number)
                  : control.param.unit === "ms" ? qsTr("%1 ms").arg(number)
                  : control.param.unit === "%" ? qsTr("%1%").arg(number)
                  : number
            color: Qt.alpha(theme.foreground, 0.62)
            font.features: { "tnum": 1 }
        }
    }

    Slider {
        Layout.fillWidth: true
        visible: control.param.type !== "color"
        from: control.param.min || 0
        to: control.param.max || 100
        stepSize: 1
        value: Number(control.value)
        onMoved: backend.setParam(control.param.key, value)
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 4
        visible: control.param.type === "color"
        spacing: 10

        Rectangle {
            objectName: "swatch:" + (control.param.key || "")
            Layout.preferredWidth: 44
            Layout.preferredHeight: 28
            radius: Math.min(4, theme.radius)
            color: control.param.type === "color" ? control.value : "transparent"
            border.color: theme.colors.selection || theme.foreground
            border.width: 1

            TapHandler {
                onTapped: picker.open()
            }
            HoverHandler {
                cursorShape: Qt.PointingHandCursor
            }

            ColorPopup {
                id: picker
                y: parent.height + 6
                color: control.param.type === "color" ? control.value : "white"
                onPicked: (picked) => backend.setParam(control.param.key, picked.toString())
            }
        }
        Label {
            Layout.fillWidth: true
            text: control.param.type === "color" ? String(control.value).toUpperCase() : ""
            font.family: "monospace"
            color: Qt.alpha(theme.foreground, 0.62)
        }
    }
}
