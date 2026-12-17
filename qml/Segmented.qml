import QtQuick
import Muistio

// Pill segments; the chosen one becomes a full pill (same look as Settings)
Row {
    id: choice
    property var options: []        // [{ value, label }]
    property var value
    signal picked(var v)
    spacing: 2
    Repeater {
        model: choice.options
        delegate: Rectangle {
            required property var modelData
            readonly property bool on: choice.value === modelData.value
            height: 34
            width: lbl.implicitWidth + 26
            radius: on ? 17 : (cm.pressed ? 6 : 10)
            color: on ? Theme.blue : cm.containsMouse ? Theme.surfaceHi2 : Theme.surface
            Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
            Behavior on color { ColorAnimation { duration: Theme.fast } }
            Text { id: lbl; anchors.centerIn: parent; text: modelData.label; color: parent.on ? Theme.onAccent : Theme.fgDim; font.pixelSize: 13; font.weight: parent.on ? Font.DemiBold : Font.Normal }
            MouseArea { id: cm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: choice.picked(modelData.value) }
        }
    }
}
