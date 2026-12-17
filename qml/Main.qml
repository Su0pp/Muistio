import QtQuick
import QtQuick.Controls
import Muistio

ApplicationWindow {
    id: win
    visible: true
    width: 1180
    height: 760
    minimumWidth: 640
    minimumHeight: 420
    color: Theme.bg0
    title: editor.path !== "" ? NoteStore.baseName(editor.path) + " — Muistio" : "Muistio"

    property bool sidebarShown: NoteStore.setting("sidebarShown", true)
    property real sidebarWidth: NoteStore.setting("sidebarWidth", 290)

    onSidebarShownChanged: NoteStore.setSetting("sidebarShown", sidebarShown)

    function newNote(where) {
        const p = NoteStore.createNote(where)
        if (p === "") return
        sidebar.selectedPath = p
        sidebar.reveal(p)
        editor.open(p)
        editor.focusTitle()
    }

    function newFolder(where) {
        const p = NoteStore.createFolder(where)
        if (p === "") return
        if (!sidebarShown) sidebarShown = true
        sidebar.selectedPath = p
        sidebar.reveal(p)
        sidebar.renamingPath = p
    }

    function openNote(p) {
        sidebar.selectedPath = p
        editor.open(p)
        editor.focusBody()
    }

    function askDelete(p) {
        if (p === "") return
        const dir = NoteStore.isDir(p)
        confirm.targetPath = p
        confirm.title = dir ? qsTr("Move folder to trash?") : qsTr("Move note to trash?")
        confirm.message = dir
            ? qsTr("“%1” and everything inside it will be moved to the trash.").arg(NoteStore.baseName(p))
            : qsTr("“%1” will be moved to the trash. You can restore it from there.").arg(NoteStore.baseName(p))
        confirm.open()
    }

    // ------------------------------------------------------------- layout
    Sidebar {
        id: sidebar
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: win.sidebarShown ? win.sidebarWidth : 0
        visible: width > 1
        clip: true
        Behavior on width {
            enabled: !resizer.pressed
            NumberAnimation { duration: 280; easing.type: Easing.OutCubic }
        }
        onOpenNote: (path) => win.openNote(path)
        onRequestNewNote: (where) => win.newNote(where)
        onRequestNewFolder: (where) => win.newFolder(where)
        onRequestDelete: (path) => win.askDelete(path)
    }

    MouseArea {
        id: resizer
        visible: win.sidebarShown
        x: sidebar.width - 2
        width: 8
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        cursorShape: Qt.SplitHCursor
        property real startX
        property real startW
        onPressed: (mouse) => { startX = mapToItem(null, mouse.x, 0).x; startW = win.sidebarWidth }
        onPositionChanged: (mouse) => {
            if (!pressed) return
            const x = mapToItem(null, mouse.x, 0).x
            win.sidebarWidth = Math.max(220, Math.min(480, startW + x - startX))
        }
        onReleased: NoteStore.setSetting("sidebarWidth", win.sidebarWidth)
    }

    Rectangle {
        id: card
        anchors.left: sidebar.right
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.margins: 10
        anchors.leftMargin: win.sidebarShown ? 4 : 10
        radius: Theme.radiusXL
        color: Theme.bg

        Editor {
            id: editor
            anchors.fill: parent
            sidebarShown: win.sidebarShown
            onToggleSidebar: win.sidebarShown = !win.sidebarShown
            onRequestDelete: (path) => win.askDelete(path)
            onRequestNewNote: win.newNote(sidebar.selectedPath)
            onMessage: (text) => snack.show(text)
        }
    }

    ConfirmDialog {
        id: confirm
        property string targetPath
        confirmText: qsTr("Move to trash")
        confirmIcon: "trash"
        danger: true
        onConfirmed: {
            if (NoteStore.trash(targetPath) && sidebar.selectedPath === targetPath)
                sidebar.selectedPath = ""
        }
    }

    Snackbar { id: snack }

    Connections {
        target: NoteStore
        function onErrorOccurred(message) { snack.show(message) }
        function onPathMoved(oldPath, newPath) {
            const s = sidebar.selectedPath
            if (s === oldPath || s.startsWith(oldPath + "/"))
                sidebar.selectedPath = newPath + s.substring(oldPath.length)
        }
    }

    // ---------------------------------------------------------- shortcuts
    Shortcut { sequence: "Ctrl+N"; onActivated: win.newNote(sidebar.selectedPath) }
    Shortcut { sequence: "Ctrl+Shift+N"; onActivated: win.newFolder(sidebar.selectedPath) }
    Shortcut { sequence: StandardKey.Save; onActivated: editor.save() }
    Shortcut { sequence: "Ctrl+F"; onActivated: { if (!win.sidebarShown) win.sidebarShown = true; sidebar.focusSearch() } }
    Shortcut { sequence: "Ctrl+\\"; onActivated: win.sidebarShown = !win.sidebarShown }
    Shortcut { sequence: "F2"; enabled: editor.path !== ""; onActivated: editor.focusTitle() }
    Shortcut { sequence: "Ctrl+W"; enabled: editor.path !== ""; onActivated: editor.closeNote() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: win.close() }

    onClosing: editor.save()

    Component.onCompleted: {
        const last = NoteStore.setting("lastNote", "")
        if (last !== "" && NoteStore.exists(last) && !NoteStore.isDir(last)) {
            sidebar.selectedPath = last
            sidebar.reveal(last)
            editor.open(last)
        }
    }
}
