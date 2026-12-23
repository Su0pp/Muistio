import QtQuick
import QtQuick.Controls
import Muistio

// Headings of the open note; click to jump
Item {
    id: panel
    property var headings: []
    property int activeIndex: -1
    signal jump(int index)

    readonly property int minLevel: {
        let m = 6
        for (const h of headings) m = Math.min(m, h.level)
        return m
    }

    Text {
        visible: panel.headings.length === 0
        x: 6
        y: 8
        width: parent.width - 12
        text: qsTr("No headings in this note. Start a line with # to add one.")
        color: Theme.muted
        font.pixelSize: 12
        wrapMode: Text.Wrap
    }

    ListView {
        id: list
        WheelScroll { view: list; parent: list }
        anchors.fill: parent
        clip: true
        spacing: 2
        model: panel.headings
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ThinScrollBar {}
        currentIndex: panel.activeIndex
        onCurrentIndexChanged: if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain)

        delegate: Item {
            id: row
            required property var modelData
            required property int index
            readonly property bool active: index === panel.activeIndex
            readonly property int depth: Math.max(0, modelData.level - panel.minLevel)
            width: ListView.view.width - 6
            height: 34

            // depth guides
            Repeater {
                model: row.depth
                Rectangle {
                    required property int index
                    x: 18 + index * 16
                    width: 1
                    height: row.height + 2
                    color: Theme.outline
                }
            }

            Rectangle {
                x: 8 + row.depth * 16
                width: parent.width - x
                height: parent.height
                radius: tap.pressed ? 10 : height / 2
                color: row.active ? Theme.selection : hov.hovered ? Theme.surface : "transparent"
                Behavior on radius { NumberAnimation { duration: 200; easing.type: Easing.OutBack } }
                Behavior on color { ColorAnimation { duration: 120 } }

                Rectangle {
                    visible: row.active
                    x: 8
                    anchors.verticalCenter: parent.verticalCenter
                    width: 4; height: 14; radius: 2
                    color: Theme.blue
                }
                Text {
                    x: 20
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 30 - (prog.visible ? prog.width + 8 : 0)
                    text: row.modelData.text
                    elide: Text.ElideRight
                    color: row.active ? Theme.fg : (row.depth === 0 ? Theme.fgDim : Theme.muted)
                    font.pixelSize: row.depth === 0 ? 14 : 13
                    font.weight: row.active || row.depth === 0 ? Font.Medium : Font.Normal
                }
                ProgressBadge {
                    id: prog
                    visible: Prefs.showProgress && total > 0
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    fontSize: 11
                    done: row.modelData.done || 0
                    total: row.modelData.total || 0
                }
                HoverHandler { id: hov; cursorShape: Qt.PointingHandCursor }
                TapHandler { id: tap; onTapped: panel.jump(row.index) }
            }
        }
    }
}
