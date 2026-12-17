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
    property bool linksShown: NoteStore.setting("linksShown", false)
    property string panelTab: NoteStore.setting("panelTab", "links")
    onPanelTabChanged: NoteStore.setSetting("panelTab", panelTab)

    function showPanel(tab) {
        if (linksShown && panelTab === tab) { linksShown = false; return }
        panelTab = tab
        linksShown = true
    }

    function openDaily(iso) {
        const p = NoteStore.openDailyNote(iso)
        if (p === "") return
        sidebar.reveal(p)
        if (editor.mode === "read") editor.setMode("edit")
        openNote(p)
        editor.focusBody()
    }
    function todayIso() {
        const t = new Date()
        const pad = n => n < 10 ? "0" + n : "" + n
        return t.getFullYear() + "-" + pad(t.getMonth() + 1) + "-" + pad(t.getDate())
    }
    function adjacentDaily(dir) {
        const p = NoteStore.adjacentDailyNote(editor.path, dir)
        if (p === "") { snack.show(dir < 0 ? qsTr("No earlier daily note") : qsTr("No later daily note")); return }
        sidebar.reveal(p)
        openNote(p)
    }
    function insertText(t) {
        if (editor.path === "") return
        if (editor.mode === "read") editor.setMode("edit")
        Qt.callLater(() => editor.insertAtCursor(t))
    }
    onLinksShownChanged: NoteStore.setSetting("linksShown", linksShown)

    onSidebarShownChanged: NoteStore.setSetting("sidebarShown", sidebarShown)

    function newNote(where) {
        const p = NoteStore.createNote(where)
        if (p === "") return
        sidebar.selectedPath = p
        sidebar.reveal(p)
        if (editor.mode === "read") editor.setMode("edit")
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

    // from sidebar search: open and jump to the first match
    function openFromSidebar(p) {
        openNote(p)
        const q = NoteStore.filter
        if (q !== "" && NoteStore.baseName(p).toLowerCase().indexOf(q.toLowerCase()) < 0)
            Qt.callLater(() => editor.openFind(q))
    }

    function followLink(link, fromPath) {
        if (link.startsWith("tag:")) {
            if (!sidebarShown) sidebarShown = true
            sidebar.showTag(link.substring(4))
            return
        }
        if (link.startsWith("wiki:")) {
            const full = decodeURIComponent(link.substring(5))
            const hash = full.indexOf("#")
            const target = (hash >= 0 ? full.substring(0, hash) : full).trim()
            const heading = hash >= 0 ? full.substring(hash + 1).replace(/^#+/, "").trim() : ""
            if (target !== "") {
                let p = NoteStore.resolveWikiLink(target, fromPath)
                if (p === "") p = NoteStore.createNamedNote(target, "")
                if (p === "") return
                sidebar.reveal(p)
                openNote(p)
            }
            if (heading !== "")
                Qt.callLater(() => { if (!editor.goToHeadingText(heading)) snack.show(qsTr("No heading “%1”").arg(heading)) })
            return
        }
        if (/^[a-z][a-z0-9+.-]*:/i.test(link) && !link.startsWith("file:")) {
            Qt.openUrlExternally(link)
            return
        }
        const p = NoteStore.resolveRelative(link, fromPath)
        if (p === "" || !NoteStore.exists(p)) {
            snack.show(qsTr("Couldn't find “%1”").arg(decodeURIComponent(link)))
            return
        }
        if (NoteStore.isInside(p) && /\.(md|markdown)$/i.test(p)) {
            sidebar.reveal(p)
            openNote(p)
        } else {
            Qt.openUrlExternally("file://" + p)
        }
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
        onOpenNote: (path) => win.openFromSidebar(path)
        onRequestNewNote: (where) => win.newNote(where)
        onRequestNewFolder: (where) => win.newFolder(where)
        onRequestDelete: (path) => win.askDelete(path)
        onRequestCalendar: (anchor) => {
            const p = anchor.mapToItem(win.contentItem, 0, anchor.height + 8)
            calendar.x = Math.min(p.x, win.width - calendar.width - 12)
            calendar.y = p.y
            calendar.selectedIso = NoteStore.isDailyNote(editor.path) ? NoteStore.baseName(editor.path) : ""
            calendar.open()
        }
    }

    CalendarPopup {
        id: calendar
        parent: win.contentItem
        onPicked: (iso) => win.openDaily(iso)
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

    RightPanel {
        id: linksPanel
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: win.linksShown ? Math.min(320, win.width * 0.3) : 0
        visible: width > 1
        clip: true
        notePath: editor.path
        tab: win.panelTab
        onTabChanged: win.panelTab = tab
        headings: editor.headings
        activeHeading: editor.activeHeading
        Behavior on width { NumberAnimation { duration: 280; easing.type: Easing.OutCubic } }
        onOpenNote: (path) => { sidebar.reveal(path); win.openNote(path) }
        onFollowLink: (link) => win.followLink(link, editor.path)
        onJumpToHeading: (index) => editor.goToHeading(index)
        onClose: win.linksShown = false
    }

    Rectangle {
        id: card
        anchors.left: sidebar.right
        anchors.right: linksPanel.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.margins: 10
        anchors.leftMargin: win.sidebarShown ? 4 : 10
        anchors.rightMargin: win.linksShown ? 0 : 10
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
            onLinkActivated: (link) => win.followLink(link, editor.path)
            linksShown: win.linksShown
            onToggleLinks: win.linksShown = !win.linksShown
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

    CommandPalette {
        id: palette
        commands: [
            { title: qsTr("New note"), icon: "plus", shortcut: "Ctrl+N", run: () => win.newNote(sidebar.selectedPath) },
            { title: qsTr("New folder"), icon: "folderAdd", shortcut: "Ctrl+Shift+N", run: () => win.newFolder(sidebar.selectedPath) },
            { title: qsTr("Open today's daily note"), icon: "calendar", shortcut: "Ctrl+Shift+D", run: () => win.openDaily(win.todayIso()) },
            { title: qsTr("Open previous daily note"), icon: "chevronLeft", shortcut: "", run: () => win.adjacentDaily(-1) },
            { title: qsTr("Open next daily note"), icon: "chevron", shortcut: "", run: () => win.adjacentDaily(1) },
            { title: qsTr("Quick switcher: open a note"), icon: "search", shortcut: "Ctrl+O", run: () => switcher.open() },
            { title: qsTr("Search all notes"), icon: "search", shortcut: "Ctrl+Shift+F", run: () => { win.sidebarShown = true; sidebar.focusSearch() } },
            { title: qsTr("Find in note"), icon: "search", shortcut: "Ctrl+F", available: () => editor.path !== "", run: () => editor.openFind() },
            { title: qsTr("Show tags"), icon: "tag", shortcut: "", run: () => { win.sidebarShown = true; sidebar.view = "tags" } },
            { title: qsTr("Toggle sidebar"), icon: "sidebar", shortcut: "Ctrl+\\", run: () => win.sidebarShown = !win.sidebarShown },
            { title: qsTr("Show links panel"), icon: "backlink", shortcut: "Ctrl+Shift+B", run: () => win.showPanel("links") },
            { title: qsTr("Show outline"), icon: "outline", shortcut: "Ctrl+Shift+O", run: () => win.showPanel("outline") },
            { title: qsTr("Edit mode"), icon: "pencil", shortcut: "Ctrl+E", available: () => editor.path !== "", run: () => editor.setMode("edit") },
            { title: qsTr("Reading mode"), icon: "book", shortcut: "Ctrl+E", available: () => editor.path !== "", run: () => editor.setMode("read") },
            { title: qsTr("Split view"), icon: "split", shortcut: "Ctrl+Shift+E", available: () => editor.path !== "", run: () => editor.setMode("split") },
            { title: qsTr("Pin or unpin this note"), icon: "pin", shortcut: "", available: () => editor.path !== "", run: () => NoteStore.togglePin(editor.path) },
            { title: qsTr("Rename this note"), icon: "pencil", shortcut: "F2", available: () => editor.path !== "", run: () => editor.focusTitle() },
            { title: qsTr("Move this note to trash"), icon: "trash", shortcut: "", available: () => editor.path !== "", run: () => win.askDelete(editor.path) },
            { title: qsTr("Copy link to this note"), icon: "link", shortcut: "", available: () => editor.path !== "", run: () => { editor.copyToClipboard("[[" + NoteStore.baseName(editor.path) + "]]"); snack.show(qsTr("Link copied")) } },
            { title: qsTr("Reveal this note in the sidebar"), icon: "files", shortcut: "", available: () => editor.path !== "", run: () => { win.sidebarShown = true; sidebar.view = "files"; sidebar.selectedPath = editor.path; sidebar.reveal(editor.path) } },
            { title: qsTr("Show this note in the file manager"), icon: "external", shortcut: "", available: () => editor.path !== "", run: () => NoteStore.showInFileManager(editor.path) },
            { title: qsTr("Open notes folder"), icon: "external", shortcut: "", run: () => NoteStore.showInFileManager("") },
            { title: qsTr("Insert today's date"), icon: "calendar", shortcut: "", available: () => editor.path !== "", run: () => win.insertText(win.todayIso()) },
            { title: qsTr("Insert current time"), icon: "calendar", shortcut: "", available: () => editor.path !== "", run: () => win.insertText(Qt.formatTime(new Date(), "HH:mm")) },
            { title: qsTr("Close this note"), icon: "close", shortcut: "Ctrl+W", available: () => editor.path !== "", run: () => editor.closeNote() }
        ]
    }

    QuickSwitcher {
        id: switcher
        onChosen: (path) => { sidebar.reveal(path); win.openNote(path) }
        onCreateRequested: (name) => {
            const p = NoteStore.createNamedNote(name, "")
            if (p !== "") {
                sidebar.reveal(p)
                if (editor.mode === "read") editor.setMode("edit")
                win.openNote(p)
            }
        }
    }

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
    Shortcut { sequence: "Ctrl+Shift+F"; onActivated: { if (!win.sidebarShown) win.sidebarShown = true; sidebar.focusSearch() } }
    Shortcut { sequence: "Ctrl+F"; enabled: editor.path !== ""; onActivated: editor.openFind() }
    Shortcut { sequence: "Ctrl+O"; onActivated: switcher.open() }
    Shortcut { sequence: "Ctrl+Shift+B"; onActivated: win.showPanel("links") }
    Shortcut { sequence: "Ctrl+Shift+O"; onActivated: win.showPanel("outline") }
    Shortcut { sequence: "Ctrl+P"; onActivated: palette.open() }
    Shortcut { sequence: "Ctrl+Shift+D"; onActivated: win.openDaily(win.todayIso()) }
    Shortcut { sequence: "Ctrl+\\"; onActivated: win.sidebarShown = !win.sidebarShown }
    Shortcut { sequence: "F2"; enabled: editor.path !== ""; onActivated: editor.focusTitle() }
    Shortcut { sequence: "Ctrl+W"; enabled: editor.path !== ""; onActivated: editor.closeNote() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: win.close() }
    Shortcut { sequence: "Ctrl+E"; enabled: editor.path !== ""; onActivated: editor.setMode(editor.mode === "edit" ? "read" : "edit") }
    Shortcut { sequence: "Ctrl+Shift+E"; enabled: editor.path !== ""; onActivated: editor.setMode(editor.mode === "split" ? "edit" : "split") }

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
