import QtQuick
import QtQuick.Layouts

// The right side: the playing effect's settings, or the selected device's
// when one is picked on the canvas.
Rectangle {
    id: inspector
    color: theme.colors.dark_background || theme.background

    StackLayout {
        anchors.fill: parent
        currentIndex: backend.selected !== "" ? 1 : 0

        EffectSettings { objectName: "effectSettings" }
        PieceSettings { objectName: "pieceSettings" }
    }
}
