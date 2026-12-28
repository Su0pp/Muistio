import QtQuick
import QtQuick.Controls

// Context menu: large rounded container, pill highlights.
// Use MAction items (iconName, danger).
Menu {
    id: menu
    padding: 6
    implicitWidth: 230

    background: Rectangle {
        implicitWidth: 230
        color: Theme.surfaceHi
        radius: 20
        border.color: Theme.outline
        border.width: 1
    }

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 140 }
            NumberAnimation { property: "scale"; from: 0.92; to: 1; duration: 220; easing.type: Easing.OutBack }
        }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 }
    }

    delegate: MenuItem {
        id: item
        readonly property bool hiddenItem: item.action && item.action.hidden === true
        visible: !hiddenItem
        implicitHeight: hiddenItem ? 0 : 40
        leftPadding: 12
        rightPadding: 16
        readonly property string iconKey: item.action && item.action.iconName !== undefined ? item.action.iconName : ""
        readonly property bool danger: item.action && item.action.danger === true

        contentItem: Row {
            spacing: 12
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: item.iconKey
                visible: item.iconKey !== ""
                color: item.danger ? Theme.red : item.action && item.action.iconColor ? Theme[item.action.iconColor] : Theme.fgDim
                size: 18
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: item.text
                color: !item.enabled ? Theme.muted : item.danger ? Theme.red : Theme.fg
                font.pixelSize: 14
            }
        }
        background: Rectangle {
            radius: item.pressed ? Theme.radiusPressed : 14
            color: item.highlighted ? Theme.surfaceHi2 : "transparent"
            Behavior on radius { NumberAnimation { duration: 200; easing.type: Easing.OutBack } }
        }
    }
}
