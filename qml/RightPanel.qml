import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Muistio

// Tabbed right panel: Links | Outline
Item {
    id: rp
    property string tab: "links"
    property string notePath
    property var headings: []
    property int activeHeading: -1

    signal openNote(string path)
    signal followLink(string link)
    signal jumpToHeading(int index)
    signal close()

    RowLayout {
        id: header
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 12
        height: 40
        spacing: 2

        Repeater {
            model: [ { key: "links", text: qsTr("Links"), icon: "backlink" },
                     { key: "outline", text: qsTr("Outline"), icon: "outline" },
                     { key: "graph", text: qsTr("Graph"), icon: "graph" } ]
            delegate: Item {
                id: seg
                required property var modelData
                required property int index
                readonly property bool active: rp.tab === modelData.key
                Layout.preferredHeight: 36
                Layout.preferredWidth: segRow.implicitWidth + (active ? 30 : 24)
                Behavior on Layout.preferredWidth { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                Rectangle {
                    anchors.fill: parent
                    radius: seg.active ? height / 2 : (segMouse.pressed ? 6 : 10)
                    color: seg.active ? Theme.blue : segMouse.containsMouse ? Theme.surfaceHi2 : Theme.surface
                    Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                    Behavior on color { ColorAnimation { duration: Theme.fast } }
                }
                Row {
                    id: segRow
                    anchors.centerIn: parent
                    spacing: 6
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: seg.modelData.icon
                        size: 16
                        color: seg.active ? Theme.onAccent : Theme.fgDim
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: seg.modelData.text
                        color: seg.active ? Theme.onAccent : Theme.fgDim
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                }
                MouseArea {
                    id: segMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: rp.tab = seg.modelData.key
                }
            }
        }
        Item { Layout.fillWidth: true }
        IconButton { icon: "close"; size: 36; iconSize: 18; tooltip: qsTr("Close"); onClicked: rp.close() }
    }

    LinksPanel {
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        visible: rp.tab === "links"
        embedded: true
        notePath: rp.notePath
        onOpenNote: (path) => rp.openNote(path)
        onFollowLink: (link) => rp.followLink(link)
    }

    GraphView {
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 8
        visible: rp.tab === "graph"
        local: true
        compact: true
        centerPath: rp.notePath
        onOpenNote: (path, newTab) => rp.openNote(path)
        onCreateNote: (name) => rp.followLink("wiki:" + encodeURIComponent(name))
    }

    OutlinePanel {
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 12
        anchors.topMargin: 8
        visible: rp.tab === "outline"
        headings: rp.headings
        activeIndex: rp.activeHeading
        onJump: (index) => rp.jumpToHeading(index)
    }
}
