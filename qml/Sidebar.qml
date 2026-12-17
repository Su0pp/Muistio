import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Muistio

Item {
    id: side

    property string selectedPath: ""
    property string renamingPath: ""

    signal openNote(string path)
    signal requestNewNote(string where)
    signal requestNewFolder(string where)
    signal requestDelete(string path)

    function focusSearch() {
        search.forceActiveFocus()
        search.selectAll()
    }

    function commitRename(path, newName, oldName) {
        renamingPath = ""
        if (newName.trim() === "" || newName === oldName) return
        Qt.callLater(() => {
            const np = NoteStore.rename(path, newName)
            if (np !== "" && selectedPath === path)
                selectedPath = np
        })
    }

    function reveal(path) {
        NoteStore.expandTo(path)
        Qt.callLater(() => {
            const i = NoteStore.indexOf(path)
            if (i >= 0)
                list.positionViewAtIndex(i, ListView.Contain)
        })
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        anchors.rightMargin: 6
        spacing: 12

        // ---------------------------------------------------------- search
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 48
            radius: search.activeFocus ? Theme.radiusL : height / 2
            color: search.activeFocus ? Theme.surfaceHi : Theme.surface
            border.width: 1.5
            border.color: search.activeFocus ? Theme.blue : "transparent"
            Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
            Behavior on color { ColorAnimation { duration: Theme.fast } }

            Icon {
                x: 16
                anchors.verticalCenter: parent.verticalCenter
                name: "search"
                size: 18
                color: search.activeFocus ? Theme.blue : Theme.muted
            }

            TextField {
                id: search
                anchors.fill: parent
                leftPadding: 46
                rightPadding: 44
                placeholderText: qsTr("Search notes")
                placeholderTextColor: Theme.muted
                color: Theme.fg
                selectionColor: Theme.selectionStrong
                selectedTextColor: Theme.fg
                font.pixelSize: 14
                background: null
                onTextChanged: NoteStore.filter = text
                Keys.onEscapePressed: { text = ""; side.forceActiveFocus() }
                Keys.onDownPressed: list.forceActiveFocus()
                Keys.onReturnPressed: {
                    for (let i = 0; i < list.count; ++i) {
                        const item = list.itemAtIndex(i)
                        if (item && !item.isDir) { side.openNote(item.path); break }
                    }
                }
            }

            IconButton {
                visible: search.text !== ""
                anchors.right: parent.right
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                size: 36
                iconSize: 16
                icon: "close"
                onClicked: search.text = ""
            }
        }

        // ---------------------------------------------------------- actions
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            FilledButton {
                Layout.fillWidth: true
                text: qsTr("New note")
                icon: "plus"
                tooltip: qsTr("New note (Ctrl+N)")
                onClicked: side.requestNewNote(side.selectedPath)
            }
            FilledButton {
                tonal: true
                icon: "folderAdd"
                tooltip: qsTr("New folder (Ctrl+Shift+N)")
                onClicked: side.requestNewFolder(side.selectedPath)
            }
        }

        // ---------------------------------------------------------- tree
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: NoteStore
            spacing: 2
            boundsBehavior: Flickable.StopAtBounds
            keyNavigationEnabled: true
            ScrollBar.vertical: ThinScrollBar {}

            MouseArea {
                anchors.fill: parent
                z: -1
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onClicked: (mouse) => {
                    side.selectedPath = ""
                    if (mouse.button === Qt.RightButton)
                        rootMenu.popup()
                }
            }

            Text {
                anchors.centerIn: parent
                width: parent.width - 32
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                visible: list.count === 0
                text: NoteStore.filter !== "" ? qsTr("No notes match “%1”").arg(NoteStore.filter)
                                              : qsTr("No notes yet")
                color: Theme.muted
                font.pixelSize: 13
            }

            delegate: Item {
                id: row
                required property int index
                required property string name
                required property string path
                required property bool isDir
                required property int depth
                required property bool expanded
                required property bool hasChildren

                readonly property bool selected: side.selectedPath === path
                readonly property bool renaming: side.renamingPath === path

                width: ListView.view.width - 6
                height: 38

                function activate() {
                    side.selectedPath = path
                    if (isDir)
                        NoteStore.toggleExpanded(path)
                    else
                        side.openNote(path)
                }

                Rectangle {
                    anchors.fill: parent
                    radius: ma.pressed ? Theme.radiusPressed : height / 2
                    color: row.selected ? Theme.selection
                         : ma.containsMouse ? Theme.surface : "transparent"
                    Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                    Behavior on color { ColorAnimation { duration: Theme.fast } }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8 + row.depth * 18
                    anchors.rightMargin: 12
                    spacing: 6

                    Item {
                        Layout.preferredWidth: 16
                        Layout.preferredHeight: 16
                        Icon {
                            anchors.centerIn: parent
                            visible: row.isDir && row.hasChildren
                            name: "chevron"
                            size: 16
                            color: Theme.muted
                            rotation: row.expanded ? 90 : 0
                            Behavior on rotation { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
                        }
                    }

                    Icon {
                        name: row.isDir ? (row.expanded && row.hasChildren ? "folderOpen" : "folder") : "note"
                        size: 18
                        color: row.isDir ? Theme.blue : row.selected ? Theme.blue : Theme.muted
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: 4
                        visible: !row.renaming
                        text: row.name
                        elide: Text.ElideRight
                        color: row.selected ? Theme.fg : Theme.fgDim
                        font.pixelSize: 14
                        font.weight: row.selected ? Font.Medium : Font.Normal
                    }

                    TextField {
                        id: renameField
                        Layout.fillWidth: true
                        Layout.preferredHeight: 30
                        visible: row.renaming
                        color: Theme.fg
                        selectionColor: Theme.selectionStrong
                        selectedTextColor: Theme.fg
                        font.pixelSize: 14
                        leftPadding: 8
                        rightPadding: 8
                        topPadding: 0
                        bottomPadding: 0
                        verticalAlignment: TextInput.AlignVCenter
                        background: Rectangle {
                            radius: Theme.radiusM
                            color: Theme.bg
                            border.color: Theme.blue
                            border.width: 1.5
                        }
                        property bool done: false

                        function commit() {
                            if (done) return
                            done = true
                            side.commitRename(row.path, text, row.name)
                        }

                        onVisibleChanged: {
                            if (visible) {
                                done = false
                                text = row.name
                                forceActiveFocus()
                                selectAll()
                            }
                        }
                        onAccepted: commit()
                        onActiveFocusChanged: if (!activeFocus && visible) commit()
                        Keys.onEscapePressed: { done = true; side.renamingPath = "" }
                    }
                }

                MouseArea {
                    id: ma
                    anchors.fill: parent
                    enabled: !row.renaming
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: (mouse) => {
                        if (mouse.button === Qt.RightButton) {
                            side.selectedPath = row.path
                            const menu = row.isDir ? folderMenu : noteMenu
                            menu.targetPath = row.path
                            menu.popup()
                        } else {
                            row.activate()
                        }
                    }
                }

                Keys.onReturnPressed: activate()
                Keys.onSpacePressed: activate()
            }
        }

        // ---------------------------------------------------------- footer
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 28

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                text: NoteStore.noteCount === 1 ? qsTr("1 note") : qsTr("%1 notes").arg(NoteStore.noteCount)
                color: Theme.muted
                font.pixelSize: 12
            }
            Text {
                id: folderLink
                anchors.right: parent.right
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(implicitWidth, parent.width * 0.6)
                elide: Text.ElideLeft
                text: NoteStore.rootPath.replace(/^\/home\/[^/]+/, "~")
                color: folderMouse.containsMouse ? Theme.blue : Theme.muted
                font.pixelSize: 12
                MouseArea {
                    id: folderMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: NoteStore.showInFileManager("")
                }
            }
        }
    }

    // -------------------------------------------------------------- menus
    MMenu {
        id: noteMenu
        property string targetPath
        MAction { text: qsTr("Rename"); iconName: "pencil"; onTriggered: side.renamingPath = noteMenu.targetPath }
        MAction { text: qsTr("Show in file manager"); iconName: "external"; onTriggered: NoteStore.showInFileManager(noteMenu.targetPath) }
        MenuSeparator {
            contentItem: Rectangle { implicitHeight: 1; color: Theme.outline }
        }
        MAction { text: qsTr("Move to trash"); iconName: "trash"; danger: true; onTriggered: side.requestDelete(noteMenu.targetPath) }
    }

    MMenu {
        id: folderMenu
        property string targetPath
        MAction { text: qsTr("New note here"); iconName: "noteAdd"; onTriggered: side.requestNewNote(folderMenu.targetPath) }
        MAction { text: qsTr("New folder here"); iconName: "folderAdd"; onTriggered: side.requestNewFolder(folderMenu.targetPath) }
        MAction { text: qsTr("Rename"); iconName: "pencil"; onTriggered: side.renamingPath = folderMenu.targetPath }
        MAction { text: qsTr("Show in file manager"); iconName: "external"; onTriggered: NoteStore.showInFileManager(folderMenu.targetPath) }
        MenuSeparator {
            contentItem: Rectangle { implicitHeight: 1; color: Theme.outline }
        }
        MAction { text: qsTr("Move to trash"); iconName: "trash"; danger: true; onTriggered: side.requestDelete(folderMenu.targetPath) }
    }

    MMenu {
        id: rootMenu
        MAction { text: qsTr("New note"); iconName: "noteAdd"; onTriggered: side.requestNewNote("") }
        MAction { text: qsTr("New folder"); iconName: "folderAdd"; onTriggered: side.requestNewFolder("") }
        MAction { text: qsTr("Open notes folder"); iconName: "external"; onTriggered: NoteStore.showInFileManager("") }
    }
}
