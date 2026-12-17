import QtQuick

// Compact pill button with a text label, for secondary actions in bars.
Item {
    id: btn
    property string text
    property string tooltip
    property bool danger: false
    signal clicked()

    implicitWidth: label.implicitWidth + 24
    implicitHeight: 32
    opacity: enabled ? 1 : 0.4

    Rectangle {
        anchors.fill: parent
        radius: mouse.pressed ? Theme.radiusPressed : height / 2
        color: mouse.pressed ? Theme.outline : mouse.containsMouse ? Theme.surfaceHi2 : Theme.surface
        Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
        Behavior on color { ColorAnimation { duration: Theme.fast } }
    }
    Text {
        id: label
        anchors.centerIn: parent
        text: btn.text
        color: btn.danger ? Theme.red : Theme.fg
        font.pixelSize: 13
        font.weight: Font.Medium
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        enabled: btn.enabled
        cursorShape: Qt.PointingHandCursor
        onClicked: btn.clicked()
    }
    Tip {
        visible: btn.tooltip !== "" && mouse.containsMouse && !mouse.pressed
        text: btn.tooltip
    }
}
