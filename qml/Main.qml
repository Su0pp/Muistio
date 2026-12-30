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

    function openDaily(iso, newTab) {
        const p = NoteStore.openDailyNote(iso)
        if (p === "") return
        const cursor = NoteStore.takeNewCursor()
        if (cursor >= 0) { openCreated(p, cursor, newTab); return }
        sidebar.reveal(p)
        if (editor.mode === "read") editor.setMode(editor.lastEditMode)
        openNote(p, newTab)
    }
    // a note that was just made, ready to type into where its template says
    function openCreated(p, cursor, newTab) {
        sidebar.reveal(p)
        if (editor.mode === "read") editor.setMode(editor.lastEditMode)
        showInTab(p, newTab === true)
        Qt.callLater(() => editor.placeCursor(cursor))
    }
    function newFromTemplate(where) { templatePicker.openForNew(Prefs.newNoteInRoot ? "" : where) }
    function insertTemplate() {
        if (editor.mode === "read") editor.setMode(editor.lastEditMode)
        templatePicker.openToInsert()
    }
    function saveAsTemplate() {
        const p = NoteStore.saveAsTemplate(NoteStore.baseName(editor.path), editor.noteText)
        if (p !== "") snack.show(qsTr("Saved as the template “%1”").arg(NoteStore.baseName(p)), qsTr("Open"), () => { sidebar.reveal(p); openNote(p, true) })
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
        if (editor.mode === "read") editor.setMode(editor.lastEditMode)
        Qt.callLater(() => editor.insertAtCursor(t))
    }
    onLinksShownChanged: NoteStore.setSetting("linksShown", linksShown)

    onSidebarShownChanged: NoteStore.setSetting("sidebarShown", sidebarShown)

    // ---------------------------------------------------------------- tabs
    property var tabs: []           // note paths, or "graph:" / "tasks:"
    function isSpecial(t) { return t === "graph:" || t === "tasks:" }
    property int currentTab: -1

    function saveTabs() {
        const root = NoteStore.rootPath.length + 1
        // notes folder tabs are stored relative to it, opened files by full path
        NoteStore.setSetting("tabs", tabs.map(t => (isSpecial(t) || !NoteStore.isInside(t)) ? t : t.substring(root)))
        NoteStore.setSetting("currentTab", currentTab)
    }
    function showInTab(p, newTab) {
        let i = tabs.indexOf(p)
        if (i < 0) {
            const t = tabs.slice()
            if (newTab || t.length === 0 || currentTab < 0 || isSpecial(t[currentTab])) {
                i = currentTab + 1
                t.splice(i, 0, p)
            } else {
                i = currentTab
                t[i] = p
            }
            tabs = t
        }
        activateTab(i)
    }
    function activateTab(i) {
        if (i < 0 || i >= tabs.length) return
        currentTab = i
        const p = tabs[i]
        if (isSpecial(p)) {
            editor.save()
            editor.special = p
        } else {
            editor.special = ""
            sidebar.selectedPath = p
            editor.open(p)
        }
        saveTabs()
    }
    function closeTab(i) {
        if (i < 0 || i >= tabs.length) return
        const t = tabs.slice()
        t.splice(i, 1)
        const wasCurrent = i === currentTab
        let next = currentTab
        if (i < currentTab) next--
        else if (wasCurrent) next = Math.min(i, t.length - 1)
        tabs = t
        if (t.length === 0) {
            currentTab = -1
            editor.special = ""
            editor.closeNote()
            saveTabs()
            return
        }
        if (wasCurrent) activateTab(next)
        else { currentTab = next; saveTabs() }
    }
    function cycleTab(d) {
        if (tabs.length < 2) return
        activateTab((currentTab + d + tabs.length) % tabs.length)
    }
    function newTab() {
        switcher.openInNewTab = true
        switcher.open()
    }
    function openGraph() { openSpecial("graph:") }
    function openTasks() { openSpecial("tasks:") }
    function openSpecial(which) {
        const i = tabs.indexOf(which)
        if (i >= 0) { activateTab(i); return }
        const t = tabs.slice()
        t.splice(currentTab + 1, 0, which)
        tabs = t
        activateTab(currentTab + 1)
    }
    function restoreTabs() {
        const v = NoteStore.setting("tabs", [])
        const list = typeof v === "string" ? (v === "" ? [] : [v]) : Array.prototype.slice.call(v || [])
        const t = []
        for (const r of list) {
            let p = isSpecial(r) ? r : NoteStore.rootPath + "/" + r
            if (r.startsWith("/")) {        // a file opened from outside the notes folder
                if (!NoteStore.exists(r) || NoteStore.isDir(r)) continue
                p = NoteStore.openExternal(r)
            }
            if ((isSpecial(p) || (NoteStore.exists(p) && !NoteStore.isDir(p))) && t.indexOf(p) < 0) t.push(p)
        }
        if (t.length === 0) {
            const last = NoteStore.setting("lastNote", "")
            if (last !== "" && NoteStore.exists(last) && !NoteStore.isDir(last)) t.push(NoteStore.openExternal(last))
        }
        if (t.length === 0) return
        tabs = t
        const c = Math.max(0, Math.min(t.length - 1, NoteStore.setting("currentTab", 0)))
        if (!isSpecial(t[c])) sidebar.reveal(t[c])
        activateTab(c)
    }

    // files, --today and --new from the command line, or a file manager's "Open with"
    function openPaths(list) {
        if (list.indexOf("capture:") >= 0) {
            openCapture()
            list = list.filter(r => r !== "capture:")
            if (list.length === 0) return       // the main window stays where it is
        }
        for (const raw of list) {
            const inNewTab = tabs.length > 0
            if (raw === "today:") { openDaily(todayIso(), inNewTab); continue }
            if (raw.startsWith("new:")) {
                const [title, template] = raw.substring(4).split("\t")
                const n = NoteStore.quickNote(title, template || "")
                if (n === "") continue
                const cursor = NoteStore.takeNewCursor()
                if (cursor < 0) { sidebar.reveal(n); openNote(n, inNewTab) }   // it was already there
                else {
                    openCreated(n, cursor, inNewTab)
                    if (title === "" && !template) Qt.callLater(() => editor.focusTitle())
                }
                continue
            }
            const p = NoteStore.openExternal(raw)
            if (p === "") continue
            if (NoteStore.isInside(p)) sidebar.reveal(p)
            openNote(p, tabs.length > 0)
        }
        if (win.visibility === Window.Minimized) win.showNormal()
        win.raise()
        win.requestActivate()
    }
    Connections {
        target: NoteStore
        function onOpenRequested(paths) { win.openPaths(paths) }
    }

    function newNote(where) {
        const p = NoteStore.createNote(Prefs.newNoteInRoot ? "" : where)
        if (p === "") return
        sidebar.reveal(p)
        if (editor.mode === "read") editor.setMode(editor.lastEditMode)
        showInTab(p, false)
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

    function openNote(p, newTab) {
        showInTab(p, newTab === true)
        if (Prefs.openInReading && editor.mode !== "read" && !editor.graphActive) editor.setMode("read")
        editor.focusBody()
    }

    // from sidebar search: open and jump to the first match
    function openFromSidebar(p) {
        openNote(p)
        // the words searched for, without tag: / path: / file: filters
        const q = NoteStore.filter.replace(/(^|\s)(tag|path|file):("[^"]*"|\S*)/gi, " ").trim().replace(/^"(.*)"$/, "$1")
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
            // links to attachments (pdf, images…) open in their own app
            if (/\.[a-z0-9]{1,5}$/i.test(target) && !/\.(md|markdown)$/i.test(target)) {
                const f = NoteStore.findFile(target, fromPath)
                if (f !== "") Qt.openUrlExternally("file://" + f)
                else snack.show(qsTr("Couldn't find “%1”").arg(target))
                return
            }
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
        if (!Prefs.confirmTrash) {
            if (NoteStore.trash(p) && sidebar.selectedPath === p) sidebar.selectedPath = ""
            return
        }
        const dir = NoteStore.isDir(p)
        confirm.targetPath = p
        confirm.title = dir ? qsTr("Move folder to trash?") : qsTr("Move note to trash?")
        confirm.message = dir
            ? qsTr("“%1” and everything inside it will be moved to the trash.").arg(NoteStore.baseName(p))
            : qsTr("“%1” will be moved to the trash. You can put it back from there.").arg(NoteStore.baseName(p))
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
        onOpenNoteNewTab: (path) => win.openNote(path, true)
        onRequestCheatsheet: cheatsheet.open()
        onRequestSettings: settings.open()
        onRequestTasks: win.openTasks()
        onRequestTrash: trashDialog.open()
        onRequestMove: (path) => movePicker.openFor(path)
        onOpenMatch: (path, start, length) => {
            win.openNote(path)
            Qt.callLater(() => editor.revealMatch(start, length))
        }
        onRequestReplaceAll: (q, o, r, paths, matches, notes) => {
            replaceConfirm.query = q
            replaceConfirm.options = o
            replaceConfirm.replacement = r
            replaceConfirm.paths = paths
            replaceConfirm.title = qsTr("Replace in %1?").arg(notes === 1 ? qsTr("1 note") : qsTr("%1 notes").arg(notes))
            replaceConfirm.message = (matches === 1 ? qsTr("1 match will be replaced") : qsTr("%1 matches will be replaced").arg(matches))
                                     + (r === "" ? qsTr(" with nothing (deleted).") : qsTr(" with “%1”.").arg(r))
                                     + qsTr(" You can undo this right after.")
            replaceConfirm.open()
        }
        onRequestNewNote: (where) => win.newNote(where)
        onRequestFromTemplate: (where) => win.newFromTemplate(where)
        onRequestNewFolder: (where) => win.newFolder(where)
        onRequestDelete: (path) => win.askDelete(path)
        onRequestCalendar: (anchor) => {
            const p = anchor.mapToItem(win.contentItem, 0, anchor.height + 8)
            calendar.x = Math.min(p.x, win.width - calendar.width - 12)
            calendar.y = p.y
            calendar.selectedIso = NoteStore.isDailyNote(editor.path) ? NoteStore.baseName(editor.path) : ""
            calendar.forDue = false
            calendar.open()
        }
    }

    CalendarPopup {
        id: calendar
        parent: win.contentItem
        onPicked: (iso) => win.openDaily(iso)
    }
    // choosing a due date, under the thing that was clicked
    CalendarPopup { id: duePicker; parent: win.contentItem }
    function pickDue(anchor, rect, current, callback) {
        const p = anchor.mapToItem(win.contentItem, rect.x, rect.y)
        const h = 440
        duePicker.x = Math.max(12, Math.min(p.x, win.width - duePicker.width - 12))
        duePicker.y = p.y + rect.height + 8 + h > win.height ? Math.max(12, p.y - h - 8) : p.y + rect.height + 8
        duePicker.pickDue(current, callback)
    }

    // quick capture (muistio --capture)
    Loader {
        id: captureLoader
        active: false
        sourceComponent: CaptureWindow { onFinished: captureLoader.active = false }
        onLoaded: item.start()
    }
    function openCapture() {
        if (captureLoader.active) captureLoader.item.start()
        else captureLoader.active = true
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
            onUndoableMessage: (text) => snack.show(text, qsTr("Undo"), () => editor.undoLast())
            onLinkActivated: (link) => win.followLink(link, editor.path)
            linksShown: win.linksShown
            onToggleLinks: win.linksShown = !win.linksShown
            tabs: win.tabs
            currentTab: win.currentTab
            onTabActivated: (i) => win.activateTab(i)
            onTabClosed: (i) => win.closeTab(i)
            onNewTabRequested: win.newTab()
            onGraphOpen: (p, newTab) => { sidebar.reveal(p); win.openNote(p, true) }
            onTaskOpen: (p, ordinal) => {
                sidebar.reveal(p)
                win.openNote(p, true)
                Qt.callLater(() => editor.revealTask(ordinal))
            }
            onPickDue: (anchor, rect, current, callback) => win.pickDue(anchor, rect, current, callback)
            onTasksOpenNote: (p) => { sidebar.reveal(p); win.openNote(p, true) }
            onGraphCreate: (name) => {
                const p = NoteStore.createNamedNote(name, "")
                if (p !== "") win.openNote(p, true)
            }
            onShowCheatsheet: cheatsheet.open()
            onAppShortcut: (id) => {
                if (id === "newTab") win.newTab()
                else if (id === "closeTab") win.closeTab(win.currentTab)
                else if (id === "graph") win.openGraph()
                else if (id === "tasks") win.openTasks()
                else if (id === "nextTab") win.cycleTab(1)
                else if (id === "prevTab") win.cycleTab(-1)
                else if (id === "help") cheatsheet.open()
                else if (id === "settings") settings.open()
                else if (id === "history") win.showHistory()
                else if (id === "export") win.showExport()
                else if (id === "move" && NoteStore.isInside(editor.path)) movePicker.openFor(editor.path)
            }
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

    function showHistory() {
        if (editor.path === "" || editor.path === "graph:") return
        editor.save()
        historyDialog.openFor(editor.path)
    }
    function showExport() {
        if (editor.path === "" || editor.path === "graph:") return
        editor.save()
        exportDialog.openFor(editor.path)
    }
    ExportDialog {
        id: exportDialog
        onExported: (file) => snack.show(qsTr("Exported to %1").arg(file.replace(/^\/home\/[^/]+/, "~").replace(/^\/root/, "~")),
                                         qsTr("Open"), () => Qt.openUrlExternally("file://" + file))
        onFailed: (message) => snack.show(message)
    }

    HistoryDialog {
        id: historyDialog
        onRestored: snack.show(qsTr("Restored the earlier version. The text from before is in history too."))
    }

    TrashDialog {
        id: trashDialog
        onRestored: (path) => { sidebar.reveal(path); sidebar.selectedPath = path }
    }

    TemplatePicker {
        id: templatePicker
        onNewChosen: (template, title, where) => {
            const p = NoteStore.createFromTemplate(template, title, where)
            if (p === "") return
            openCreated(p, NoteStore.takeNewCursor())
            if (title === "") Qt.callLater(() => editor.focusTitle())
        }
        onInsertChosen: (template) => {
            const t = NoteStore.fillTemplate(template, editor.path)
            if (t.text !== undefined) Qt.callLater(() => editor.insertTemplate(t))
        }
    }

    MovePicker {
        id: movePicker
        onChosen: (path, folder) => {
            const moved = NoteStore.move(path, folder)
            if (moved !== "") sidebar.selectedPath = moved
        }
    }

    ConfirmDialog {
        id: replaceConfirm
        property string query
        property var options
        property string replacement
        property var paths: []
        confirmText: qsTr("Replace")
        confirmIcon: "replace"
        onConfirmed: {
            const r = NoteStore.replaceInNotes(query, options, replacement, paths)
            if (r.error) { snack.show(r.error); return }
            snack.show((r.replaced === 1 ? qsTr("Replaced 1 match") : qsTr("Replaced %1 matches").arg(r.replaced))
                       + (r.notes === 1 ? qsTr(" in 1 note") : qsTr(" in %1 notes").arg(r.notes)),
                       qsTr("Undo"), () => {
                const u = NoteStore.undoReplace()
                snack.show(u.skipped > 0 ? qsTr("Restored %1 notes; %2 changed since and were left as they are").arg(u.restored).arg(u.skipped)
                                         : qsTr("Replace undone"))
            })
        }
    }

    LinkPreview {
        z: 40
        onLinkActivated: (link, from) => win.followLink(link, from)
        onOpenNote: (path) => { sidebar.reveal(path); win.openNote(path) }
    }

    Snackbar { id: snack }

    Cheatsheet { id: cheatsheet }

    SettingsPage {
        id: settings
        onShowCheatsheet: cheatsheet.open()
    }

    // colours: wallpaper (shared engine with Kansio and Kuva) or Tokyo Night
    Binding { target: ColorScheme; property: "screenName"; value: win.screen ? win.screen.name : "" }
    Binding { target: ColorScheme; property: "mode"; value: Prefs.colors }

    // switching notes folder: start fresh
    Connections {
        target: NoteStore
        function onRootPathChanged() {
            win.tabs = []
            win.currentTab = -1
            editor.special = ""
            editor.closeNote()
            sidebar.selectedPath = ""
            snack.show(qsTr("Now using %1").arg(NoteStore.rootPath.replace(/^\/home\/[^/]+/, "~")))
        }
    }
    // changing the editing mode in settings applies straight away
    Connections {
        target: Prefs
        function onEditModeChanged() { if (editor.editing && editor.mode !== Prefs.editMode) editor.setMode(Prefs.editMode) }
    }

    CommandPalette {
        id: palette
        commands: [
            { title: qsTr("New note"), icon: "plus", shortcut: "Ctrl+N", run: () => win.newNote(sidebar.selectedPath) },
            { title: qsTr("New folder"), icon: "folderAdd", shortcut: "Ctrl+Shift+N", run: () => win.newFolder(sidebar.selectedPath) },
            { title: qsTr("New note from template"), icon: "template", shortcut: "Ctrl+Alt+N", run: () => win.newFromTemplate(sidebar.selectedPath) },
            { title: qsTr("Insert template"), icon: "template", available: () => editor.showNote, run: () => win.insertTemplate() },
            { title: qsTr("Save this note as a template"), icon: "template", available: () => editor.showNote, run: () => win.saveAsTemplate() },
            { title: qsTr("Open today's daily note"), icon: "calendar", shortcut: "Ctrl+Shift+D", run: () => win.openDaily(win.todayIso()) },
            { title: qsTr("Open previous daily note"), icon: "chevronLeft", shortcut: "", run: () => win.adjacentDaily(-1) },
            { title: qsTr("Open next daily note"), icon: "chevron", shortcut: "", run: () => win.adjacentDaily(1) },
            { title: qsTr("Quick switcher: open a note"), icon: "search", shortcut: "Ctrl+O", run: () => switcher.open() },
            { title: qsTr("Search all notes"), icon: "search", shortcut: "Ctrl+Shift+F", run: () => { win.sidebarShown = true; sidebar.showFullSearch() } },
            { title: qsTr("Find in note"), icon: "search", shortcut: "Ctrl+F", available: () => editor.path !== "", run: () => editor.openFind() },
            { title: qsTr("Export as PDF or HTML"), icon: "export", shortcut: "Ctrl+Shift+S", available: () => editor.path !== "", run: () => win.showExport() },
            { title: SpellChecker.enabled ? qsTr("Turn spell check off") : qsTr("Turn spell check on"), icon: "spell", available: () => SpellChecker.available, run: () => SpellChecker.enabled = !SpellChecker.enabled },
            { title: qsTr("Note history"), icon: "history", shortcut: "Ctrl+Shift+H", available: () => editor.path !== "", run: () => win.showHistory() },
            { title: qsTr("Move note to…"), icon: "folderMove", available: () => NoteStore.isInside(editor.path), run: () => movePicker.openFor(editor.path) },
            { title: qsTr("Replace in note"), icon: "replace", shortcut: "Ctrl+H", available: () => editor.path !== "" && editor.mode !== "read", run: () => editor.openFind(undefined, true) },
            { title: qsTr("Show tags"), icon: "tag", shortcut: "", run: () => { win.sidebarShown = true; sidebar.view = "tags" } },
            { title: qsTr("Toggle sidebar"), icon: "sidebar", shortcut: "Ctrl+\\", run: () => win.sidebarShown = !win.sidebarShown },
            { title: qsTr("Show links panel"), icon: "backlink", shortcut: "Ctrl+Shift+B", run: () => win.showPanel("links") },
            { title: qsTr("Show outline"), icon: "outline", shortcut: "Ctrl+Shift+O", run: () => win.showPanel("outline") },
            { title: qsTr("Live preview"), icon: "pencil", shortcut: "Ctrl+E", available: () => editor.path !== "", run: () => editor.setMode("live") },
            { title: qsTr("Source mode (plain Markdown)"), icon: "code", shortcut: "", available: () => editor.path !== "", run: () => editor.setMode("edit") },
            { title: qsTr("Reading mode"), icon: "book", shortcut: "Ctrl+E", available: () => editor.path !== "", run: () => editor.setMode("read") },
            { title: qsTr("Split view"), icon: "split", shortcut: "Ctrl+Shift+E", available: () => editor.path !== "", run: () => editor.setMode("split") },
            { title: qsTr("Pin or unpin this note"), icon: "pin", shortcut: "", available: () => editor.path !== "", run: () => NoteStore.togglePin(editor.path) },
            { title: qsTr("Rename this note"), icon: "pencil", shortcut: "F2", available: () => editor.path !== "", run: () => editor.focusTitle() },
            { title: qsTr("Open the trash"), icon: "trash", run: () => trashDialog.open() },
            { title: qsTr("Sort notes by name"), icon: "files", available: () => NoteStore.sortOrder !== "name", run: () => NoteStore.sortOrder = "name" },
            { title: qsTr("Sort notes by last edited"), icon: "files", available: () => NoteStore.sortOrder !== "edited", run: () => NoteStore.sortOrder = "edited" },
            { title: qsTr("Sort notes by created"), icon: "files", available: () => NoteStore.sortOrder !== "created", run: () => NoteStore.sortOrder = "created" },
            { title: qsTr("Move this note to trash"), icon: "trash", shortcut: "", available: () => editor.path !== "", run: () => win.askDelete(editor.path) },
            { title: qsTr("Copy link to this note"), icon: "link", shortcut: "", available: () => editor.path !== "", run: () => { editor.copyToClipboard("[[" + NoteStore.baseName(editor.path) + "]]"); snack.show(qsTr("Link copied")) } },
            { title: qsTr("Reveal this note in the sidebar"), icon: "files", shortcut: "", available: () => editor.path !== "", run: () => { win.sidebarShown = true; sidebar.view = "files"; sidebar.selectedPath = editor.path; sidebar.reveal(editor.path) } },
            { title: qsTr("Show this note in the file manager"), icon: "external", shortcut: "", available: () => editor.path !== "", run: () => NoteStore.showInFileManager(editor.path) },
            { title: qsTr("Open notes folder"), icon: "external", shortcut: "", run: () => NoteStore.showInFileManager("") },
            { title: qsTr("Insert today's date"), icon: "calendar", shortcut: "", available: () => editor.path !== "", run: () => win.insertText(win.todayIso()) },
            { title: qsTr("Insert current time"), icon: "calendar", shortcut: "", available: () => editor.path !== "", run: () => win.insertText(Qt.formatTime(new Date(), "HH:mm")) },
            { title: qsTr("Close tab"), icon: "close", shortcut: "Ctrl+W", available: () => win.tabs.length > 0, run: () => win.closeTab(win.currentTab) },
            { title: qsTr("New tab"), icon: "plus", shortcut: "Ctrl+T", run: () => win.newTab() },
            { title: qsTr("Next tab"), icon: "chevron", shortcut: "Ctrl+Tab", available: () => win.tabs.length > 1, run: () => win.cycleTab(1) },
            { title: qsTr("Previous tab"), icon: "chevronLeft", shortcut: "Ctrl+Shift+Tab", available: () => win.tabs.length > 1, run: () => win.cycleTab(-1) },
            { title: qsTr("Insert callout, or change its type"), icon: "info", available: () => editor.canEdit, run: () => editor.pickCallout() },
            { title: qsTr("Insert table"), icon: "table", available: () => editor.showNote, run: () => editor.insertTable() },
            { title: qsTr("Table: add row below"), icon: "table", available: () => editor.inTable(), run: () => editor.tableEdit("rowBelow") },
            { title: qsTr("Table: add column to the right"), icon: "table", available: () => editor.inTable(), run: () => editor.tableEdit("colRight") },
            { title: qsTr("Table: delete row"), icon: "table", available: () => editor.inTable(), run: () => editor.tableEdit("deleteRow") },
            { title: qsTr("Table: delete column"), icon: "table", available: () => editor.inTable(), run: () => editor.tableEdit("deleteCol") },
            { title: qsTr("Paste as plain text"), icon: "paste", shortcut: "Ctrl+Shift+V", available: () => editor.canEdit, run: () => editor.pastePlain() },
            { title: editor.hideDone ? qsTr("Show finished tasks in this note") : qsTr("Hide finished tasks in this note"), icon: "hideDone", shortcut: "Ctrl+Shift+K", available: () => editor.showNote && (editor.tasksTotal > 0 || editor.hideDone), run: () => editor.setHideDone(!editor.hideDone) },
            { title: qsTr("Tick all tasks in this section"), icon: "task", available: () => editor.showNote && editor.tasksTotal > 0, run: () => editor.setSectionTasks(true) },
            { title: qsTr("Untick all tasks in this section"), icon: "task", available: () => editor.showNote && editor.tasksDone > 0, run: () => editor.setSectionTasks(false) },
            { title: qsTr("Tick all tasks in this note"), icon: "task", available: () => editor.showNote && editor.tasksTotal > 0, run: () => editor.setAllTasks(-1, true) },
            { title: qsTr("Untick all tasks in this note"), icon: "task", available: () => editor.showNote && editor.tasksDone > 0, run: () => editor.setAllTasks(-1, false) },
            { title: qsTr("Set a due date"), icon: "calendar", shortcut: "Ctrl+D", available: () => editor.canEdit && editor.onTask(), run: () => editor.chooseDue() },
            { title: qsTr("Quick capture"), icon: "pencil", run: () => win.openCapture() },
            { title: qsTr("Show all tasks"), icon: "task", shortcut: "Ctrl+Shift+T", run: () => win.openTasks() },
            { title: qsTr("Open graph view"), icon: "graph", shortcut: "Ctrl+G", run: () => win.openGraph() },
            { title: qsTr("Show local graph"), icon: "graph", shortcut: "", run: () => win.showPanel("graph") },
            { title: qsTr("Collapse all headings"), icon: "foldAll", shortcut: "", available: () => editor.showNote, run: () => editor.foldAll() },
            { title: qsTr("Expand all headings"), icon: "chevronDown", shortcut: "", available: () => editor.showNote, run: () => editor.unfoldAll() },
            { title: qsTr("Formatting cheatsheet"), icon: "help", shortcut: "F1", run: () => cheatsheet.open() },
            { title: qsTr("Settings"), icon: "gear", shortcut: "Ctrl+,", run: () => settings.open() },
            { title: qsTr("Use wallpaper colours"), icon: "gear", shortcut: "", available: () => Prefs.colors !== "wallpaper", run: () => Prefs.colors = "wallpaper" },
            { title: qsTr("Use Tokyo Night colours"), icon: "gear", shortcut: "", available: () => Prefs.colors === "wallpaper", run: () => Prefs.colors = "tokyonight" },
            { title: qsTr("Change notes folder…"), icon: "folder", shortcut: "", run: () => settings.open() },
            { title: qsTr("Paste image or file as attachment"), icon: "paste", shortcut: "Ctrl+V", available: () => editor.showNote, run: () => { if (editor.mode === "read") editor.setMode(editor.lastEditMode); Qt.callLater(() => { if (!editor.pasteAttachment()) snack.show(qsTr("No image or file on the clipboard")) }) } }
        ]
    }

    QuickSwitcher {
        id: switcher
        onChosen: (path, newTab) => { sidebar.reveal(path); win.openNote(path, newTab || switcher.openInNewTab) }
        onCreateRequested: (name) => {
            const p = NoteStore.createNamedNote(name, "")
            if (p !== "") {
                sidebar.reveal(p)
                if (editor.mode === "read") editor.setMode(editor.lastEditMode)
                win.openNote(p, switcher.openInNewTab)
            }
        }
    }

    Connections {
        target: NoteStore
        function onErrorOccurred(message) { snack.show(message) }
        function onTrashed(id, name) {
            snack.show(qsTr("Moved “%1” to the trash").arg(name), qsTr("Undo"), () => {
                const p = NoteStore.restoreFromTrash(id)
                if (p === "") return
                sidebar.reveal(p)
                sidebar.selectedPath = p
                if (!NoteStore.isDir(p)) win.openNote(p, win.tabs.length > 0)
            })
        }
        function onPathRemoved(p) {
            for (let i = win.tabs.length - 1; i >= 0; --i) {
                const t = win.tabs[i]
                if (t === p || t.startsWith(p + "/")) win.closeTab(i)
            }
        }
        function onPathMoved(oldPath, newPath) {
            const moved = win.tabs.map(t => (t === oldPath || t.startsWith(oldPath + "/")) ? newPath + t.substring(oldPath.length) : t)
            if (JSON.stringify(moved) !== JSON.stringify(win.tabs)) { win.tabs = moved; win.saveTabs() }
            const s = sidebar.selectedPath
            if (s === oldPath || s.startsWith(oldPath + "/"))
                sidebar.selectedPath = newPath + s.substring(oldPath.length)
        }
    }

    // ---------------------------------------------------------- shortcuts
    Shortcut { sequence: "Ctrl+N"; onActivated: win.newNote(sidebar.selectedPath) }
    Shortcut { sequence: "Ctrl+Shift+N"; onActivated: win.newFolder(sidebar.selectedPath) }
    Shortcut { sequence: StandardKey.Save; onActivated: editor.save() }
    Shortcut { sequence: "Ctrl+Shift+F"; onActivated: { if (!win.sidebarShown) win.sidebarShown = true; sidebar.showFullSearch() } }
    Shortcut { sequence: "Ctrl+F"; enabled: editor.path !== "" || editor.tasksActive; onActivated: editor.tasksActive ? editor.focusTasksFilter() : editor.openFind() }
    Shortcut { sequence: "Ctrl+Shift+S"; enabled: editor.path !== "" && editor.path !== "graph:"; onActivated: win.showExport() }
    Shortcut { sequence: "Ctrl+Shift+H"; enabled: editor.path !== ""; onActivated: win.showHistory() }
    Shortcut { sequence: "Ctrl+H"; enabled: editor.path !== "" && editor.mode !== "read"; onActivated: editor.openFind(undefined, true) }
    Shortcut { sequence: "Ctrl+O"; onActivated: switcher.open() }
    Shortcut { sequence: "Ctrl+Shift+B"; onActivated: win.showPanel("links") }
    Shortcut { sequence: "Ctrl+Shift+O"; onActivated: win.showPanel("outline") }
    Shortcut { sequence: "Ctrl+P"; onActivated: palette.open() }
    Shortcut { sequence: "Ctrl+Shift+K"; enabled: editor.showNote; onActivated: editor.setHideDone(!editor.hideDone) }
    Shortcut { sequence: "Ctrl+D"; enabled: editor.canEdit; onActivated: editor.chooseDue() }
    Shortcut { sequence: "Ctrl+Alt+N"; onActivated: win.newFromTemplate(sidebar.selectedPath) }
    Shortcut { sequence: "Ctrl+Shift+D"; onActivated: win.openDaily(win.todayIso()) }
    Shortcut { sequence: "Ctrl+\\"; onActivated: win.sidebarShown = !win.sidebarShown }
    Shortcut { sequence: "F2"; enabled: editor.path !== ""; onActivated: editor.focusTitle() }
    Shortcut { sequence: "Ctrl+W"; enabled: win.tabs.length > 0; onActivated: win.closeTab(win.currentTab) }
    Shortcut { sequence: "Ctrl+T"; onActivated: win.newTab() }
    Shortcut { sequences: ["Ctrl+Tab", "Ctrl+PgDown"]; onActivated: win.cycleTab(1) }
    Shortcut { sequences: ["Ctrl+Shift+Tab", "Ctrl+Backtab", "Ctrl+PgUp"]; onActivated: win.cycleTab(-1) }
    Shortcut { sequence: "Ctrl+Shift+T"; onActivated: win.openTasks() }
    Shortcut { sequence: "Ctrl+G"; onActivated: win.openGraph() }
    Shortcut { sequences: ["F1", "Ctrl+/"]; onActivated: cheatsheet.open() }
    Shortcut { sequence: "Ctrl+,"; onActivated: settings.open() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: win.close() }
    Shortcut { sequence: "Ctrl+E"; enabled: editor.path !== ""; onActivated: editor.setMode(editor.mode === "read" ? editor.lastEditMode : "read") }
    Shortcut { sequence: "Ctrl+Shift+E"; enabled: editor.path !== ""; onActivated: editor.setMode(editor.mode === "split" ? editor.lastEditMode : "split") }

    onClosing: editor.save()

    Component.onCompleted: {
        ColorScheme.refresh()
        restoreTabs()
        const pending = NoteStore.takePendingOpens()
        if (pending.length > 0) openPaths(pending)
    }
}
