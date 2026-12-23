import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Muistio

// What was deleted from the notes folder, with a look at each and a way back.
// It's the desktop's own trash, so file managers show the same things.
Popup {
    id: td
    property var items: []
    property int index: 0
    readonly property var selected: items.length > 0 ? items[Math.min(index, items.length - 1)] : null
    property string text: ""
    property string status: ""

    signal restored(string path)

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(1000, parent.width - 48)
    height: Math.min(740, parent.height - 48)
    modal: true
    focus: true
    padding: 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    Overlay.modal: Rectangle { color: "#80000000" }
    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 140 }
            NumberAnimation { property: "scale"; from: 0.95; to: 1; duration: 280; easing.type: Easing.OutBack }
        }
    }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }
    background: Rectangle { color: Theme.surfaceHi; radius: Theme.radiusXL; border.color: Theme.outline; border.width: 1 }

    onAboutToShow: { status = ""; index = 0; reload() }
    onOpened: itemList.forceActiveFocus()

    function reload() {
        items = NoteStore.trashItems()
        select(Math.max(0, Math.min(index, items.length - 1)))
    }
    function select(i) {
        index = i
        text = selected ? NoteStore.trashText(selected.id) : ""
        preview.flick.contentY = 0
        itemList.positionViewAtIndex(i, ListView.Contain)
    }
    function place(item) { return item.folder === "" ? qsTr("Notes") : item.folder }
    function restore() {
        if (!selected) return
        const item = selected
        const p = NoteStore.restoreFromTrash(item.id)
        reload()
        if (p === "") { status = qsTr("Couldn't restore “%1”").arg(item.name); return }
        status = p === item.path ? qsTr("Restored “%1” to %2").arg(item.name).arg(place(item))
                                 : qsTr("Restored as “%1”: there's a newer “%2”").arg(NoteStore.baseName(p)).arg(item.name)
        restored(p)
    }
    function askDelete(all) {
        const list = all ? items : [selected]
        confirmDelete.ids = list.map(i => i.id)
        confirmDelete.title = all ? qsTr("Delete everything in the trash?") : qsTr("Delete “%1” forever?").arg(selected.name)
        confirmDelete.message = all
            ? (list.length === 1 ? qsTr("1 item from your notes folder") : qsTr("%1 items from your notes folder").arg(list.length))
              + qsTr(" will be deleted forever, with their history. Anything else in your system's trash stays.")
            : selected.kind === "folder" ? qsTr("The folder, everything in it and the notes' history will be gone. This can't be undone.")
            : selected.kind === "note" ? qsTr("The note and its history will be gone. This can't be undone.")
            : qsTr("This can't be undone.")
        confirmDelete.open()
    }

    ConfirmDialog {
        id: confirmDelete
        property var ids: []
        confirmText: qsTr("Delete forever")
        confirmIcon: "trash"
        danger: true
        onConfirmed: {
            const n = NoteStore.deleteFromTrash(ids)
            td.status = n === ids.length ? "" : qsTr("Some items couldn't be deleted")
            td.reload()
            itemList.forceActiveFocus()
        }
    }

    contentItem: ColumnLayout {
        spacing: 0

        // header
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 20
            Layout.bottomMargin: 12
            spacing: 12
            Icon { name: "trash"; size: 22; color: Theme.blue }
            Column {
                Layout.fillWidth: true
                Text { text: qsTr("Trash"); color: Theme.fg; font.pixelSize: 20; font.weight: Font.DemiBold }
                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: td.status !== "" ? td.status
                        : td.items.length === 1 ? qsTr("1 item deleted from your notes folder")
                        : qsTr("%1 items deleted from your notes folder").arg(td.items.length)
                    color: td.status !== "" ? Theme.green : Theme.muted
                    font.pixelSize: 13
                }
            }
            TextButton {
                visible: td.items.length > 0
                text: qsTr("Delete all")
                danger: true
                onClicked: td.askDelete(true)
            }
            IconButton { icon: "close"; size: 36; iconSize: 18; onClicked: td.close() }
        }

        // empty
        Column {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: td.items.length === 0
            spacing: 10
            Item { width: 1; height: 60 }
            Icon { anchors.horizontalCenter: parent.horizontalCenter; name: "trash"; size: 40; color: Theme.outline }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(420, parent.width - 40)
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: qsTr("Nothing here. Notes and folders you delete end up here, and you can put them back.")
                color: Theme.muted
                font.pixelSize: 14
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 12
            Layout.rightMargin: 20
            visible: td.items.length > 0
            spacing: 12

            ListView {
                id: itemList
                WheelScroll { view: itemList; parent: itemList }
                Layout.preferredWidth: 290
                Layout.fillHeight: true
                clip: true
                spacing: 2
                model: td.items
                currentIndex: td.index
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ThinScrollBar {}
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    required property int index
                    readonly property bool sel: index === td.index
                    width: ListView.view.width - 6
                    height: 56
                    radius: sel ? 24 : 14
                    color: sel ? Theme.selection : (rowHover.hovered ? Theme.surface : "transparent")
                    Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                    Icon {
                        x: 16
                        anchors.verticalCenter: parent.verticalCenter
                        name: row.modelData.kind === "folder" ? "folder" : row.modelData.kind === "note" ? "note" : "file"
                        size: 18
                        color: row.sel || row.modelData.kind === "folder" ? Theme.blue : Theme.muted
                    }
                    Column {
                        x: 46
                        width: parent.width - x - 16
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3
                        Text {
                            width: parent.width
                            text: row.modelData.name
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: Theme.fg
                            font.pixelSize: 14
                            font.weight: row.sel ? Font.DemiBold : Font.Medium
                        }
                        Text {
                            width: parent.width
                            text: td.place(row.modelData) + "  ·  " + When.ago(row.modelData.deleted)
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: Theme.muted
                            font.pixelSize: 12
                        }
                    }
                    HoverHandler { id: rowHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: { td.select(row.index); itemList.forceActiveFocus() } }
                }
                Keys.onUpPressed: td.select(Math.max(0, td.index - 1))
                Keys.onDownPressed: td.select(Math.min(td.items.length - 1, td.index + 1))
                Keys.onReturnPressed: td.restore()
                Keys.onDeletePressed: if (td.selected) td.askDelete(false)
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: Theme.radiusL
                color: Theme.bg
                clip: true

                Preview {
                    id: preview
                    anchors.fill: parent
                    anchors.topMargin: 12
                    anchors.bottomMargin: 8
                    interactive: false
                    visible: td.selected !== null && td.selected.kind === "note"
                    markdown: visible ? td.text : ""
                    notePath: td.selected ? td.selected.path : ""
                }

                Flickable {
                    id: folderFlick
                    WheelScroll { view: folderFlick; parent: folderFlick }
                    anchors.fill: parent
                    anchors.margins: 24
                    visible: td.selected !== null && td.selected.kind === "folder"
                    clip: true
                    contentHeight: folderText.height
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ThinScrollBar {}
                    Column {
                        id: folderText
                        width: folderFlick.width - 10
                        spacing: 12
                        Text {
                            text: !td.selected ? "" : td.selected.notes === 1 ? qsTr("1 note in this folder") : qsTr("%1 notes in this folder").arg(td.selected.notes)
                            color: Theme.fg
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                        }
                        Text {
                            width: parent.width
                            visible: text !== ""
                            text: folderFlick.visible ? td.text : ""
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            lineHeight: 1.5
                            color: Theme.fgDim
                            font.pixelSize: 14
                        }
                    }
                }

                Image {
                    anchors.fill: parent
                    anchors.margins: 24
                    visible: td.selected !== null && td.selected.kind === "image"
                    source: visible ? "file://" + encodeURI(td.selected.file).replace(/#/g, "%23").replace(/\?/g, "%3F") : ""
                    sourceSize: Qt.size(1400, 1400)
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                }
                Text {
                    anchors.centerIn: parent
                    visible: td.selected !== null && td.selected.kind === "file"
                    text: qsTr("No preview for this kind of file")
                    color: Theme.muted
                    font.pixelSize: 14
                }
            }
        }

        // actions
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 20
            Layout.topMargin: 14
            spacing: 8
            visible: td.items.length > 0
            TextButton {
                text: qsTr("Delete forever")
                danger: true
                onClicked: td.askDelete(false)
            }
            Item { Layout.fillWidth: true }
            FilledButton {
                text: qsTr("Restore")
                icon: "undo"
                tooltip: td.selected ? qsTr("Puts it back in %1").arg(td.place(td.selected)) : ""
                onClicked: td.restore()
            }
        }
    }
}
