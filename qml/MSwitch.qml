import QtQuick

// M3 switch (same as Kuva's): the handle grows and shows a check when on, squishes while pressed
Item {
    id: root
    property bool checked: false
    signal toggled()
    implicitWidth: 52
    implicitHeight: 32

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: root.checked ? Theme.blue : Theme.surfaceHi2
        border.color: root.checked ? Theme.blue : Theme.outline
        border.width: 2
        Behavior on color { ColorAnimation { duration: Theme.fast } }

        Rectangle {
            id: handle
            property real d: mouse.pressed ? 28 : root.checked ? 24 : 16
            width: d; height: d; radius: d / 2
            anchors.verticalCenter: parent.verticalCenter
            x: root.checked ? parent.width - d - (32 - d) / 2 : (32 - d) / 2
            color: root.checked ? Theme.onAccent : Theme.textMuted
            Behavior on x { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack } }
            Behavior on d { NumberAnimation { duration: Theme.medium; easing.type: Easing.OutBack } }
            Behavior on color { ColorAnimation { duration: Theme.fast } }
            Icon {
                anchors.centerIn: parent
                name: "check"
                size: 16
                strokeWidth: 2.4
                color: Theme.blue
                opacity: root.checked ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: Theme.fast } }
            }
        }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        anchors.margins: -6
        cursorShape: Qt.PointingHandCursor
        onClicked: root.toggled()
    }
}
