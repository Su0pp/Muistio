import QtQuick
import Muistio

// A task's due date: red once it's late, orange today, blue later, grey when done.
// The highlighter leaves room for its width in live preview (dueChipWidth).
Rectangle {
    id: chip
    property string label
    property string state_          // "overdue" | "today" | "later" | "done"
    property int fontSize: 12
    property bool clickable: true
    signal clicked()

    readonly property color tint: state_ === "overdue" ? Theme.red : state_ === "today" ? Theme.orange
                                : state_ === "done" ? Theme.muted : Theme.blue
    implicitWidth: row.implicitWidth + 16
    implicitHeight: Math.round(fontSize * 1.65)
    radius: mouse.pressed ? 6 : height / 2
    color: Qt.rgba(tint.r, tint.g, tint.b, mouse.containsMouse ? 0.3 : 0.15)
    Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
    Behavior on color { ColorAnimation { duration: Theme.fast } }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 5
        Icon { anchors.verticalCenter: parent.verticalCenter; name: "calendar"; size: chip.fontSize; strokeWidth: 2.2; color: chip.tint }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: chip.label
            color: chip.tint
            font.pixelSize: chip.fontSize
            font.weight: Font.Medium
        }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: chip.clickable
        hoverEnabled: true
        cursorShape: chip.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: chip.clicked()
    }
}
