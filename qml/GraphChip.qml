import QtQuick

// Pill button for the graph's controls: squircle at rest, rounder and filled when on
Rectangle {
    id: chip
    property string icon
    property string text
    property string tooltip
    property bool on: false
    signal clicked()

    height: 32
    width: row.implicitWidth + (text === "" ? 16 : 24)
    radius: on ? 16 : (mouse.pressed ? 6 : 10)
    color: on ? Theme.selection : (mouse.containsMouse ? Theme.surfaceHi2 : Theme.surface)
    Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
    Behavior on color { ColorAnimation { duration: Theme.fast } }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 6
        Icon { anchors.verticalCenter: parent.verticalCenter; visible: chip.icon !== ""; name: chip.icon; size: 16; color: chip.on ? Theme.blue : Theme.fgDim }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            visible: chip.text !== ""
            text: chip.text
            color: chip.on ? Theme.fg : Theme.fgDim
            font.pixelSize: 12
        }
    }
    MouseArea { id: mouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: chip.clicked() }
    Tip { visible: chip.tooltip !== "" && mouse.containsMouse && !mouse.pressed; text: chip.tooltip }
}
