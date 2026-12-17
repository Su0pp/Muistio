import QtQuick

// Filled / tonal button; pill at rest, squarer when pressed
Item {
    id: root
    property string text
    property string icon
    property bool tonal: false
    property bool danger: false
    property string tooltip
    signal clicked()

    readonly property color baseColor: danger ? Theme.red : tonal ? Theme.surfaceHi2 : Theme.blue
    readonly property color contentColor: tonal ? Theme.fg : Theme.onAccent

    implicitHeight: 44
    implicitWidth: text === "" ? implicitHeight : row.implicitWidth + 40

    Rectangle {
        anchors.fill: parent
        radius: mouse.pressed ? Theme.radiusPressed + 2 : height / 2
        color: mouse.pressed ? Qt.darker(root.baseColor, 1.12)
             : mouse.containsMouse ? Qt.lighter(root.baseColor, root.tonal ? 1.25 : 1.08)
             : root.baseColor
        Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
        Behavior on color { ColorAnimation { duration: Theme.fast } }
    }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 8
        Icon {
            visible: root.icon !== ""
            anchors.verticalCenter: parent.verticalCenter
            name: root.icon
            color: root.contentColor
            size: 20
            strokeWidth: 2.1
        }
        Text {
            visible: root.text !== ""
            anchors.verticalCenter: parent.verticalCenter
            text: root.text
            color: root.contentColor
            font.pixelSize: 14
            font.weight: Font.DemiBold
        }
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
