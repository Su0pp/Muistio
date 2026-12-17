import QtQuick

// Small toggle for a search option (match case, whole words, regex).
// Squircle at rest, filled and rounder when on.
Item {
    id: chip
    property string label
    property string tooltip
    property bool checked: false
    property bool underline: false
    property bool mono: false
    signal toggled()

    implicitWidth: 30
    implicitHeight: 28

    Rectangle {
        anchors.fill: parent
        radius: chip.checked ? height / 2 : (mouse.pressed ? 6 : 9)
        color: chip.checked ? Theme.selectionStrong
             : mouse.containsMouse ? Theme.surfaceHi2 : "transparent"
        border.width: chip.checked ? 0 : 1
        border.color: Theme.outline
        Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
        Behavior on color { ColorAnimation { duration: Theme.fast } }
    }
    Text {
        anchors.centerIn: parent
        text: chip.label
        color: chip.checked ? Theme.fg : Theme.fgDim
        font.pixelSize: 12
        font.weight: Font.DemiBold
        font.underline: chip.underline
        font.family: chip.mono ? "monospace" : ""
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: chip.toggled()
    }
    Tip {
        visible: chip.tooltip !== "" && mouse.containsMouse && !mouse.pressed
        text: chip.tooltip
    }
}
