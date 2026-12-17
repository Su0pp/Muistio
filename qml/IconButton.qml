import QtQuick
import QtQuick.Controls

// Round icon button that morphs to a squircle while pressed (M3 Expressive)
Item {
    id: root
    property string icon
    property string tooltip
    property color iconColor: Theme.fgDim
    property color hoverColor: Theme.surfaceHi2
    property color restColor: "transparent"
    property real size: 40
    property real iconSize: 20
    property bool checked: false
    signal clicked()

    implicitWidth: size
    implicitHeight: size

    Rectangle {
        anchors.fill: parent
        radius: mouse.pressed ? Theme.radiusPressed : height / 2
        color: mouse.pressed ? Theme.outline
             : (mouse.containsMouse || root.checked) ? root.hoverColor : root.restColor
        Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
        Behavior on color { ColorAnimation { duration: Theme.fast } }
    }

    Icon {
        anchors.centerIn: parent
        name: root.icon
        color: root.iconColor
        size: root.iconSize
        scale: mouse.pressed ? 0.88 : 1
        Behavior on scale { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }

    Tip {
        visible: root.tooltip !== "" && mouse.containsMouse && !mouse.pressed
        text: root.tooltip
    }
}
