import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Muistio

// Right-hand panel: backlinks, outgoing links, unlinked mentions
Item {
    id: panel
    property string notePath: ""
    property var backlinks: []
    property var outgoing: []
    property var mentions: []
    property bool mentionsOpen: false
    property bool embedded: false

    signal openNote(string path)
    signal followLink(string link)
    signal close()

    function refresh() {
        if (notePath === "" || !visible) {
            backlinks = []; outgoing = []; mentions = []
            return
        }
        backlinks = NoteStore.backlinks(notePath)
        outgoing = NoteStore.outgoingLinks(notePath)
        mentions = NoteStore.unlinkedMentions(notePath)
    }

    onNotePathChanged: refreshTimer.restart()
    onVisibleChanged: if (visible) refreshTimer.restart()
    Timer { id: refreshTimer; interval: 60; onTriggered: panel.refresh() }
    Connections {
        target: NoteStore
        function onIndexChanged() { refreshTimer.restart() }
    }

    // ------------------------------------------------------------ pieces
    component SectionHeader: RowLayout {
        property string title
        property int count
        property string icon
        property bool collapsible: false
        property bool open: true
        signal toggled()
        width: parent ? parent.width : 0
        height: 36
        spacing: 8
        Icon { name: icon; size: 16; color: Theme.purple }
        Text {
            text: title
            color: Theme.fg
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }
        Rectangle {
            Layout.preferredHeight: 20
            Layout.preferredWidth: Math.max(20, countText.implicitWidth + 12)
            radius: 10
            color: Theme.surfaceHi2
            Text { id: countText; anchors.centerIn: parent; text: count; color: Theme.fgDim; font.pixelSize: 11 }
        }
        Item { Layout.fillWidth: true }
        Icon {
            visible: collapsible
            name: "chevron"
            size: 16
            color: Theme.muted
            rotation: open ? 90 : 0
            Behavior on rotation { NumberAnimation { duration: 180 } }
        }
        TapHandler { enabled: collapsible; onTapped: toggled() }
    }

    component NoteCard: Rectangle {
        id: card
        property var entry
        width: parent ? parent.width : 0
        height: col.implicitHeight + 24
        radius: tap.pressed ? 12 : Theme.radiusL + 4
        color: hov.hovered ? Theme.surfaceHi : Theme.surface
        Behavior on radius { NumberAnimation { duration: 220; easing.type: Easing.OutBack } }
        Behavior on color { ColorAnimation { duration: 120 } }
        Column {
            id: col
            x: 14
            y: 12
            width: parent.width - 28
            spacing: 4
            Row {
                spacing: 8
                width: parent.width
                Text {
                    text: card.entry.name
                    color: Theme.blue
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    width: Math.min(implicitWidth, parent.width - folderText.width - 8)
                }
                Text {
                    id: folderText
                    anchors.baseline: parent.children[0].baseline
                    text: card.entry.folder
                    color: Theme.muted
                    font.pixelSize: 11
                    elide: Text.ElideLeft
                    width: Math.min(implicitWidth, parent.width * 0.45)
                }
            }
            Repeater {
                model: card.entry.snippets
                Text {
                    required property string modelData
                    width: col.width
                    text: modelData
                    color: Theme.fgDim
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    lineHeight: 1.2
                }
            }
        }
        HoverHandler { id: hov; cursorShape: Qt.PointingHandCursor }
        TapHandler { id: tap; onTapped: panel.openNote(card.entry.path) }
    }

    // ------------------------------------------------------------ layout
    RowLayout {
        id: header
        visible: !panel.embedded
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 12
        anchors.leftMargin: 18
        height: 40
        Text {
            Layout.fillWidth: true
            text: qsTr("Links")
            color: Theme.fg
            font.pixelSize: 16
            font.weight: Font.DemiBold
        }
        IconButton { icon: "close"; size: 36; iconSize: 18; tooltip: qsTr("Close") + Keymap.hints.links; onClicked: panel.close() }
    }

    Flickable {
        id: linksFlick
        WheelScroll { view: linksFlick; parent: linksFlick }
        anchors.top: panel.embedded ? parent.top : header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 12
        anchors.topMargin: 4
        contentHeight: content.implicitHeight + 16
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ThinScrollBar {}

        Column {
            id: content
            width: parent.width - 6
            spacing: 8

            Text {
                visible: panel.notePath === ""
                width: parent.width
                text: qsTr("Open a note to see what links to it.")
                color: Theme.muted
                font.pixelSize: 13
                wrapMode: Text.Wrap
            }

            // backlinks
            SectionHeader {
                visible: panel.notePath !== ""
                title: qsTr("Backlinks")
                icon: "backlink"
                count: panel.backlinks.length
            }
            Text {
                visible: panel.notePath !== "" && panel.backlinks.length === 0
                width: parent.width
                leftPadding: 4
                text: qsTr("No notes link here yet.")
                color: Theme.muted
                font.pixelSize: 12
            }
            Repeater {
                model: panel.backlinks
                NoteCard { required property var modelData; entry: modelData }
            }

            Item { width: 1; height: 6 }

            // outgoing
            SectionHeader {
                visible: panel.notePath !== ""
                title: qsTr("Outgoing links")
                icon: "arrowOut"
                count: panel.outgoing.length
            }
            Text {
                visible: panel.notePath !== "" && panel.outgoing.length === 0
                width: parent.width
                leftPadding: 4
                text: qsTr("This note doesn't link anywhere.")
                color: Theme.muted
                font.pixelSize: 12
            }
            Flow {
                width: parent.width
                spacing: 6
                Repeater {
                    model: panel.outgoing
                    Rectangle {
                        id: chip
                        required property var modelData
                        readonly property bool resolved: modelData.path !== ""
                        height: 32
                        width: Math.min(chipRow.implicitWidth + 24, parent.width)
                        radius: chipTap.pressed ? 10 : 16
                        color: chipHov.hovered ? Theme.surfaceHi2 : Theme.surface
                        border.width: resolved ? 0 : 1
                        border.color: Theme.outline
                        Behavior on radius { NumberAnimation { duration: 200; easing.type: Easing.OutBack } }
                        Row {
                            id: chipRow
                            anchors.centerIn: parent
                            spacing: 6
                            Icon {
                                anchors.verticalCenter: parent.verticalCenter
                                name: chip.resolved ? "note" : "noteAdd"
                                size: 15
                                color: chip.resolved ? Theme.purple : Theme.muted
                            }
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: chip.modelData.name
                                color: chip.resolved ? Theme.fg : Theme.muted
                                font.pixelSize: 12
                                font.italic: !chip.resolved
                                elide: Text.ElideRight
                                width: Math.min(implicitWidth, panel.width - 90)
                            }
                        }
                        HoverHandler {
                            id: chipHov
                            cursorShape: Qt.PointingHandCursor
                            onHoveredChanged: {
                                if (!hovered) { LinkHover.leave(); return }
                                if (!chip.resolved || LinkHover.covered(chip, point.position)) return
                                const t = chip.modelData.target
                                LinkHover.track(chip, Qt.rect(0, 0, 1, chip.height), chip.modelData.wiki ? "wiki:" + encodeURIComponent(t) : t, panel.notePath, point.modifiers)
                            }
                        }
                        TapHandler {
                            id: chipTap
                            onTapped: {
                                LinkHover.dismiss()
                                if (chip.resolved) panel.openNote(chip.modelData.path)
                                else if (chip.modelData.wiki) panel.followLink("wiki:" + encodeURIComponent(chip.modelData.target))
                                else panel.followLink(chip.modelData.target)
                            }
                        }
                        Tip {
                            visible: chipHov.hovered && (!chip.resolved || Prefs.linkPreview !== "hover")
                            text: chip.resolved ? (chip.modelData.folder !== "" ? chip.modelData.folder + "/" + chip.modelData.name : chip.modelData.name)
                                                : qsTr("Not created yet — click to create")
                        }
                    }
                }
            }

            Item { width: 1; height: 6 }

            // unlinked mentions (computed on demand)
            SectionHeader {
                visible: panel.notePath !== ""
                title: qsTr("Unlinked mentions")
                icon: "mention"
                count: panel.mentions.length
                collapsible: true
                open: panel.mentionsOpen
                onToggled: panel.mentionsOpen = !panel.mentionsOpen
            }
            Text {
                visible: panel.notePath !== "" && panel.mentionsOpen && panel.mentions.length === 0
                width: parent.width
                leftPadding: 4
                text: qsTr("No other notes mention “%1”.").arg(NoteStore.baseName(panel.notePath))
                color: Theme.muted
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
            Repeater {
                model: panel.mentionsOpen ? panel.mentions : []
                NoteCard { required property var modelData; entry: modelData }
            }
        }
    }
}
