import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Muistio

Item {
    id: ed

    property string path: ""
    property bool dirty: false
    property string savedText: ""
    property bool loading: false
    property bool sidebarShown: true
    property int words: 0
    property int chars: 0
    property var cursorMemory: ({})

    // "edit" | "read" | "split"
    property string mode: NoteStore.setting("viewMode", "edit")
    property string previewText: ""
    property bool syncingScroll: false

    readonly property real maxTextWidth: 760
    readonly property real sidePad: Math.max(28, (flick.width - maxTextWidth) / 2)

    signal toggleSidebar()
    signal requestDelete(string path)
    signal requestNewNote()
    signal message(string text)
    signal linkActivated(string link)
    signal toggleLinks()
    property bool linksShown: false

    // ---------------------------------------------------------- outline
    property var headings: []
    property int activeHeading: -1

    function updateOutline() {
        headings = path === "" ? [] : NoteStore.outline(area.text)
        updateActiveHeading()
    }
    function updateActiveHeading() {
        if (mode === "read") { activeHeading = preview.headingIndexAtTop(); return }
        const c = area.cursorPosition
        let idx = -1
        for (let i = 0; i < headings.length; ++i)
            if (headings[i].pos <= c) idx = i
        activeHeading = idx
    }
    function goToHeading(i) {
        if (i < 0 || i >= headings.length) return
        if (mode !== "read") {
            const pos = headings[i].pos
            area.cursorPosition = pos
            const r = area.positionToRectangle(pos)
            flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, area.y + r.y - 16))
            area.forceActiveFocus()
        }
        if (mode !== "edit")
            Qt.callLater(() => preview.scrollToHeading(i))
        activeHeading = i
    }
    function goToHeadingText(t) {
        const norm = s => s.toLowerCase().replace(/[\s#*_`~:;.,!?()\[\]{}"'-]+/g, " ").trim()
        const want = norm(t)
        for (let i = 0; i < headings.length; ++i)
            if (norm(headings[i].text) === want) { goToHeading(i); return true }
        return false
    }
    Timer { id: outlineTimer; interval: 300; onTriggered: ed.updateOutline() }
    Connections {
        target: preview.flick
        function onContentYChanged() { if (ed.mode === "read") ed.updateActiveHeading() }
    }

    // ------------------------------------------------------------- find
    property var findHits: []
    property int findIndex: -1

    function openFind(query) {
        findBar.visible = true
        if (query !== undefined && query !== "") findField.text = query
        else {
            const sel = mode === "read" ? "" : area.selectedText
            if (sel !== "" && sel.indexOf("\n") < 0) findField.text = sel
        }
        findField.forceActiveFocus()
        findField.selectAll()
        runFind(0, true)
    }
    function closeFind() {
        findBar.visible = false
        findHits = []
        findIndex = -1
        focusBody()
    }
    function runFind(step, fromCursor) {
        const q = findField.text
        const reading = mode === "read"
        const hay = (reading ? preview.plainText() : area.text).toLowerCase()
        const hits = []
        if (q !== "") {
            const needle = q.toLowerCase()
            for (let i = hay.indexOf(needle); i >= 0; i = hay.indexOf(needle, i + Math.max(1, needle.length)))
                hits.push(i)
        }
        findHits = hits
        if (hits.length === 0) { findIndex = -1; return }
        if (fromCursor) {
            const from = reading ? 0 : area.selectionStart
            let i = hits.findIndex(h => h >= from)
            findIndex = i < 0 ? 0 : i
        } else {
            findIndex = (findIndex + step + hits.length) % hits.length
        }
        const start = hits[findIndex]
        if (reading) {
            preview.selectRange(start, start + q.length)
        } else {
            area.select(start, start + q.length)
            flick.ensureVisible(area.positionToRectangle(start))
        }
    }

    // ------------------------------------------------------ autocomplete
    property bool acActive: false
    property int acStart: 0
    property string acQuery: ""
    property var acItems: []
    property int acIndex: 0

    function updateAutocomplete() {
        if (loading || !area.activeFocus || area.selectionStart !== area.selectionEnd) { acActive = false; return }
        const pos = area.cursorPosition
        const ls = area.text.lastIndexOf("\n", pos - 1) + 1
        const before = area.text.substring(ls, pos)
        const i = before.lastIndexOf("[[")
        if (i < 0) { acActive = false; return }
        const q = before.substring(i + 2)
        if (/[\]|#\^]/.test(q) || q.length > 80) { acActive = false; return }
        acStart = ls + i + 2
        acQuery = q
        acItems = NoteStore.searchNotes(q, 8).filter(n => n.path !== path)
        acIndex = 0
        acActive = true
    }
    function acceptAutocomplete(i) {
        const item = i < acItems.length ? acItems[i] : null
        const linkText = item ? NoteStore.linkTextFor(item.path, path) : acQuery
        if (linkText === "") { acActive = false; return }
        const end = area.cursorPosition
        area.remove(acStart, end)
        area.insert(acStart, linkText)
        let after = acStart + linkText.length
        if (area.text.substr(after, 2) === "]]")
            after += 2
        else {
            area.insert(after, "]]")
            after += 2
        }
        area.cursorPosition = after
        acActive = false
    }

    function setMode(m) {
        if (m === mode) return
        mode = m
        NoteStore.setSetting("viewMode", m)
        if (m !== "edit") previewText = area.text
        Qt.callLater(updateActiveHeading)
        Qt.callLater(() => {
            if (path === "") return
            if (m === "read") preview.focusView()
            else area.forceActiveFocus()
        })
    }

    // tick/untick the nth task checkbox in the source
    function toggleTaskAt(ordinal) {
        const p = NoteStore.taskCharPos(area.text, ordinal)
        if (p < 0) return
        const c = area.text.charAt(p)
        area.remove(p, p + 1)
        area.insert(p, c === " " ? "x" : " ")
        previewText = area.text
    }

    // ------------------------------------------------------------------ API
    function open(p) {
        if (p === path) { area.forceActiveFocus(); return }
        if (path !== "") {
            save()
            cursorMemory[path] = area.cursorPosition
        }
        loading = true
        path = p
        area.text = NoteStore.readNote(p)
        savedText = area.text
        const c = cursorMemory[p]
        area.cursorPosition = (c !== undefined && c <= area.length) ? c : 0
        flick.contentY = 0
        preview.flick.contentY = 0
        previewText = area.text
        loading = false
        dirty = false
        NoteStore.setOpenNote(p)
        NoteStore.setSetting("lastNote", p)
        NoteStore.addRecent(p)
        updateStats()
        updateOutline()
        acActive = false
        if (findBar.visible) Qt.callLater(() => runFind(0, true))
    }

    function save() {
        saveTimer.stop()
        if (path === "" || !dirty) return
        const t = area.text
        if (NoteStore.writeNote(path, t)) {
            savedText = t
            dirty = false
        }
    }

    function closeNote() {
        save()
        loading = true
        path = ""
        area.text = ""
        loading = false
        dirty = false
        NoteStore.setOpenNote("")
        NoteStore.setSetting("lastNote", "")
    }

    function insertAtCursor(t) {
        const p = area.cursorPosition
        area.insert(p, t)
        area.cursorPosition = p + t.length
        area.forceActiveFocus()
    }
    function copyToClipboard(t) {
        clipHelper.text = t
        clipHelper.selectAll()
        clipHelper.copy()
        clipHelper.text = ""
    }
    TextEdit { id: clipHelper; visible: false }

    function focusTitle() { title.forceActiveFocus(); title.selectAll() }
    function focusBody() {
        if (mode === "read") preview.focusView()
        else area.forceActiveFocus()
    }

    function updateStats() {
        const m = area.text.match(/\S+/g)
        words = m ? m.length : 0
        chars = area.length
    }

    function commitTitle() {
        if (path === "") return
        const current = NoteStore.baseName(path)
        const t = title.text.trim()
        if (t === current) return
        if (NoteStore.rename(path, t) === "")
            title.text = current
    }

    onPathChanged: title.text = path === "" ? "" : NoteStore.baseName(path)

    Timer { id: saveTimer; interval: 700; onTriggered: ed.save() }
    Timer { id: statsTimer; interval: 250; onTriggered: ed.updateStats() }
    Timer { id: previewTimer; interval: 220; onTriggered: ed.previewText = area.text }

    Connections {
        target: NoteStore
        function onAboutToModifyFiles() { ed.save() }
        function onPathMoved(oldPath, newPath) {
            if (ed.path === oldPath || ed.path.startsWith(oldPath + "/")) {
                const np = newPath + ed.path.substring(oldPath.length)
                ed.cursorMemory[np] = ed.cursorMemory[ed.path]
                ed.path = np
                NoteStore.setSetting("lastNote", np)
            }
        }
        function onPathRemoved(p) {
            if (ed.path === p || ed.path.startsWith(p + "/")) {
                ed.dirty = false
                ed.closeNote()
            }
        }
        function onNoteChangedOnDisk(p) {
            if (p !== ed.path) return
            if (ed.dirty) {
                ed.message(qsTr("This note changed on disk — your edits will replace it"))
                return
            }
            const pos = area.cursorPosition
            ed.loading = true
            area.text = NoteStore.readNote(p)
            ed.savedText = area.text
            ed.updateOutline()
            area.cursorPosition = Math.min(pos, area.length)
            ed.loading = false
            ed.previewText = area.text
            ed.updateStats()
        }
    }

    // ------------------------------------------------------------- toolbar
    RowLayout {
        id: toolbar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 12
        height: 40
        spacing: 4

        IconButton {
            icon: "sidebar"
            tooltip: ed.sidebarShown ? qsTr("Hide sidebar (Ctrl+\\)") : qsTr("Show sidebar (Ctrl+\\)")
            checked: !ed.sidebarShown
            onClicked: ed.toggleSidebar()
        }

        Text {
            Layout.fillWidth: true
            Layout.leftMargin: 8
            visible: ed.path !== ""
            text: {
                const rel = ed.path === "" ? "" : NoteStore.relativeFolder(ed.path)
                return rel === "" ? qsTr("Notes") : qsTr("Notes") + "  ›  " + rel.split("/").join("  ›  ")
            }
            elide: Text.ElideMiddle
            color: Theme.muted
            font.pixelSize: 13
        }
        Item { Layout.fillWidth: true; visible: ed.path === "" }

        ModeSwitch {
            visible: ed.path !== ""
            Layout.rightMargin: 8
            current: ed.mode
            onPicked: (key) => ed.setMode(key)
        }

        Icon {
            visible: ed.path !== "" && (NoteStore.pinned, NoteStore.isPinned(ed.path))
            name: "pin"
            size: 16
            color: Theme.orange
            Layout.rightMargin: 6
        }

        IconButton {
            visible: ed.path !== ""
            icon: "panelRight"
            checked: ed.linksShown
            tooltip: ed.linksShown ? qsTr("Hide links (Ctrl+Shift+B)") : qsTr("Show links (Ctrl+Shift+B)")
            onClicked: ed.toggleLinks()
        }

        // save state chip
        Rectangle {
            visible: ed.path !== ""
            Layout.preferredHeight: 28
            Layout.preferredWidth: stateRow.implicitWidth + 24
            radius: 14
            color: Theme.surface
            Row {
                id: stateRow
                anchors.centerIn: parent
                spacing: 6
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 7; height: 7; radius: 3.5
                    color: ed.dirty ? Theme.yellow : Theme.green
                    Behavior on color { ColorAnimation { duration: 200 } }
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: ed.dirty ? qsTr("Editing") : qsTr("Saved")
                    color: Theme.fgDim
                    font.pixelSize: 12
                }
            }
        }

        IconButton {
            visible: ed.path !== ""
            icon: "more"
            tooltip: qsTr("More")
            onClicked: moreMenu.popup(this, 0, height + 4)
        }
    }

    MMenu {
        id: moreMenu
        MAction {
            text: (NoteStore.pinned, NoteStore.isPinned(ed.path)) ? qsTr("Unpin") : qsTr("Pin")
            iconName: "pin"
            onTriggered: NoteStore.togglePin(ed.path)
        }
        MAction { text: qsTr("Rename"); iconName: "pencil"; onTriggered: ed.focusTitle() }
        MAction { text: qsTr("Show in file manager"); iconName: "external"; onTriggered: NoteStore.showInFileManager(ed.path) }
        MenuSeparator { contentItem: Rectangle { implicitHeight: 1; color: Theme.outline } }
        MAction { text: qsTr("Move to trash"); iconName: "trash"; danger: true; onTriggered: ed.requestDelete(ed.path) }
    }

    // --------------------------------------------------------------- title
    TextField {
        id: title
        visible: ed.path !== ""
        anchors.top: toolbar.bottom
        anchors.topMargin: 20
        readonly property real pad: ed.mode === "read" ? preview.sidePad : ed.sidePad
        x: pad - 4
        width: (ed.mode === "split" ? ed.width / 2 : ed.width) - 2 * pad + 8
        leftPadding: 4
        rightPadding: 4
        color: Theme.fg
        placeholderText: qsTr("Untitled")
        placeholderTextColor: Theme.muted
        selectionColor: Theme.selectionStrong
        selectedTextColor: Theme.fg
        font.pixelSize: 32
        font.weight: Font.Bold
        background: Rectangle {
            radius: Theme.radiusM
            color: title.activeFocus ? Theme.surface : "transparent"
            Behavior on color { ColorAnimation { duration: Theme.fast } }
        }
        onEditingFinished: ed.commitTitle()
        Keys.onReturnPressed: ed.focusBody()
        Keys.onEnterPressed: ed.focusBody()
        Keys.onDownPressed: ed.focusBody()
        Keys.onEscapePressed: {
            text = NoteStore.baseName(ed.path)
            ed.focusBody()
        }
        persistentSelection: true
        TextMenuArea {}
    }

    // ---------------------------------------------------------------- body
    Flickable {
        id: flick
        visible: ed.path !== "" && ed.mode !== "read"
        anchors.top: title.bottom
        anchors.topMargin: 8
        anchors.left: parent.left
        width: ed.mode === "split" ? Math.floor(ed.width / 2) : ed.width
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 6
        clip: true
        contentWidth: width
        // extra space below the text so the last line can scroll up to mid-screen
        contentHeight: area.y + area.height + Math.max(80, height * 0.4)
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ThinScrollBar {}

        function ensureVisible(r) {
            const margin = 24
            const top = area.y + r.y - margin
            const bottom = area.y + r.y + r.height + margin
            if (top < contentY)
                contentY = Math.max(0, top)
            else if (bottom > contentY + height)
                contentY = Math.min(contentHeight - height, bottom - height)
        }

        // clicks in the margins or below the text still place the cursor
        MouseArea {
            width: flick.contentWidth
            height: flick.contentHeight
            cursorShape: Qt.IBeamCursor
            onPressed: (mouse) => {
                area.forceActiveFocus()
                if (mouse.y > area.y + area.height)
                    area.cursorPosition = area.length
                else
                    area.cursorPosition = area.positionAt(mouse.x - area.x, mouse.y - area.y)
            }
        }

        TextArea {
            id: area
            // Sized and centred directly instead of via padding: Qt 6.4's
            // TextEdit drops glyphs/lines when large paddings are used.
            x: ed.sidePad
            width: flick.width - 2 * ed.sidePad
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.Wrap
            color: Theme.fg
            selectionColor: Theme.selectionStrong
            selectedTextColor: Theme.fg
            placeholderText: qsTr("Start writing…")
            placeholderTextColor: Theme.muted
            font.pixelSize: 16
            padding: 0
            topPadding: 8
            bottomPadding: 8
            persistentSelection: true
            selectByMouse: true
            background: null

            cursorDelegate: Rectangle {
                id: caret
                width: 2
                radius: 1
                color: Theme.blue
                property bool blinkOn: true
                visible: area.cursorVisible && blinkOn
                Timer {
                    running: area.cursorVisible
                    repeat: true
                    interval: 530
                    onTriggered: caret.blinkOn = !caret.blinkOn
                }
                Connections {
                    target: area
                    function onCursorPositionChanged() { caret.blinkOn = true }
                }
            }

            MarkdownHighlighter {
                textDocument: area.textDocument
                baseFontSize: area.font.pixelSize
            }

            onCursorRectangleChanged: if (activeFocus) flick.ensureVisible(cursorRectangle)
            onCursorPositionChanged: {
                Qt.callLater(ed.updateAutocomplete)
                ed.updateActiveHeading()
            }
            onActiveFocusChanged: if (!activeFocus) ed.acActive = false

            onTextChanged: {
                if (ed.loading) return
                if (activeFocus) Qt.callLater(ed.updateAutocomplete)
                // Qt also reports formatting-only changes; only real edits count
                if (text === ed.savedText) {
                    ed.dirty = false
                    saveTimer.stop()
                    return
                }
                ed.dirty = true
                outlineTimer.restart()
                saveTimer.restart()
                statsTimer.restart()
                if (ed.mode !== "edit") previewTimer.restart()
            }

            // styled right-click menu (also suppresses newer Qt's default one)
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.RightButton
                onPressed: (mouse) => {
                    area.forceActiveFocus()
                    const pos = area.positionAt(mouse.x, mouse.y)
                    const inSel = area.selectionStart !== area.selectionEnd
                                  && pos >= area.selectionStart && pos <= area.selectionEnd
                    if (!inSel) area.cursorPosition = pos
                    let link = NoteStore.linkAt(area.text, pos)
                    if (link === "") {
                        const tag = NoteStore.tagAt(area.text, pos)
                        if (tag !== "") link = "tag:" + tag
                    }
                    editorMenu.link = link
                    editorMenu.popup()
                }
            }

            // Ctrl+click follows links in the source
            TapHandler {
                acceptedModifiers: Qt.ControlModifier
                onTapped: (point) => {
                    const pos = area.positionAt(point.position.x, point.position.y)
                    let link = NoteStore.linkAt(area.text, pos)
                    if (link === "") {
                        const tag = NoteStore.tagAt(area.text, pos)
                        if (tag !== "") link = "tag:" + tag
                    }
                    if (link !== "") ed.linkActivated(link)
                }
            }

            // ---- editing helpers
            function lineStart(pos) { return text.lastIndexOf("\n", pos - 1) + 1 }
            function lineEnd(pos) { const i = text.indexOf("\n", pos); return i < 0 ? length : i }

            function handleReturn() {
                if (selectionStart !== selectionEnd) return false
                const pos = cursorPosition
                const ls = lineStart(pos)
                const before = text.substring(ls, pos)
                const after = text.substring(pos, lineEnd(pos))
                // indent, marker (bullet or number+delimiter), optional task box, rest
                const m = /^(\s*)(?:([-*+])|(\d+)([.)]))( \[[ xX]\])? (.*)$/.exec(before)
                const q = m ? null : /^(\s*(?:> ?)+)(.*)$/.exec(before)
                if (!m && !q) {
                    const ind = /^[ \t]*/.exec(before)[0]
                    if (ind.length === 0) return false
                    insert(pos, "\n" + ind)
                    cursorPosition = pos + 1 + ind.length
                    return true
                }
                const rest = m ? m[6] : q[2]
                if (rest.trim() === "" && after.trim() === "") {
                    // empty item: end the list / quote
                    remove(ls, pos)
                    cursorPosition = ls
                    return true
                }
                let marker
                if (q)
                    marker = q[1]
                else
                    marker = (m[2] !== undefined ? m[2] : (parseInt(m[3]) + 1) + m[4])
                             + (m[5] !== undefined ? " [ ]" : "") + " "
                const ins = "\n" + (m ? m[1] : "") + marker
                insert(pos, ins)
                cursorPosition = pos + ins.length
                return true
            }

            function isListLine(pos) {
                const ls = lineStart(pos)
                return /^\s*([-*+]|\d+[.)]) /.test(text.substring(ls, lineEnd(pos)))
            }

            function indent() {
                const pos = cursorPosition
                if (selectionStart === selectionEnd && !isListLine(pos)) {
                    insert(pos, "    ")
                    cursorPosition = pos + 4
                    return
                }
                const ls = lineStart(pos)
                insert(ls, "    ")
                cursorPosition = pos + 4
            }

            function outdent() {
                const pos = cursorPosition
                const ls = lineStart(pos)
                const lead = /^ {1,4}|^\t/.exec(text.substring(ls, lineEnd(pos)))
                if (!lead) return
                const n = lead[0].length
                remove(ls, ls + n)
                cursorPosition = Math.max(ls, pos - n)
            }

            function wrapSelection(marker) {
                const s = selectionStart, e = selectionEnd
                if (s !== e) {
                    const t = getText(s, e)
                    remove(s, e)
                    insert(s, marker + t + marker)
                    select(s + marker.length, e + marker.length)
                } else {
                    insert(s, marker + marker)
                    cursorPosition = s + marker.length
                }
            }

            function toggleTask() {
                const pos = cursorPosition
                const ls = lineStart(pos)
                const line = text.substring(ls, lineEnd(pos))
                let m = /^(\s*(?:[-*+]|\d+[.)]) )\[( |x|X)\]/.exec(line)
                if (m) {
                    const at = ls + m[1].length + 1
                    remove(at, at + 1)
                    insert(at, m[2] === " " ? "x" : " ")
                    cursorPosition = pos
                    return
                }
                m = /^(\s*(?:[-*+]|\d+[.)]) )/.exec(line)
                if (m) {
                    const at = ls + m[1].length
                    insert(at, "[ ] ")
                    cursorPosition = pos >= at ? pos + 4 : pos
                    return
                }
                const ind = /^\s*/.exec(line)[0].length
                insert(ls + ind, "- [ ] ")
                cursorPosition = pos >= ls + ind ? pos + 6 : pos
            }

            Keys.onPressed: (event) => {
                const ctrl = event.modifiers & Qt.ControlModifier
                const shift = event.modifiers & Qt.ShiftModifier
                if (ed.acActive) {
                    const n = Math.max(1, ed.acItems.length)
                    if (event.key === Qt.Key_Down) { ed.acIndex = (ed.acIndex + 1) % n; event.accepted = true; return }
                    if (event.key === Qt.Key_Up) { ed.acIndex = (ed.acIndex - 1 + n) % n; event.accepted = true; return }
                    if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Tab) {
                        ed.acceptAutocomplete(ed.acIndex); event.accepted = true; return
                    }
                    if (event.key === Qt.Key_Escape) { ed.acActive = false; event.accepted = true; return }
                }
                // auto-close wiki links: typing the second [ adds ]]
                if (event.text === "[" && !ctrl && selectionStart === selectionEnd
                        && text.charAt(cursorPosition - 1) === "[" && text.substr(cursorPosition, 2) !== "]]") {
                    const p = cursorPosition
                    insert(p, "[]]")
                    cursorPosition = p + 1
                    event.accepted = true
                    return
                }
                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                    if (ctrl) { toggleTask(); event.accepted = true }
                    else if (!shift && handleReturn()) event.accepted = true
                } else if (event.key === Qt.Key_Tab && !ctrl) {
                    indent(); event.accepted = true
                } else if (event.key === Qt.Key_Backtab) {
                    outdent(); event.accepted = true
                } else if (ctrl && !shift && event.key === Qt.Key_B) {
                    wrapSelection("**"); event.accepted = true
                } else if (ctrl && !shift && event.key === Qt.Key_I) {
                    wrapSelection("*"); event.accepted = true
                } else if (ctrl && event.key === Qt.Key_Up && cursorPosition === 0) {
                    title.forceActiveFocus(); event.accepted = true
                }
            }
        }
    }

    Rectangle {
        visible: ed.path !== "" && ed.mode === "split"
        x: flick.width
        width: 1
        anchors.top: flick.top
        anchors.bottom: flick.bottom
        anchors.topMargin: 8
        anchors.bottomMargin: 8
        color: Theme.outline
    }

    Preview {
        id: preview
        visible: ed.path !== "" && ed.mode !== "edit"
        anchors.top: flick.top
        anchors.bottom: flick.bottom
        x: ed.mode === "split" ? flick.width + 1 : 0
        width: ed.mode === "split" ? ed.width - flick.width - 1 : ed.width
        maxTextWidth: ed.maxTextWidth
        markdown: ed.mode === "edit" ? "" : ed.previewText
        notePath: ed.path
        onLinkActivated: (link) => ed.linkActivated(link)
        onToggleTask: (ordinal) => ed.toggleTaskAt(ordinal)
        onRendered: if (ed.mode === "read") ed.updateActiveHeading()
    }

    // split view: keep both panes at the same relative scroll position
    function syncScroll(from, to) {
        if (mode !== "split" || syncingScroll) return
        const range = from.contentHeight - from.height
        if (range <= 0) return
        syncingScroll = true
        to.contentY = Math.max(0, (to.contentHeight - to.height) * from.contentY / range)
        syncingScroll = false
    }
    Connections {
        target: flick
        function onContentYChanged() { ed.syncScroll(flick, preview.flick) }
    }
    Connections {
        target: preview.flick
        function onContentYChanged() { ed.syncScroll(preview.flick, flick) }
    }

    MMenu {
        id: editorMenu
        property string link: ""
        readonly property bool hasSel: area.selectedText.length > 0
        MAction {
            text: editorMenu.link.startsWith("wiki:") ? qsTr("Open “%1”").arg(decodeURIComponent(editorMenu.link.substring(5)).split("#")[0] || qsTr("heading"))
                : editorMenu.link.startsWith("tag:") ? qsTr("Show notes tagged #%1").arg(editorMenu.link.substring(4))
                : qsTr("Open link")
            iconName: "arrowOut"
            hidden: editorMenu.link === ""
            onTriggered: ed.linkActivated(editorMenu.link)
        }
        MenuSeparator {
            visible: editorMenu.link !== ""
            height: visible ? implicitHeight : 0
            contentItem: Rectangle { implicitHeight: 1; color: Theme.outline }
        }
        MAction { text: qsTr("Undo"); iconName: "undo"; enabled: area.canUndo; onTriggered: area.undo() }
        MAction { text: qsTr("Redo"); iconName: "redo"; enabled: area.canRedo; onTriggered: area.redo() }
        MenuSeparator { contentItem: Rectangle { implicitHeight: 1; color: Theme.outline } }
        MAction { text: qsTr("Cut"); iconName: "cut"; enabled: editorMenu.hasSel; onTriggered: area.cut() }
        MAction { text: qsTr("Copy"); iconName: "copy"; enabled: editorMenu.hasSel; onTriggered: area.copy() }
        MAction { text: qsTr("Paste"); iconName: "paste"; enabled: area.canPaste; onTriggered: area.paste() }
        MenuSeparator { contentItem: Rectangle { implicitHeight: 1; color: Theme.outline } }
        MAction { text: qsTr("Bold"); iconName: "bold"; onTriggered: area.wrapSelection("**") }
        MAction { text: qsTr("Italic"); iconName: "italic"; onTriggered: area.wrapSelection("*") }
        MAction {
            text: qsTr("Link to note"); iconName: "link"
            onTriggered: {
                const s = area.selectionStart, e = area.selectionEnd
                if (s !== e) {
                    const t = area.getText(s, e)
                    area.remove(s, e)
                    area.insert(s, "[[" + t + "]]")
                    area.cursorPosition = s + t.length + 4
                } else {
                    area.insert(s, "[[]]")
                    area.cursorPosition = s + 2
                    Qt.callLater(ed.updateAutocomplete)
                }
            }
        }
        MAction { text: qsTr("Toggle checkbox"); iconName: "task"; onTriggered: area.toggleTask() }
        MenuSeparator { contentItem: Rectangle { implicitHeight: 1; color: Theme.outline } }
        MAction { text: qsTr("Select all"); iconName: "selectAll"; enabled: area.length > 0; onTriggered: area.selectAll() }
    }

    // ---------------------------------------------------------- find bar
    Rectangle {
        id: findBar
        visible: false
        z: 20
        anchors.top: toolbar.bottom
        anchors.topMargin: 6
        anchors.right: parent.right
        anchors.rightMargin: 16
        width: Math.min(400, ed.width - 32)
        height: 48
        radius: 24
        color: Theme.surfaceHi
        border.color: findField.activeFocus ? Theme.blue : Theme.outline
        border.width: 1

        Icon { x: 16; anchors.verticalCenter: parent.verticalCenter; name: "search"; size: 18; color: Theme.blue }
        TextField {
            id: findField
            anchors.left: parent.left
            anchors.leftMargin: 40
            anchors.right: findCount.left
            anchors.verticalCenter: parent.verticalCenter
            placeholderText: qsTr("Find in note")
            placeholderTextColor: Theme.muted
            color: Theme.fg
            selectionColor: Theme.selectionStrong
            selectedTextColor: Theme.fg
            persistentSelection: true
            font.pixelSize: 14
            background: null
            onTextChanged: ed.runFind(0, true)
            Keys.onReturnPressed: (e) => ed.runFind((e.modifiers & Qt.ShiftModifier) ? -1 : 1, false)
            Keys.onEnterPressed: (e) => ed.runFind((e.modifiers & Qt.ShiftModifier) ? -1 : 1, false)
            Keys.onEscapePressed: ed.closeFind()
            TextMenuArea {}
        }
        Text {
            id: findCount
            anchors.right: findPrev.left
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            text: findField.text === "" ? "" : ed.findHits.length === 0 ? qsTr("No results")
                                                                         : (ed.findIndex + 1) + " / " + ed.findHits.length
            color: ed.findHits.length === 0 && findField.text !== "" ? Theme.red : Theme.muted
            font.pixelSize: 12
        }
        IconButton { id: findPrev; anchors.right: findNext.left; anchors.verticalCenter: parent.verticalCenter; size: 34; iconSize: 18; icon: "chevronUp"; tooltip: qsTr("Previous (Shift+Enter)"); onClicked: ed.runFind(-1, false) }
        IconButton { id: findNext; anchors.right: findClose.left; anchors.verticalCenter: parent.verticalCenter; size: 34; iconSize: 18; icon: "chevronDown"; tooltip: qsTr("Next (Enter)"); onClicked: ed.runFind(1, false) }
        IconButton { id: findClose; anchors.right: parent.right; anchors.rightMargin: 7; anchors.verticalCenter: parent.verticalCenter; size: 34; iconSize: 16; icon: "close"; onClicked: ed.closeFind() }
    }

    // ------------------------------------------------- autocomplete popup
    Rectangle {
        id: acPopup
        visible: ed.acActive && ed.path !== "" && ed.mode !== "read"
        z: 30
        readonly property point anchorPt: {
            const r = area.cursorRectangle
            const dummy = flick.contentY + area.x  // re-evaluate on scroll
            return area.mapToItem(ed, r.x, r.y + r.height)
        }
        width: 320
        height: acList.contentHeight + 16 + acHint.height
        x: Math.max(8, Math.min(anchorPt.x - 12, ed.width - width - 8))
        y: anchorPt.y + 6 + height > ed.height - 8 ? anchorPt.y - height - area.cursorRectangle.height - 6 : anchorPt.y + 6
        radius: 20
        color: Theme.surfaceHi
        border.color: Theme.outline
        border.width: 1

        ListView {
            id: acList
            x: 8; y: 8
            width: parent.width - 16
            height: contentHeight
            interactive: false
            model: ed.acItems.length > 0 ? ed.acItems : [{ name: "", folder: "", path: "", create: true }]
            delegate: Rectangle {
                required property var modelData
                required property int index
                readonly property bool current: index === ed.acIndex
                width: ListView.view.width
                height: 38
                radius: current ? 19 : 12
                color: current ? Theme.selection : (acHov.hovered ? Theme.surfaceHi2 : "transparent")
                Behavior on radius { NumberAnimation { duration: 200; easing.type: Easing.OutBack } }
                Row {
                    x: 12
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 10
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: modelData.create ? "noteAdd" : "note"
                        size: 16
                        color: current ? Theme.purple : Theme.muted
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.create ? (ed.acQuery === "" ? qsTr("Type a note name…") : qsTr("New note “%1”").arg(ed.acQuery))
                                               : modelData.name
                        color: modelData.create ? Theme.fgDim : Theme.fg
                        font.pixelSize: 14
                        elide: Text.ElideRight
                        width: Math.min(implicitWidth, acPopup.width - 140)
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.folder
                        color: Theme.muted
                        font.pixelSize: 11
                        elide: Text.ElideLeft
                        width: Math.min(implicitWidth, 90)
                    }
                }
                HoverHandler { id: acHov }
                TapHandler { onTapped: ed.acceptAutocomplete(index) }
            }
        }
        Text {
            id: acHint
            x: 18
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 8
            text: qsTr("↵ or Tab to insert  ·  Esc to dismiss")
            color: Theme.muted
            font.pixelSize: 10
            height: 14
        }
    }

    // stats chip
    Rectangle {
        visible: ed.path !== "" && ed.width > 520
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 14
        height: 28
        width: statsText.implicitWidth + 24
        radius: 14
        color: Theme.surface
        opacity: area.activeFocus && ed.dirty ? 0.35 : 0.9
        Behavior on opacity { NumberAnimation { duration: 300 } }
        Text {
            id: statsText
            anchors.centerIn: parent
            text: (ed.words === 1 ? qsTr("1 word") : qsTr("%1 words").arg(ed.words))
                  + "  ·  " + qsTr("%1 characters").arg(ed.chars)
            color: Theme.muted
            font.pixelSize: 12
        }
    }

    // --------------------------------------------------------- empty state
    EmptyState {
        anchors.fill: parent
        anchors.topMargin: 60
        visible: ed.path === ""
        hasNotes: NoteStore.noteCount > 0
        onNewNote: ed.requestNewNote()
    }
}
