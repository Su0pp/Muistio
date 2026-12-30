import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Muistio

Item {
    id: side

    property string selectedPath: ""
    property string renamingPath: ""
    property string view: "files"   // "files" | "tags" | "search"
    property var tags: []

    signal openNote(string path)
    signal requestFromTemplate(string where)
    signal requestNewNote(string where)
    signal requestNewFolder(string where)
    signal requestDelete(string path)
    signal requestCalendar(Item anchor)
    signal openNoteNewTab(string path)
    signal requestCheatsheet()
    signal requestSettings()
    signal requestTasks()
    signal requestTrash()
    signal openMatch(string path, int start, int length)
    signal requestMove(string path)

    // -------------------------------------------------------- drag to move
    property string dragPath: ""          // what's being dragged ("" when nothing)
    property bool dragIsDir: false
    property string dragName: ""
    property point dragPos: Qt.point(0, 0) // in sidebar coordinates
    property string dropTarget: ""        // folder it would go into
    readonly property bool dropValid: dragPath !== "" && dropTarget !== ""
        && dropTarget !== dragPath.substring(0, dragPath.lastIndexOf("/"))
        && !(dragIsDir && (dropTarget === dragPath || dropTarget.startsWith(dragPath + "/")))

    function parentOf(p) { return p.substring(0, p.lastIndexOf("/")) }
    function startDrag(p, dir, name) {
        dragPath = p
        dragIsDir = dir
        dragName = name
        dropTarget = ""
        list.forceActiveFocus() // for Escape
    }
    function updateDrag(sx, sy) {
        dragPos = Qt.point(sx, sy)
        const lp = list.mapFromItem(side, sx, sy)
        if (lp.x < 0 || lp.x > list.width || lp.y < -8 || lp.y > list.height + 8) { dropTarget = ""; return }
        const idx = list.indexAt(lp.x, lp.y + list.contentY)
        const it = idx >= 0 ? list.itemAtIndex(idx) : null
        const t = !it ? NoteStore.rootPath : (it.isDir ? it.path : parentOf(it.path))
        if (t !== dropTarget) {
            dropTarget = t
            // hovering a closed folder for a moment opens it
            expandTimer.folder = it && it.isDir && !it.expanded ? it.path : ""
            if (expandTimer.folder !== "") expandTimer.restart(); else expandTimer.stop()
        }
    }
    function endDrag(drop) {
        // clear first: moving rebuilds the list, which destroys the dragged row
        const p = dragPath, t = dropTarget, ok = drop && dropValid
        dragPath = ""
        dropTarget = ""
        expandTimer.stop()
        if (!ok) return
        const moved = NoteStore.move(p, t)
        if (moved !== "") selectedPath = moved
    }
    Timer {
        id: expandTimer
        property string folder: ""
        interval: 650
        onTriggered: if (folder !== "" && side.dragPath !== "" && side.dropTarget === folder) NoteStore.toggleExpanded(folder)
    }
    // scroll while dragging near the top or bottom of the list
    Timer {
        interval: 16
        repeat: true
        running: side.dragPath !== ""
        onTriggered: {
            const lp = list.mapFromItem(side, side.dragPos.x, side.dragPos.y)
            const edge = 36
            let dy = 0
            if (lp.y < edge) dy = -Math.min(14, (edge - lp.y) / 2)
            else if (lp.y > list.height - edge) dy = Math.min(14, (lp.y - list.height + edge) / 2)
            if (dy === 0) return
            const maxY = Math.max(0, list.contentHeight - list.height + list.originY)
            list.contentY = Math.max(list.originY, Math.min(maxY, list.contentY + dy))
            side.updateDrag(side.dragPos.x, side.dragPos.y)
        }
    }
    signal requestReplaceAll(string query, var options, string replacement, var paths, int matches, int notes)

    function showTag(tag) {
        view = "files"
        search.text = "tag:" + tag
    }
    function refreshTags() { if (view === "tags") tags = NoteStore.allTags() }
    onViewChanged: {
        refreshTags()
        // one field: it filters the file tree, or searches inside notes
        if (view === "search") {
            NoteStore.filter = ""
            searchPanel.query = search.text
        } else {
            NoteStore.filter = search.text
        }
    }
    function showFullSearch() {
        view = "search"
        focusSearch()
    }
    Connections {
        target: NoteStore
        function onIndexChanged() { side.refreshTags() }
    }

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
                placeholderText: side.view === "search" ? qsTr("Search in all notes") : qsTr("Search notes")
                persistentSelection: true
                placeholderTextColor: Theme.muted
                color: Theme.fg
                selectionColor: Theme.selectionStrong
                selectedTextColor: Theme.fg
                font.pixelSize: 14
                background: null
                onTextChanged: {
                    if (side.view === "search") searchPanel.query = text
                    else NoteStore.filter = text
                }
                Keys.onEscapePressed: { text = ""; side.forceActiveFocus() }
                Keys.onDownPressed: list.forceActiveFocus()
                Keys.onReturnPressed: {
                    if (side.view === "search") { searchPanel.openFirst(); return }
                    for (let i = 0; i < list.count; ++i) {
                        const item = list.itemAtIndex(i)
                        if (item && !item.isDir) { side.openNote(item.path); break }
                    }
                }
                TextMenuArea {}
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
                tooltip: qsTr("New note") + Keymap.hints.newNote
                onClicked: side.requestNewNote(side.selectedPath)
            }
            FilledButton {
                tonal: true
                icon: "folderAdd"
                tooltip: qsTr("New folder") + Keymap.hints.newFolder
                onClicked: side.requestNewFolder(side.selectedPath)
            }
            FilledButton {
                tonal: true
                icon: "task"
                tooltip: qsTr("All tasks") + Keymap.hints.tasks
                onClicked: side.requestTasks()
            }
            FilledButton {
                id: calButton
                tonal: true
                icon: "calendar"
                tooltip: qsTr("Daily notes")
                onClicked: side.requestCalendar(calButton)
            }
        }

        // Files | Tags
        Row {
            Layout.fillWidth: true
            spacing: 2
            Repeater {
                model: [ { key: "files", text: qsTr("Files"), icon: "files" },
                         { key: "tags", text: qsTr("Tags"), icon: "tag" },
                         { key: "search", text: qsTr("Search"), icon: "search" } ]
                delegate: Item {
                    id: seg
                    required property var modelData
                    readonly property bool active: side.view === modelData.key
                    width: (parent.width - 4) / 3
                    height: 34
                    Rectangle {
                        anchors.fill: parent
                        radius: seg.active ? height / 2 : (segMouse.pressed ? 6 : 10)
                        color: seg.active ? Theme.selection : segMouse.containsMouse ? Theme.surfaceHi : Theme.surface
                        Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                        Behavior on color { ColorAnimation { duration: Theme.fast } }
                    }
                    Row {
                        anchors.centerIn: parent
                        spacing: 6
                        Icon { anchors.verticalCenter: parent.verticalCenter; name: seg.modelData.icon; size: 15; color: seg.active ? Theme.blue : Theme.muted }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: seg.modelData.text
                            color: seg.active ? Theme.fg : Theme.fgDim
                            font.pixelSize: 13
                            font.weight: seg.active ? Font.DemiBold : Font.Normal
                        }
                    }
                    MouseArea {
                        id: segMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: side.view = seg.modelData.key
                    }
                }
            }
        }

        // pinned notes
        Column {
            Layout.fillWidth: true
            visible: side.view === "files" && NoteStore.filter === "" && NoteStore.pinned.length > 0
            spacing: 2
            Text {
                leftPadding: 12
                bottomPadding: 2
                text: qsTr("Pinned")
                color: Theme.muted
                font.pixelSize: 11
                font.weight: Font.DemiBold
            }
            Repeater {
                model: NoteStore.pinned
                delegate: Item {
                    id: pin
                    required property var modelData
                    readonly property bool selected: side.selectedPath === modelData.path
                    width: parent.width - 6
                    height: 34
                    Rectangle {
                        anchors.fill: parent
                        radius: pinMouse.pressed ? Theme.radiusPressed : height / 2
                        color: pin.selected ? Theme.selection : pinMouse.containsMouse ? Theme.surface : "transparent"
                        Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                    }
                    Row {
                        x: 12
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 10
                        Icon { anchors.verticalCenter: parent.verticalCenter; name: "pin"; size: 16; color: Theme.orange }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: pin.modelData.name
                            color: pin.selected ? Theme.fg : Theme.fgDim
                            font.pixelSize: 14
                            elide: Text.ElideRight
                            width: Math.min(implicitWidth, pin.width - 50)
                        }
                    }
                    MouseArea {
                        id: pinMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: (mouse) => {
                            if (mouse.button === Qt.RightButton) {
                                noteMenu.targetPath = pin.modelData.path
                                noteMenu.popup()
                            } else {
                                side.reveal(pin.modelData.path)
                                side.selectedPath = pin.modelData.path
                                side.openNote(pin.modelData.path)
                            }
                        }
                    }
                }
            }
            Rectangle { width: parent.width - 18; x: 12; height: 1; color: Theme.outline; opacity: 0.6 }
        }

        // full-text search
        SearchPanel {
            id: searchPanel
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: side.view === "search"
            active: visible
            onOpenMatch: (path, start, length) => side.openMatch(path, start, length)
            onOpenNote: (path) => side.openNote(path)
            onRequestReplaceAll: (q, o, r, paths, m, n) => side.requestReplaceAll(q, o, r, paths, m, n)
        }

        // tags view
        ListView {
            id: tagList
            WheelScroll { view: tagList; parent: tagList }
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: side.view === "tags"
            clip: true
            spacing: 2
            model: side.tags
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ThinScrollBar {}
            Text {
                anchors.centerIn: parent
                width: parent.width - 32
                visible: tagList.count === 0
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: qsTr("No tags yet. Add #tags to notes, or tags: in front matter.")
                color: Theme.muted
                font.pixelSize: 13
            }
            delegate: Item {
                id: tagRow
                required property var modelData
                readonly property bool active: NoteStore.filter.toLowerCase() === ("tag:" + modelData.tag).toLowerCase()
                width: ListView.view.width - 6
                height: 36
                Rectangle {
                    anchors.fill: parent
                    radius: tagMouse.pressed ? Theme.radiusPressed : height / 2
                    color: tagRow.active ? Theme.selection : tagMouse.containsMouse ? Theme.surface : "transparent"
                    Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                }
                Row {
                    x: 12 + tagRow.modelData.depth * 16
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8
                    Icon { anchors.verticalCenter: parent.verticalCenter; name: "tag"; size: 15; color: Theme.cyan }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: tagRow.modelData.name
                        color: tagRow.active ? Theme.fg : Theme.fgDim
                        font.pixelSize: 14
                    }
                }
                Rectangle {
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    height: 20
                    width: Math.max(22, countLabel.implicitWidth + 12)
                    radius: 10
                    color: Theme.surfaceHi2
                    Text { id: countLabel; anchors.centerIn: parent; text: tagRow.modelData.count; color: Theme.fgDim; font.pixelSize: 11 }
                }
                MouseArea {
                    id: tagMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: side.showTag(tagRow.modelData.tag)
                }
            }
        }

        // ---------------------------------------------------------- tree
        // what the list below is sorted by
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 22
            Layout.topMargin: -4
            Layout.bottomMargin: -6
            visible: side.view === "files"
            Text {
                x: 12
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Notes")
                color: Theme.muted
                font.pixelSize: 11
                font.weight: Font.DemiBold
            }
            Rectangle {
                id: sortButton
                readonly property var current: side.sortOrders.find(o => o.key === NoteStore.sortOrder) || side.sortOrders[0]
                anchors.right: parent.right
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                width: sortRow.implicitWidth + 16
                height: 24
                radius: sortMouse.pressed ? 6 : 12
                color: sortMouse.containsMouse || sortMenu.visible ? Theme.surface : "transparent"
                Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                Row {
                    id: sortRow
                    anchors.centerIn: parent
                    spacing: 5
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: sortButton.current.short
                        color: sortMouse.containsMouse ? Theme.fg : Theme.muted
                        font.pixelSize: 11
                        font.weight: Font.Medium
                    }
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: sortButton.current.up ? "arrowUp" : "arrowDown"
                        size: 13
                        strokeWidth: 2.6
                        color: sortMouse.containsMouse ? Theme.fg : Theme.muted
                    }
                }
                MouseArea {
                    id: sortMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: sortMenu.popup(sortButton, 0, sortButton.height + 4)
                }
                Tip { visible: sortMouse.containsMouse && !sortMenu.visible; text: qsTr("Sorted by: %1").arg(sortButton.current.text) }
            }
        }

        ListView {
            id: list
            // the list is rebuilt when notes change; stay where it was scrolled to
            property real keepY: 0
            Connections {
                target: NoteStore
                function onModelAboutToBeReset() { list.keepY = list.contentY - list.originY }
                function onModelReset() {
                    Qt.callLater(() => {
                        list.forceLayout()
                        const room = Math.max(0, list.contentHeight - list.height)
                        list.contentY = list.originY + Math.min(list.keepY, room)
                    })
                }
            }
            WheelScroll { view: list; parent: list }
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: side.view === "files"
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
                text: NoteStore.filter.startsWith("tag:") ? qsTr("No notes tagged #%1").arg(NoteStore.filter.substring(4))
                    : NoteStore.filter !== "" ? qsTr("No notes match “%1”").arg(NoteStore.filter)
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
                required property string snippet
                required property int tasksDone
                required property int tasksTotal

                readonly property bool selected: side.selectedPath === path
                readonly property bool renaming: side.renamingPath === path
                readonly property bool dropHere: isDir && side.dropValid && side.dropTarget === path

                width: ListView.view.width - 6
                height: snippet !== "" ? 56 : 38

                function activate() {
                    side.selectedPath = path
                    if (isDir)
                        NoteStore.toggleExpanded(path)
                    else
                        side.openNote(path)
                }

                Rectangle {
                    anchors.fill: parent
                    radius: ma.pressed && side.dragPath === "" ? Theme.radiusPressed : height / 2
                    color: row.dropHere ? Theme.selectionStrong
                         : row.selected ? Theme.selection
                         : ma.containsMouse && side.dragPath === "" ? Theme.surface : "transparent"
                    border.width: row.dropHere ? 1.5 : 0
                    border.color: Theme.blue
                    opacity: side.dragPath === row.path ? 0.45 : 1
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

                    Column {
                        Layout.fillWidth: true
                        Layout.leftMargin: 4
                        visible: !row.renaming
                        spacing: 2
                        Text {
                            width: parent.width
                            text: row.name
                            elide: Text.ElideRight
                            color: row.selected ? Theme.fg : Theme.fgDim
                            font.pixelSize: 14
                            font.weight: row.selected ? Font.Medium : Font.Normal
                        }
                        Text {
                            visible: row.snippet !== ""
                            width: parent.width
                            text: row.snippet
                            elide: Text.ElideRight
                            color: Theme.muted
                            font.pixelSize: 11
                        }
                    }

                    ProgressBadge {
                        visible: Prefs.showProgress && row.tasksTotal > 0 && !row.renaming
                        fontSize: 11
                        done: row.tasksDone
                        total: row.tasksTotal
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
                    preventStealing: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                    property point pressPos
                    onPressed: (mouse) => pressPos = Qt.point(mouse.x, mouse.y)
                    onPositionChanged: (mouse) => {
                        if (!(mouse.buttons & Qt.LeftButton) || NoteStore.filter !== "") return
                        const sp = mapToItem(side, mouse.x, mouse.y)
                        if (side.dragPath === "") {
                            if (Math.abs(mouse.x - pressPos.x) + Math.abs(mouse.y - pressPos.y) < 10) return
                            side.startDrag(row.path, row.isDir, row.name)
                        }
                        side.updateDrag(sp.x, sp.y)
                    }
                    onReleased: (mouse) => { if (side.dragPath !== "") side.endDrag(true) }
                    onCanceled: side.endDrag(false)
                    onClicked: (mouse) => {
                        if (side.dragPath !== "") return
                        if (!row.isDir && (mouse.button === Qt.MiddleButton
                                || (mouse.button === Qt.LeftButton && (mouse.modifiers & Qt.ControlModifier)))) {
                            side.selectedPath = row.path
                            side.openNoteNewTab(row.path)
                        } else if (mouse.button === Qt.RightButton) {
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
                Component.onDestruction: if (side.dragPath === path) side.endDrag(false)
            }
            Keys.onEscapePressed: (e) => { if (side.dragPath !== "") side.endDrag(false); else e.accepted = false }

            // where a drop lands when it isn't over a folder: say so
            Rectangle {
                visible: side.dropValid && side.dropTarget === NoteStore.rootPath
                anchors.fill: parent
                color: "transparent"
                radius: Theme.radiusL
                border.width: 1.5
                border.color: Theme.blue
                opacity: 0.6
            }
        }

        // ---------------------------------------------------------- footer
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 28

            IconButton {
                id: helpButton
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                size: 28
                iconSize: 17
                icon: "help"
                tooltip: qsTr("Formatting cheatsheet") + Keymap.hints.help
                onClicked: side.requestCheatsheet()
            }
            IconButton {
                id: gearButton
                anchors.left: helpButton.right
                anchors.verticalCenter: parent.verticalCenter
                size: 28
                iconSize: 17
                icon: "gear"
                tooltip: qsTr("Settings") + Keymap.hints.settings
                onClicked: side.requestSettings()
            }
            IconButton {
                id: trashButton
                anchors.left: gearButton.right
                anchors.verticalCenter: parent.verticalCenter
                size: 28
                iconSize: 17
                icon: "trash"
                tooltip: qsTr("Trash")
                onClicked: side.requestTrash()
            }
            Text {
                id: countText
                anchors.left: trashButton.right
                anchors.leftMargin: 6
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
                width: Math.min(implicitWidth, parent.width - countText.x - countText.width - 20)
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
    readonly property var sortOrders: [
        { key: "name", short: qsTr("Name"), up: true, text: qsTr("Name, A to Z") },
        { key: "nameReversed", short: qsTr("Name"), up: false, text: qsTr("Name, Z to A") },
        { key: "edited", short: qsTr("Edited"), up: false, text: qsTr("Last edited, newest first") },
        { key: "editedReversed", short: qsTr("Edited"), up: true, text: qsTr("Last edited, oldest first") },
        { key: "created", short: qsTr("Created"), up: false, text: qsTr("Created, newest first") },
        { key: "createdReversed", short: qsTr("Created"), up: true, text: qsTr("Created, oldest first") }
    ]
    MMenu {
        id: sortMenu
        Instantiator {
            model: side.sortOrders
            delegate: MAction {
                required property var modelData
                text: modelData.text
                iconName: NoteStore.sortOrder === modelData.key ? "check" : "blank"
                onTriggered: NoteStore.sortOrder = modelData.key
            }
            onObjectAdded: (i, action) => sortMenu.insertAction(i, action)
            onObjectRemoved: (i, action) => sortMenu.removeAction(action)
        }
    }
    MMenu {
        id: noteMenu
        property string targetPath
        MAction {
            text: (NoteStore.pinned, NoteStore.isPinned(noteMenu.targetPath)) ? qsTr("Unpin") : qsTr("Pin")
            iconName: "pin"
            onTriggered: NoteStore.togglePin(noteMenu.targetPath)
        }
        MAction { text: qsTr("Open in new tab"); iconName: "plus"; onTriggered: side.openNoteNewTab(noteMenu.targetPath) }
        MAction { text: qsTr("Rename"); iconName: "pencil"; onTriggered: side.renamingPath = noteMenu.targetPath }
        MAction { text: qsTr("Move to…"); iconName: "folderMove"; onTriggered: side.requestMove(noteMenu.targetPath) }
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
        MAction { text: qsTr("New from template…"); iconName: "template"; onTriggered: side.requestFromTemplate(folderMenu.targetPath) }
        MAction { text: qsTr("New folder here"); iconName: "folderAdd"; onTriggered: side.requestNewFolder(folderMenu.targetPath) }
        MAction { text: qsTr("Rename"); iconName: "pencil"; onTriggered: side.renamingPath = folderMenu.targetPath }
        MAction { text: qsTr("Move to…"); iconName: "folderMove"; onTriggered: side.requestMove(folderMenu.targetPath) }
        MAction { text: qsTr("Show in file manager"); iconName: "external"; onTriggered: NoteStore.showInFileManager(folderMenu.targetPath) }
        MenuSeparator {
            contentItem: Rectangle { implicitHeight: 1; color: Theme.outline }
        }
        MAction { text: qsTr("Move to trash"); iconName: "trash"; danger: true; onTriggered: side.requestDelete(folderMenu.targetPath) }
    }

    MMenu {
        id: rootMenu
        MAction { text: qsTr("New note"); iconName: "noteAdd"; onTriggered: side.requestNewNote("") }
        MAction { text: qsTr("New from template…"); iconName: "template"; onTriggered: side.requestFromTemplate("") }
        MAction { text: qsTr("New folder"); iconName: "folderAdd"; onTriggered: side.requestNewFolder("") }
        MAction { text: qsTr("Trash…"); iconName: "trash"; onTriggered: side.requestTrash() }
        MAction { text: qsTr("Open notes folder"); iconName: "external"; onTriggered: NoteStore.showInFileManager("") }
    }

    // the chip that follows the pointer while dragging
    Rectangle {
        visible: side.dragPath !== ""
        z: 100
        x: Math.min(side.width - width - 4, side.dragPos.x + 14)
        y: side.dragPos.y - height / 2
        width: ghostRow.implicitWidth + 24
        height: 34
        radius: 17
        color: Theme.surfaceHi2
        border.width: 1
        border.color: side.dropValid ? Theme.blue : Theme.outline
        Row {
            id: ghostRow
            anchors.centerIn: parent
            spacing: 8
            Icon { anchors.verticalCenter: parent.verticalCenter; name: side.dragIsDir ? "folder" : "note"; size: 16; color: Theme.blue }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: side.dragName
                color: Theme.fg
                font.pixelSize: 13
                font.weight: Font.Medium
                width: Math.min(implicitWidth, 160)
                elide: Text.ElideRight
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                visible: side.dropValid
                text: "→ " + (side.dropTarget === NoteStore.rootPath ? qsTr("Notes")
                                                                     : side.dropTarget.substring(side.dropTarget.lastIndexOf("/") + 1))
                color: Theme.blue
                font.pixelSize: 12
            }
        }
    }
}
