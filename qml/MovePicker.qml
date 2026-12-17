import QtQuick
import QtQuick.Controls
import Muistio

// "Move to…": pick the folder a note or folder goes into
Popup {
    id: mp
    property string path            // what's being moved
    property var items: []
    property int index: 0
    readonly property string query: field.text.trim().toLowerCase()
    readonly property string currentFolder: path.substring(0, path.lastIndexOf("/"))
    readonly property bool movingDir: path !== "" && NoteStore.isDir(path)

    signal chosen(string path, string folder)

    parent: Overlay.overlay
    x: Math.round((parent.width - width) / 2)
    y: Math.min(110, parent.height * 0.12)
    width: Math.min(560, parent.width - 48)
    modal: true
    focus: true
    padding: 10
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    Overlay.modal: Rectangle { color: "#80000000" }

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 140 }
            NumberAnimation { property: "scale"; from: 0.94; to: 1; duration: 280; easing.type: Easing.OutBack }
        }
    }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }
    background: Rectangle { color: Theme.surfaceHi; radius: Theme.radiusXL; border.color: Theme.outline; border.width: 1 }

    function label(folder) {
        return folder === NoteStore.rootPath ? qsTr("Notes") : NoteStore.relativeFolder(folder + "/x")
    }
    function refresh() {
        const all = NoteStore.allFolders().filter(f =>
            f !== currentFolder
            // a folder can't go into itself
            && !(movingDir && (f === path || f.startsWith(path + "/"))))
        items = query === "" ? all : all.filter(f => label(f).toLowerCase().indexOf(query) >= 0)
        index = 0
    }
    function accept() {
        if (items.length > 0) chosen(path, items[index])
        close()
    }

    function openFor(p) {
        path = p
        open()
    }
    onOpened: { field.text = ""; refresh(); field.forceActiveFocus() }

    contentItem: Column {
        spacing: 8

        Rectangle {
            width: parent.width
            height: 52
            radius: 26
            color: Theme.bg
            Icon { x: 18; anchors.verticalCenter: parent.verticalCenter; name: "folder"; color: Theme.blue; size: 20 }
            TextField {
                id: field
                anchors.fill: parent
                leftPadding: 50
                rightPadding: 16
                placeholderText: qsTr("Move “%1” to…").arg(mp.path.substring(mp.path.lastIndexOf("/") + 1).replace(/\.md$/i, ""))
                placeholderTextColor: Theme.muted
                color: Theme.fg
                selectionColor: Theme.selectionStrong
                selectedTextColor: Theme.fg
                font.pixelSize: 16
                background: null
                onTextChanged: mp.refresh()
                Keys.onUpPressed: mp.index = Math.max(0, mp.index - 1)
                Keys.onDownPressed: mp.index = Math.min(mp.items.length - 1, mp.index + 1)
                Keys.onReturnPressed: mp.accept()
                Keys.onEnterPressed: mp.accept()
                TextMenuArea {}
            }
        }

        ListView {
            id: list
            WheelScroll { view: list; parent: list }
            width: parent.width
            height: Math.min(contentHeight, 380)
            clip: true
            model: mp.items
            currentIndex: mp.index
            boundsBehavior: Flickable.StopAtBounds
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
            ScrollBar.vertical: ThinScrollBar {}
            delegate: Rectangle {
                required property var modelData
                required property int index
                width: ListView.view.width
                height: 44
                radius: index === mp.index ? 22 : 14
                color: index === mp.index ? Theme.selection : (hov.hovered ? Theme.surfaceHi2 : "transparent")
                Behavior on radius { NumberAnimation { duration: 220; easing.type: Easing.OutBack } }
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    x: 16
                    spacing: 12
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: modelData === NoteStore.rootPath ? "home" : "folder"
                        size: 18
                        color: index === mp.index ? Theme.blue : Theme.muted
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: mp.label(modelData)
                        color: Theme.fg
                        font.pixelSize: 15
                        font.weight: index === mp.index ? Font.Medium : Font.Normal
                    }
                }
                HoverHandler { id: hov }
                TapHandler { onTapped: { mp.index = index; mp.accept() } }
            }
        }

        Text {
            x: 14
            text: mp.items.length === 0 ? qsTr("No other folders") : qsTr("↵ to move  ·  Esc to close")
            color: Theme.muted
            font.pixelSize: 12
        }
    }
}
