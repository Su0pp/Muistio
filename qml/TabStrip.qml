import QtQuick
import QtQuick.Controls
import Muistio

// Open notes as tabs; "graph:" and "tasks:" are the graph and tasks views
Item {
    id: strip
    property var tabs: []
    property int current: -1
    signal activate(int index)
    signal closeTab(int index)
    signal newTab()

    implicitHeight: 40

    function title(t) { return t === "graph:" ? qsTr("Graph") : t === "tasks:" ? qsTr("Tasks") : NoteStore.baseName(t) }

    ListView {
        id: list
        anchors.left: parent.left
        anchors.right: addButton.left
        anchors.rightMargin: 4
        anchors.verticalCenter: parent.verticalCenter
        height: 36
        orientation: ListView.Horizontal
        spacing: 4
        clip: true
        model: strip.tabs
        currentIndex: strip.current
        boundsBehavior: Flickable.StopAtBounds
        onCurrentIndexChanged: if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain)
        highlightFollowsCurrentItem: false

        delegate: Item {
            id: tab
            required property string modelData
            required property int index
            readonly property bool active: index === strip.current
            readonly property bool isGraph: modelData === "graph:"
            readonly property bool isTasks: modelData === "tasks:"
            // natural width, shrinking evenly when space is tight
            readonly property real fair: (ListView.view.width - (ListView.view.count - 1) * 4) / Math.max(1, ListView.view.count)
            readonly property bool showClose: active || tm.containsMouse
            width: Math.max(72, Math.min(200, row.implicitWidth + 44, fair))
            height: 36

            Rectangle {
                anchors.fill: parent
                radius: active ? height / 2 : (tm.pressed ? 8 : 12)
                color: active ? Theme.selection : tm.containsMouse ? Theme.surface : "transparent"
                Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                Behavior on color { ColorAnimation { duration: Theme.fast } }
            }
            MouseArea {
                id: tm
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                onClicked: (m) => {
                    if (m.button === Qt.MiddleButton) strip.closeTab(tab.index)
                    else strip.activate(tab.index)
                }
            }
            Row {
                id: row
                x: 14
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8
                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    name: tab.isGraph ? "graph" : tab.isTasks ? "task" : "note"
                    size: 15
                    color: tab.active ? Theme.blue : Theme.muted
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: strip.title(tab.modelData)
                    width: Math.min(implicitWidth, tab.width - (tab.showClose ? 66 : 42))
                    elide: Text.ElideRight
                    color: tab.active ? Theme.fg : Theme.fgDim
                    font.pixelSize: 13
                    font.weight: tab.active ? Font.Medium : Font.Normal
                }
            }
            IconButton {
                anchors.right: parent.right
                anchors.rightMargin: 4
                anchors.verticalCenter: parent.verticalCenter
                visible: tab.showClose
                size: 26
                iconSize: 14
                icon: "close"
                onClicked: strip.closeTab(tab.index)
            }
            Tip {
                visible: tm.containsMouse && !tab.isGraph && !tab.isTasks
                text: {
                    const f = NoteStore.relativeFolder(tab.modelData)
                    return f === "" ? strip.title(tab.modelData) : f + "/" + strip.title(tab.modelData)
                }
            }
        }
    }

    IconButton {
        id: addButton
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        size: 32
        iconSize: 16
        icon: "plus"
        tooltip: qsTr("New tab") + Keymap.hints.newTab
        onClicked: strip.newTab()
    }
}
