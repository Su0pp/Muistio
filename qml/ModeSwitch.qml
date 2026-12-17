import QtQuick

// M3 Expressive connected button group: the selected segment morphs into a pill
Row {
    id: root
    property string current: "edit"
    property var options: [
        { key: "edit", icon: "code", tip: qsTr("Source mode") },
        { key: "live", icon: "pencil", tip: qsTr("Live preview (Ctrl+E)") },
        { key: "split", icon: "split", tip: qsTr("Split (Ctrl+Shift+E)") },
        { key: "read", icon: "book", tip: qsTr("Read (Ctrl+E)") }
    ]
    signal picked(string key)
    spacing: 2

    Repeater {
        model: root.options
        delegate: Item {
            id: seg
            required property var modelData
            required property int index
            readonly property bool active: root.current === modelData.key
            width: active ? 52 : 40
            height: 36
            Behavior on width { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }

            Rectangle {
                anchors.fill: parent
                // outer ends stay rounder, inner joins squarer; selected = full pill
                radius: seg.active ? height / 2 : (mouse.pressed ? 6 : 10)
                color: seg.active ? Theme.blue
                     : mouse.containsMouse ? Theme.surfaceHi2 : Theme.surface
                Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                Behavior on color { ColorAnimation { duration: Theme.fast } }
            }
            Icon {
                anchors.centerIn: parent
                name: seg.modelData.icon
                size: 18
                color: seg.active ? Theme.onAccent : Theme.fgDim
                strokeWidth: seg.active ? 2.1 : 1.8
            }
            MouseArea {
                id: mouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.picked(seg.modelData.key)
            }
            Tip {
                visible: mouse.containsMouse && !mouse.pressed
                text: seg.modelData.tip
            }
        }
    }
}
