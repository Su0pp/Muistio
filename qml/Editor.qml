import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes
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
    property int charsNoSpaces: 0
    property real minutes: 0
    property int selectedWords: 0
    // word goal for this note (0 = none), kept in settings so the note itself stays untouched
    property int wordGoal: 0
    function goalKey() {
        return NoteStore.isInside(path) ? "goals/" + path.substring(NoteStore.rootPath.length + 1)
                                        : "goalsOutside/" + encodeURIComponent(path)
    }
    function loadGoal() { wordGoal = path === "" || path === "graph:" || path === "tasks:" ? 0 : Number(NoteStore.setting(goalKey(), 0)) || 0 }
    function setGoal(n) {
        wordGoal = Math.max(0, Math.round(n))
        NoteStore.setSetting(goalKey(), wordGoal)
    }
    function readingTime(m) {
        if (m <= 0) return qsTr("0 min read")
        if (m < 1) return qsTr("< 1 min read")
        if (m < 60) return qsTr("%1 min read").arg(Math.round(m))
        const h = Math.floor(m / 60), r = Math.round(m % 60)
        return r === 0 ? qsTr("%1 h read").arg(h) : qsTr("%1 h %2 min read").arg(h).arg(r)
    }
    property var cursorMemory: ({})
    property var scrollMemory: ({})
    property string special: ""      // "graph:" or "tasks:" when that tab is showing
    // the note is hidden behind these tabs: the keyboard mustn't stay in it
    onSpecialChanged: {
        if (special === "graph:") graphLoader.used = true
        if (special === "tasks:") tasksLoader.used = true
        if (special !== "") ed.forceActiveFocus()
    }
    readonly property bool graphActive: special === "graph:"
    readonly property bool tasksActive: special === "tasks:"
    readonly property bool showNote: path !== "" && special === ""
    signal taskOpen(string path, int ordinal)
    signal tasksOpenNote(string path)
    signal pickDue(Item anchor, rect where, string current, var callback)
    function focusTasksFilter() { if (tasksLoader.item) tasksLoader.item.focusFilter() }

    // tabs (owned by Main)
    property var tabs: []
    property int currentTab: -1
    // the task list is made again next time; with many notes it's a lot to keep
    onTabsChanged: if (tabs.indexOf("tasks:") < 0) tasksLoader.used = false
    signal tabActivated(int index)
    signal tabClosed(int index)
    signal newTabRequested()
    signal graphOpen(string path, bool newTab)
    signal graphCreate(string name)
    signal showCheatsheet()
    signal appShortcut(string id)

    // Text widgets treat some of our shortcuts as editing keys (on Linux Ctrl+E
    // is "end of line"), so catch them before the text item does. `typing` is
    // true for keys pressed in the note's text.
    function handleAppKey(event, typing) {
        const id = Keymap.find(event.key, event.modifiers)
        if (id === "") return false
        if (Keymap.editorOnly(id)) {
            if (!typing || !canEdit) return false
            editAction(id)
        } else {
            appShortcut(id)
        }
        event.accepted = true
        return true
    }
    function editAction(id) {
        if (id === "bold") area.wrapSelection("**")
        else if (id === "italic") area.wrapSelection("*")
        else if (id === "strike") area.wrapSelection("~~")
        else if (id === "highlight") area.wrapSelection("==")
        else if (id === "code") area.wrapSelection("`")
        else if (id === "checkbox") area.toggleTask()
        else if (id === "pastePlain") pastePlain()
        else if (id === "moveUp" || id === "moveDown")
            applyEdit(TextTools.moveLines(area.text, area.selectionStart, area.selectionEnd, id === "moveUp" ? -1 : 1))
    }

    // ------------------------------------------------------------ folding
    property var folded: []
    function foldSettingKey() {
        return NoteStore.isInside(path) ? "folds/" + path.substring(NoteStore.rootPath.length + 1)
                                        : "foldsOutside/" + encodeURIComponent(path)
    }
    function loadFolds() {
        if (path === "") { folded = []; return }
        const v = NoteStore.setting(foldSettingKey(), [])
        folded = typeof v === "string" ? (v === "" ? [] : [v]) : Array.prototype.slice.call(v || [])
    }
    function saveFolds() { if (path !== "") NoteStore.setSetting(foldSettingKey(), folded) }
    function toggleFold(key) {
        const f = folded.slice()
        const i = f.indexOf(key)
        if (i >= 0) f.splice(i, 1); else f.push(key)
        folded = f
        saveFolds()
    }
    function foldAll() {
        if (mode === "edit" || mode === "split") setMode("live")
        folded = headings.map(h => h.level + "|" + h.text.trim())
        saveFolds()
    }
    function unfoldAll() { folded = []; saveFolds() }

    // ------------------------------------------------- callouts
    readonly property var callouts: decos.filter(d => d.type === "callout")
    function setCallout(type) {
        if (mode === "read") setMode(lastEditMode)
        applyEdit(TextTools.setCallout(area.text, area.selectionStart, area.selectionEnd, type))
        Qt.callLater(() => area.forceActiveFocus())
    }
    // the list of types, for the callout at the caret or a new one
    function pickCallout(anchor) {
        calloutMenu.current = TextTools.calloutAt(area.text, area.cursorPosition)
        if (anchor) calloutMenu.popup(anchor, 0, anchor.height + 8)
        else calloutMenu.popup()
    }

    // ------------------------------------------------- due dates
    function onTask() { return TextTools.taskAt(area.text, area.selectionStart).due !== undefined }
    function chooseDue() {
        const t = TextTools.taskAt(area.text, area.selectionStart)
        if (t.due === undefined && area.selectionStart === area.selectionEnd) { message(qsTr("Put the cursor on a task first")); return }
        const s = area.selectionStart, e = area.selectionEnd
        pickDue(area, area.positionToRectangle(s), t.due || "", (iso) => {
            applyEdit(TextTools.setDue(area.text, s, e, iso))
            area.forceActiveFocus()
        })
    }
    Connections {
        target: When
        function onTodayChanged() { hl.refreshDates(); preview.refresh() }
    }

    // ------------------------------------------------- checklist tools
    property int tasksDone: 0
    property int tasksTotal: 0
    property bool hideDone: false       // finished tasks aren't shown; remembered per note
    function hideDoneKey() { return foldSettingKey().replace(/^folds/, "hideDone") }
    function setHideDone(on) {
        if (hideDone === on || path === "") return
        hideDone = on
        NoteStore.setSetting(hideDoneKey(), on)
    }
    // ticks or unticks a section (index in headings), or the whole note with -1
    function setAllTasks(heading, done) {
        const edits = NoteStore.setAllTasks(area.text, heading, done)
        if (edits.length === 0) {
            message(done ? qsTr("Everything is already ticked") : qsTr("Nothing is ticked"))
            return
        }
        hl.replaceRanges(edits, area.cursorPosition)
        previewText = area.text
        undoText = area.text
        undoPath = path
        const n = edits.length
        undoableMessage(done ? (n === 1 ? qsTr("Ticked 1 task") : qsTr("Ticked %1 tasks").arg(n))
                             : (n === 1 ? qsTr("Unticked 1 task") : qsTr("Unticked %1 tasks").arg(n)))
    }
    // the message's Undo: only if nothing has been changed since
    property string undoText: ""
    property string undoPath: ""
    function undoLast() {
        if (undoPath !== path || undoText !== area.text) { message(qsTr("The note has changed since. Ctrl+Z undoes step by step")); return }
        area.undo()
        previewText = area.text
    }
    // the section the caret (or the top of the reading view) is in
    function setSectionTasks(done) { updateActiveHeading(); setAllTasks(activeHeading, done) }

    // ------------------------------------------------------ attachments
    function pasteAttachment() {
        const t = NoteStore.pasteClipboardAttachment(path)
        if (t !== "") { insertAtCursor(t); return true }
        return false
    }
    // files and images become attachments; links and formatted text become Markdown
    function pasteSmart() {
        if (pasteAttachment()) return true
        return Prefs.smartPaste && applyEdit(TextTools.smartPaste(area.text, area.selectionStart, area.selectionEnd))
    }
    function pastePlain() { area.forceActiveFocus(); area.paste() }

    // applies a change from TextTools as one undo step; false if there was none
    function applyEdit(e) {
        if (!e || e.start === undefined) return false
        hl.replaceRanges([e], area.cursorPosition)
        if (e.selStart === e.selEnd) area.cursorPosition = e.selStart
        else area.select(e.selStart, e.selEnd)
        if (mode === "live") unfoldAround(e.selStart)   // moved into a folded section: show it
        flick.ensureVisible(area.positionToRectangle(e.selEnd))
        return true
    }
    readonly property bool canEdit: showNote && mode !== "read"
    function inTable() { return canEdit && TextTools.tableAt(area.text, area.cursorPosition).cols !== undefined }
    function tableEdit(op) {
        applyEdit(op === "format" ? TextTools.tableMove(area.text, area.cursorPosition, "format")
                                  : TextTools.tableEdit(area.text, area.cursorPosition, op))
        area.forceActiveFocus()
    }
    function insertTable() {
        if (mode === "read") setMode(lastEditMode)
        applyEdit(TextTools.insertTable(area.text, area.selectionStart, area.selectionEnd, 2, 3))
        Qt.callLater(() => area.forceActiveFocus())
    }

    // "live" (live preview) | "edit" (source) | "split" | "read"
    property string mode: NoteStore.setting("viewMode", "live")
    readonly property string lastEditMode: Prefs.editMode
    readonly property bool previewShown: mode === "read" || mode === "split"
    readonly property bool editing: mode === "live" || mode === "edit"

    // live preview bookkeeping
    property var decos: []
    property int layoutRev: 0
    property int activeFirst: -1
    property int activeLast: -1
    property string pendingLink: ""
    // positionAt gives the nearest text; whether the point is really on it
    function onText(p, pos) {
        const r = area.positionToRectangle(pos)
        return p.y >= r.y && p.y <= r.y + r.height && Math.abs(p.x - r.x) <= Math.max(Prefs.fontSize, r.height * 0.8)
    }
    function bumpLayout() { Qt.callLater(() => layoutRev++) }
    function refreshDecos() { decoTimer.restart() }
    function updateActive() {
        if (mode !== "live") return
        if (!area.activeFocus) {
            activeFirst = activeLast = -1
            hl.setActiveRange(-1, -1)
            return
        }
        const a = area.selectionStart, b = area.selectionEnd
        activeFirst = hl.blockAt(a)
        activeLast = hl.blockAt(b)
        hl.setActiveRange(a, b)
    }
    function toggleCharAt(p) {
        const c = area.text.charAt(p)
        if (c !== " " && c !== "x" && c !== "X") return
        const keep = area.cursorPosition
        area.remove(p, p + 1)
        area.insert(p, c === " " ? "x" : " ")
        area.cursorPosition = keep
    }
    property string previewText: ""
    property bool syncingScroll: false

    readonly property real maxTextWidth: Prefs.lineWidth > 0 ? Prefs.lineWidth : 100000
    readonly property real sidePad: Math.max(28, (flick.width - maxTextWidth) / 2)

    signal toggleSidebar()
    signal requestDelete(string path)
    signal requestNewNote()
    signal message(string text)
    signal undoableMessage(string text)
    signal linkActivated(string link)
    signal toggleLinks()
    property bool linksShown: false

    // ---------------------------------------------------------- outline
    property var headings: []
    property int pendingHeading: -1
    property int activeHeading: -1

    function updateOutline() {
        headings = path === "" ? [] : NoteStore.outline(area.text)
        const st = NoteStore.taskStats(path === "" ? "" : area.text)
        tasksDone = st.done
        tasksTotal = st.total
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
        if (mode !== "edit" && mode !== "split") {
            // unfold any folded ancestor so the heading is visible
            let minLevel = headings[i].level
            const f = folded.slice()
            for (let j = i - 1; j >= 0 && minLevel > 1; --j) {
                if (headings[j].level < minLevel) {
                    minLevel = headings[j].level
                    const k = headings[j].level + "|" + headings[j].text.trim()
                    const at = f.indexOf(k)
                    if (at >= 0) f.splice(at, 1)
                }
            }
            if (f.length !== folded.length) {
                folded = f
                saveFolds()
                if (mode === "read") pendingHeading = i   // scroll once the preview has re-rendered
                else Qt.callLater(() => goToHeading(i))
            } else if (mode === "read") {
                Qt.callLater(() => preview.scrollToHeading(i))
            }
        }
        activeHeading = i
    }
    function goToHeadingText(t) {
        const norm = s => s.toLowerCase().replace(/[\s#*_`~:;.,!?()\[\]{}"'-]+/g, " ").trim()
        const want = norm(t)
        for (let i = 0; i < headings.length; ++i)
            if (norm(headings[i].text) === want) { goToHeading(i); return true }
        return false
    }
    Timer { id: outlineTimer; interval: 300; onTriggered: { ed.updateOutline(); if (ed.mode === "live") hl.applyFolds() } }
    Timer { id: foldTimer; interval: 150; onTriggered: if (ed.mode === "live") hl.applyFolds() }
    Timer { id: decoTimer; interval: 30; onTriggered: ed.updateOverlays() }
    Timer { id: spellTimer; interval: 60; onTriggered: ed.updateOverlays() }
    // Checkboxes, bullets, spelling marks and so on are only made for the lines
    // on screen and a screenful either side; long notes have thousands.
    OverlayModel { id: decoModel }
    OverlayModel { id: spellModel }
    property real coveredFrom: 0
    property real coveredTo: 0
    function updateOverlays() {
        const h = flick.height, top = flick.contentY - area.y
        coveredFrom = top - h
        coveredTo = top + 2 * h
        const from = area.positionAt(0, coveredFrom), to = area.positionAt(area.width, coveredTo)
        decos = mode === "live" && path !== "" ? hl.decorations(from, to) : []
        decoModel.setItems(decos)
        spellModel.setItems(hl.misspellings(from, to))
        bumpLayout()
    }
    function clearOverlays() { decos = []; decoModel.setItems([]); spellModel.setItems([]) }
    // scrolled close to the edge of what's covered
    function checkOverlays() {
        const h = flick.height, top = flick.contentY - area.y
        if ((top - h * 0.4 < coveredFrom && coveredFrom > 0) || (top + h * 1.4 > coveredTo && coveredTo < area.height))
            updateOverlays()
    }
    Connections {
        target: preview.flick
        function onContentYChanged() { if (ed.mode === "read") ed.updateActiveHeading() }
    }

    // ------------------------------------------------------------- find
    property var findHits: []        // [{start, length, replacement}]
    property int findIndex: -1
    property string findError: ""
    property bool findCase: NoteStore.setting("findCase", false)
    property bool findWord: NoteStore.setting("findWord", false)
    property bool findRegex: NoteStore.setting("findRegex", false)
    property bool replaceOpen: false
    onFindCaseChanged: { NoteStore.setSetting("findCase", findCase); if (findBar.visible) runFind(0, true) }
    onFindWordChanged: { NoteStore.setSetting("findWord", findWord); if (findBar.visible) runFind(0, true) }
    onFindRegexChanged: { NoteStore.setSetting("findRegex", findRegex); if (findBar.visible) runFind(0, true) }

    function findOptions() { return { caseSensitive: findCase, wholeWord: findWord, regex: findRegex } }

    function openFind(query, withReplace) {
        findBar.visible = true
        replaceOpen = !!withReplace && mode !== "read"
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
        replaceOpen = false
        findHits = []
        findIndex = -1
        focusBody()
    }
    function runFind(step, fromCursor) {
        const q = findField.text
        const reading = mode === "read"
        const res = q === "" ? { hits: [] }
                             : NoteStore.matchText(reading ? preview.plainText() : area.text, q, findOptions(),
                                                   replaceOpen ? replaceField.text : undefined)
        findError = res.error || ""
        const hits = res.hits
        findHits = hits
        if (hits.length === 0) { findIndex = -1; return }
        if (fromCursor) {
            const from = reading ? 0 : area.selectionStart
            let i = hits.findIndex(h => h.start >= from)
            findIndex = i < 0 ? 0 : i
        } else {
            findIndex = (findIndex + step + hits.length) % hits.length
        }
        const h = hits[findIndex]
        if (reading) {
            preview.selectRange(h.start, h.start + h.length)
        } else {
            area.select(h.start, h.start + h.length)
            flick.ensureVisible(area.positionToRectangle(h.start))
        }
    }
    function replaceCurrent() {
        if (mode === "read" || findIndex < 0) return
        const h = findHits[findIndex]
        // the match must still be what's selected (the text may have changed)
        if (area.selectionStart !== h.start || area.selectionEnd !== h.start + h.length) { runFind(0, true); return }
        const after = hl.replaceRanges([h], area.cursorPosition)
        area.cursorPosition = after
        runFind(0, true)
    }
    function replaceAll() {
        if (mode === "read") return
        runFind(0, true)
        const n = findHits.length
        if (n === 0) return
        const after = hl.replaceRanges(findHits, area.cursorPosition)
        area.cursorPosition = Math.max(0, Math.min(after, area.length))
        runFind(0, true)
        message(n === 1 ? qsTr("Replaced 1 match") : qsTr("Replaced %1 matches").arg(n))
    }

    // open the folded sections around a position, so it can be shown
    property int pendingTask: -1
    function unfoldAround(pos) {
        if (hideDone) {
            const from = area.text.lastIndexOf("\n", pos - 1) + 1
            if (hl.isDoneHidden(pos) || /^\s*(>\s?)*([-*+]|\d+[.)])\s+\[[xX]\]/.test(area.text.substring(from, from + 200))) setHideDone(false)
        }
        const f = folded.slice()
        let level = 7
        for (let i = headings.length - 1; i >= 0; --i) {
            const h = headings[i]
            if (h.pos > pos || h.level >= level) continue
            level = h.level
            const at = f.indexOf(h.level + "|" + h.text.trim())
            if (at >= 0) f.splice(at, 1)
        }
        if (f.length === folded.length) return false
        folded = f
        saveFolds()
        return true
    }
    // jump to the nth task of the note
    function revealTask(ordinal) {
        const pos = NoteStore.taskCharPos(area.text, ordinal)
        if (pos < 0) return
        const opened = unfoldAround(pos)
        if (mode === "read") {
            if (opened) pendingTask = ordinal   // once the reading view has redrawn
            preview.scrollToTask(ordinal)
            return
        }
        const go = () => {
            let end = area.text.indexOf("\n", pos)
            if (end < 0) end = area.length
            area.cursorPosition = end
            const r = area.positionToRectangle(pos)
            flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, area.y + r.y - flick.height / 3))
            focusBody()
        }
        if (opened) Qt.callLater(go); else go()
    }

    // jump to a search result: select it in the editor, or the same occurrence in the reading view
    function revealMatch(start, length) {
        if (mode !== "read" && unfoldAround(start)) { Qt.callLater(() => revealMatch(start, length)); return }
        if (mode !== "read") {
            area.select(start, Math.min(area.length, start + length))
            flick.ensureVisible(area.positionToRectangle(start))
            focusBody()
            return
        }
        const src = area.text
        const needle = src.substr(start, length).toLowerCase()
        if (needle === "") return
        let k = 0
        for (let i = src.toLowerCase().indexOf(needle); i >= 0 && i < start; i = src.toLowerCase().indexOf(needle, i + 1)) ++k
        const shown = preview.plainText().toLowerCase()
        let at = -1
        for (let i = shown.indexOf(needle), n = 0; i >= 0; i = shown.indexOf(needle, i + 1), ++n) {
            at = i
            if (n === k) break
        }
        if (at >= 0) preview.selectRange(at, at + needle.length)
    }

    // ------------------------------------------------------ autocomplete
    property bool acActive: false
    property int acStart: 0
    property string acQuery: ""
    property var acItems: []
    property int acIndex: 0
    property bool acDates: false        // choosing a due date instead of a note

    function updateAutocomplete() {
        if (loading || !area.activeFocus || area.selectionStart !== area.selectionEnd) { acActive = false; return }
        const pos = area.cursorPosition
        const before = hl.lineBefore(pos)       // not area.text: that copies the whole note
        const ls = pos - before.length
        // "@…" in a task: a due date
        const at = /^\s*(?:>\s?)*(?:[-*+]|\d+[.)])\s+\[[ xX]\]\s(?:.*\s)?@([^@{]{0,20})$/.exec(before)
        if (at) {
            const found = NoteStore.dueSuggestions(at[1])
            if (found.length > 0 && !(found.length === 1 && found[0].iso === at[1].trim())) {
                acStart = ls + before.length - at[1].length
                acQuery = at[1]
                acItems = found
                acIndex = 0
                acDates = true
                acActive = true
                return
            }
        }
        acDates = false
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
        if (acDates) {
            const from = acStart, to = area.cursorPosition
            const space = /^\s/.test(area.text.charAt(to)) && area.text.charAt(to) !== "\n" ? "" : " "
            acActive = false
            const after = from + item.iso.length + 1
            applyEdit({ start: from, length: to - from, replacement: item.iso + space, selStart: after, selEnd: after })
            return
        }
        const linkText = item ? NoteStore.linkTextFor(item.path, path) : acQuery
        if (linkText === "") { acActive = false; return }
        const end = area.cursorPosition
        const closed = area.text.substr(end, 2) === "]]" ? 2 : 0
        const after = acStart + linkText.length + 2
        acActive = false
        applyEdit({ start: acStart, length: end - acStart + closed, replacement: linkText + "]]", selStart: after, selEnd: after })
    }

    function setMode(m) {
        if (m === mode) return
        mode = m
        NoteStore.setSetting("viewMode", m)
        if (m === "edit" || m === "live") {
            Prefs.editMode = m
        }
        if (m === "read" || m === "split") previewText = area.text
        if (m === "live") { refreshDecos(); Qt.callLater(updateActive) }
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
        if (p === path) { focusBody(); return }
        if (path !== "") {
            save()
            cursorMemory[path] = area.cursorPosition
            scrollMemory[path] = flick.contentY
        }
        loading = true
        clearOverlays()           // they belong to the previous note
        activeFirst = activeLast = -1
        path = p
        area.text = NoteStore.readNote(p)
        savedText = area.text
        const c = cursorMemory[p]
        area.cursorPosition = (c !== undefined && c <= area.length) ? c : 0
        flick.contentY = 0
        preview.flick.contentY = 0
        const sy = scrollMemory[p]
        if (sy !== undefined) Qt.callLater(() => { if (path === p) flick.contentY = Math.min(sy, Math.max(0, flick.contentHeight - flick.height)) })
        previewText = area.text
        loading = false
        dirty = false
        NoteStore.setOpenNote(p)
        NoteStore.setSetting("lastNote", p)
        NoteStore.addRecent(p)
        updateStats()
        updateOutline()
        loadFolds()
        const hd = NoteStore.setting(hideDoneKey(), false)
        hideDone = hd === true || hd === "true"
        hl.applyFolds()
        refreshDecos()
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
        clearOverlays()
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
    // start typing at a position; for a note that was just created
    function placeCursor(pos) {
        area.cursorPosition = Math.max(0, Math.min(area.length, pos))
        area.forceActiveFocus()
        flick.ensureVisible(area.positionToRectangle(area.cursorPosition))
    }
    // replaces the selection with a filled-in template
    function insertTemplate(t) {
        const s = area.selectionStart
        let text = t.text, caret = s + t.cursor
        // front matter only means something at the very top
        const front = text.match(/^---\n[\s\S]*?\n---\n/)
        if (front && s > 0) {
            text = text.substring(front[0].length)
            caret = Math.max(s, caret - front[0].length)
        }
        applyEdit({ start: s, length: area.selectionEnd - s, replacement: text, selStart: caret, selEnd: caret })
        area.forceActiveFocus()
    }
    readonly property alias noteText: area.text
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
        const st = NoteStore.textStats(area.text)
        words = st.words
        chars = st.chars
        charsNoSpaces = st.charsNoSpaces
        minutes = st.minutes
        updateSelectionStats()
    }
    function updateSelectionStats() {
        selectedWords = area.selectedText.length > 0 ? NoteStore.textStats(area.selectedText).words : 0
    }

    function commitTitle() {
        if (path === "") return
        const current = NoteStore.baseName(path)
        const t = title.text.trim()
        if (t === current) return
        if (NoteStore.rename(path, t) === "")
            title.text = current
    }

    onPathChanged: {
        title.text = path === "" ? "" : NoteStore.baseName(path)
        loadGoal()
    }

    Timer { id: saveTimer; interval: 700; onTriggered: ed.save() }
    Timer { id: statsTimer; interval: 250; onTriggered: ed.updateStats() }
    Timer { id: selectionStatsTimer; interval: 120; onTriggered: ed.updateSelectionStats() }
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
            let pos = area.cursorPosition
            const before = area.text, now = NoteStore.readNote(p)
            // lines added or removed above the caret move it along
            let same = 0
            const max = Math.min(before.length, now.length)
            while (same < max && before[same] === now[same]) ++same
            if (same < pos) pos = Math.max(same, pos + now.length - before.length)
            ed.loading = true
            area.text = now
            ed.savedText = area.text
            hl.applyFolds() // new text: folded sections need hiding again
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
            tooltip: (ed.sidebarShown ? qsTr("Hide sidebar") : qsTr("Show sidebar")) + Keymap.hints.sidebar
            checked: !ed.sidebarShown
            onClicked: ed.toggleSidebar()
        }

        TabStrip {
            Layout.fillWidth: true
            Layout.leftMargin: 4
            Layout.rightMargin: 8
            Layout.preferredHeight: 40
            tabs: ed.tabs
            current: ed.currentTab
            onActivate: (i) => ed.tabActivated(i)
            onCloseTab: (i) => ed.tabClosed(i)
            onNewTab: ed.newTabRequested()
        }

        ModeSwitch {
            visible: ed.showNote
            Layout.rightMargin: 8
            current: ed.mode
            onPicked: (key) => ed.setMode(key)
        }

        Icon {
            visible: ed.showNote && (NoteStore.pinned, NoteStore.isPinned(ed.path))
            name: "pin"
            size: 16
            color: Theme.orange
            Layout.rightMargin: 6
        }

        IconButton {
            visible: ed.showNote && (ed.tasksTotal > 0 || ed.hideDone)
            icon: "hideDone"
            checked: ed.hideDone
            tooltip: (ed.hideDone ? qsTr("Show %1 finished tasks").arg(ed.tasksDone) : qsTr("Hide finished tasks")) + Keymap.hints.hideDone
            onClicked: ed.setHideDone(!ed.hideDone)
        }

        IconButton {
            visible: ed.showNote
            icon: "panelRight"
            checked: ed.linksShown
            tooltip: (ed.linksShown ? qsTr("Hide links") : qsTr("Show links")) + Keymap.hints.links
            onClicked: ed.toggleLinks()
        }

        // save state chip
        Rectangle {
            visible: ed.showNote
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
                    visible: ed.width > 820
                    text: ed.dirty ? qsTr("Editing") : qsTr("Saved")
                    color: Theme.fgDim
                    font.pixelSize: 12
                }
            }
        }

        IconButton {
            visible: ed.showNote
            icon: "more"
            tooltip: qsTr("More")
            onClicked: moreMenu.popup(this, 0, height + 4)
        }
    }

    MMenu {
        id: calloutMenu
        property string current
        Instantiator {
            model: TextTools.calloutTypes()
            delegate: MAction {
                required property var modelData
                text: modelData.label
                iconName: modelData.icon
                iconColor: modelData.color
                onTriggered: ed.setCallout(modelData.name)
            }
            onObjectAdded: (i, action) => calloutMenu.insertAction(i, action)
            onObjectRemoved: (i, action) => calloutMenu.removeAction(action)
        }
        MAction { text: qsTr("Plain quote"); iconName: "undo"; hidden: calloutMenu.current === ""; onTriggered: ed.setCallout("") }
    }

    MMenu {
        id: taskMenu
        property int heading: -1
        readonly property var head: heading >= 0 && heading < ed.headings.length ? ed.headings[heading] : ({ done: 0, total: 0 })
        MAction { text: qsTr("Tick the whole section"); iconName: "task"; hidden: taskMenu.head.done >= taskMenu.head.total; onTriggered: ed.setAllTasks(taskMenu.heading, true) }
        MAction { text: qsTr("Untick the whole section"); iconName: "undo"; hidden: !(taskMenu.head.done > 0); onTriggered: ed.setAllTasks(taskMenu.heading, false) }
        MenuSeparator { contentItem: Rectangle { implicitHeight: 1; color: Theme.outline } }
        MAction { text: ed.hideDone ? qsTr("Show finished tasks") : qsTr("Hide finished tasks"); iconName: "hideDone"; onTriggered: ed.setHideDone(!ed.hideDone) }
    }

    MMenu {
        id: moreMenu
        MAction {
            text: (NoteStore.pinned, NoteStore.isPinned(ed.path)) ? qsTr("Unpin") : qsTr("Pin")
            iconName: "pin"
            onTriggered: NoteStore.togglePin(ed.path)
        }
        MAction { text: qsTr("Rename"); iconName: "pencil"; onTriggered: ed.focusTitle() }
        MAction { text: qsTr("Move to…"); iconName: "folderMove"; hidden: !NoteStore.isInside(ed.path); onTriggered: ed.appShortcut("move") }
        MAction { text: qsTr("Note history"); iconName: "history"; onTriggered: ed.appShortcut("history") }
        MAction { text: qsTr("Export…"); iconName: "export"; onTriggered: ed.appShortcut("export") }
        MAction { text: qsTr("Collapse all headings"); iconName: "foldAll"; onTriggered: ed.foldAll() }
        MAction { text: qsTr("Expand all headings"); iconName: "chevronDown"; hidden: ed.folded.length === 0; onTriggered: ed.unfoldAll() }
        MAction { text: qsTr("Formatting cheatsheet"); iconName: "help"; onTriggered: ed.showCheatsheet() }
        MAction { text: qsTr("Settings"); iconName: "gear"; onTriggered: ed.appShortcut("settings") }
        MAction { text: qsTr("Show in file manager"); iconName: "external"; onTriggered: NoteStore.showInFileManager(ed.path) }
        MenuSeparator { contentItem: Rectangle { implicitHeight: 1; color: Theme.outline } }
        MAction { text: qsTr("Move to trash"); iconName: "trash"; danger: true; onTriggered: ed.requestDelete(ed.path) }
    }

    // ---------------------------------------------------------- breadcrumb
    Text {
        id: crumb
        visible: ed.showNote
        anchors.top: toolbar.bottom
        anchors.topMargin: 14
        x: title.x + 4
        width: title.width - 8
        text: {
            if (ed.path !== "" && NoteStore.isExternal(ed.path))
                return NoteStore.folderLabel(ed.path).split("/").filter(x => x !== "").join("  ›  ")
            const rel = ed.path === "" ? "" : NoteStore.relativeFolder(ed.path)
            return rel === "" ? qsTr("Notes") : qsTr("Notes") + "  ›  " + rel.split("/").join("  ›  ")
        }
        elide: Text.ElideMiddle
        color: Theme.muted
        font.pixelSize: 12
    }

    // --------------------------------------------------------------- title
    TextField {
        id: title
        visible: ed.showNote
        anchors.top: crumb.bottom
        anchors.topMargin: 2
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
        WheelScroll { view: flick; parent: flick }
        visible: ed.showNote && ed.mode !== "read"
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

        onContentYChanged: { LinkHover.dismiss(); ed.checkOverlays() }
        onHeightChanged: ed.refreshDecos()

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
            onSelectedTextChanged: selectionStatsTimer.restart()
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
            font.pixelSize: Prefs.fontSize
            padding: 0
            topPadding: 8
            bottomPadding: 8
            persistentSelection: true
            selectByMouse: true
            background: null

            // TextEdit positions its own cursor item from a cached rectangle that
            // doesn't follow live-preview re-layouts, so we draw the caret ourselves.
            cursorDelegate: Item { width: 0; height: 0 }
            Rectangle {
                id: caret
                readonly property rect cr: (ed.layoutRev, area.cursorPosition, area.positionToRectangle(area.cursorPosition))
                x: cr.x
                y: cr.y
                width: 2
                height: cr.height
                radius: 1
                z: 6
                color: Theme.blue
                property bool blinkOn: true
                visible: area.cursorVisible && blinkOn && area.selectionStart === area.selectionEnd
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
                id: hl
                textDocument: area.textDocument
                baseFontSize: area.font.pixelSize
                livePreview: ed.mode === "live"
                notePath: ed.path
                contentWidth: area.width
                folded: ed.folded
                hideDone: ed.hideDone
                onLayoutChanged: { ed.bumpLayout(); ed.refreshDecos() }
                onSpellingChanged: spellTimer.restart()
            }

            onContentHeightChanged: ed.bumpLayout()
            onWidthChanged: { ed.bumpLayout(); ed.refreshDecos() }

            // ---- spelling: a red squiggle under each misspelled word
            Repeater {
                model: ed.showNote && ed.editing ? spellModel : null
                delegate: Shape {
                    id: squiggle
                    required property var overlay
                    readonly property var modelData: overlay
                    readonly property rect a: (ed.layoutRev, modelData.pos + modelData.length <= area.length
                                               ? area.positionToRectangle(modelData.pos) : Qt.rect(0, -1000, 0, 0))
                    readonly property rect b: (ed.layoutRev, modelData.pos + modelData.length <= area.length
                                               ? area.positionToRectangle(modelData.pos + modelData.length) : Qt.rect(0, -1000, 0, 0))
                    // a word wrapped onto two lines: mark the first part
                    readonly property real w: Math.abs(b.y - a.y) < 1 ? b.x - a.x : area.width - a.x
                    visible: w > 2 && a.y > -1000
                    x: a.x
                    y: a.y + a.height - 3
                    width: w
                    height: 4
                    z: 4
                    ShapePath {
                        strokeColor: Theme.red
                        strokeWidth: 1.2
                        fillColor: "transparent"
                        capStyle: ShapePath.RoundCap
                        joinStyle: ShapePath.RoundJoin
                        PathSvg {
                            path: {
                                // zigzag with a 4 px period
                                let d = "M 0 2.5"
                                for (let x = 2; x <= squiggle.w; x += 2)
                                    d += " L " + x + " " + ((x / 2) % 2 === 1 ? 0.8 : 2.8)
                                return d
                            }
                        }
                    }
                }
            }

            // ---- callouts: a card behind the lines, icon and arrow on top
            CalloutCards {
                z: -1
                visible: ed.mode === "live" && ed.showNote
                view: area; callouts: ed.callouts; layoutRev: ed.layoutRev
                padTop: 7; padBottom: 7
            }
            CalloutCards {
                z: 5
                front: true
                iconMenu: true
                visible: ed.mode === "live" && ed.showNote
                view: area; callouts: ed.callouts; layoutRev: ed.layoutRev
                padTop: 7; padBottom: 7
                activeFirst: ed.activeFirst; activeLast: ed.activeLast
                pixelSize: Prefs.fontSize
                onToggle: (key) => ed.toggleFold(key)
                onIconClicked: (pos, anchor) => { area.cursorPosition = pos; ed.pickCallout(anchor) }
            }

            // ---- live preview overlays: checkboxes, bullets, quote bars, rules, images, fold arrows
            Repeater {
                model: ed.mode === "live" && ed.showNote ? decoModel : null
                delegate: Item {
                    id: deco
                    required property var overlay
                    readonly property var modelData: overlay
                    readonly property rect r: (ed.layoutRev, modelData.pos <= area.length ? area.positionToRectangle(modelData.pos) : Qt.rect(0, -1000, 0, 0))
                    readonly property bool lineActive: modelData.block >= ed.activeFirst && modelData.block <= ed.activeLast
                    readonly property string kind: modelData.type
                    x: 0; y: 0; width: 0; height: 0
                    z: 5

                    // checkbox
                    Rectangle {
                        visible: deco.kind === "task" && !deco.lineActive
                        x: deco.r.x + 1
                        y: deco.r.y + (deco.r.height - height) / 2
                        width: 17; height: 17
                        radius: deco.modelData.checked ? 6 : 5
                        color: deco.modelData.checked ? Theme.blue : (boxMouse.containsMouse ? Theme.surfaceHi2 : "transparent")
                        border.width: deco.modelData.checked ? 0 : 1.6
                        border.color: boxMouse.containsMouse ? Theme.blue : Theme.textMuted
                        Behavior on color { ColorAnimation { duration: 120 } }
                        Icon {
                            anchors.centerIn: parent
                            visible: deco.modelData.checked === true
                            name: "check"
                            size: 14
                            strokeWidth: 2.6
                            color: Theme.onAccent
                        }
                        MouseArea {
                            id: boxMouse
                            anchors.fill: parent
                            anchors.margins: -3
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: ed.toggleCharAt(deco.modelData.boxPos)
                        }
                    }
                    // due date
                    Loader {
                        active: deco.kind === "due"
                        visible: !deco.lineActive
                        x: deco.r.x + 1
                        y: deco.r.y + (deco.r.height - height) / 2
                        sourceComponent: DueChip {
                            width: deco.modelData.w - 3
                            label: deco.modelData.label
                            state_: deco.modelData.state
                            fontSize: Math.max(11, Math.floor(Prefs.fontSize * 0.8 + 0.5))
                            onClicked: {
                                const p = deco.modelData.pos   // the chip can be gone by the time a day is chosen
                                ed.pickDue(this, Qt.rect(0, 0, width, height), deco.modelData.iso, (iso) => {
                                    const e = TextTools.setDue(area.text, p, p, iso)
                                    if (e.start !== undefined) hl.replaceRanges([e], area.cursorPosition)
                                })
                            }
                        }
                    }
                    // bullet
                    Rectangle {
                        visible: deco.kind === "bullet" && !deco.lineActive
                        x: deco.r.x + 4
                        y: deco.r.y + deco.r.height / 2 - 3
                        width: 6; height: 6; radius: 3
                        color: Theme.blue
                        opacity: 0.8
                    }
                    // quote bar
                    Rectangle {
                        visible: deco.kind === "quote" && !deco.lineActive
                        x: deco.r.x + 2
                        y: deco.r.y
                        width: 3
                        height: deco.r.height
                        radius: 1.5
                        color: Theme.purple
                    }
                    // horizontal rule
                    Rectangle {
                        visible: deco.kind === "hr" && !deco.lineActive
                        x: 0
                        y: deco.r.y + deco.r.height / 2
                        width: area.width
                        height: 1
                        color: Theme.outline
                    }
                    // image
                    Image {
                        visible: deco.kind === "image" && !deco.lineActive
                        x: deco.r.x
                        y: deco.r.y + (deco.r.height - height) / 2
                        width: deco.modelData.w || 0
                        height: deco.modelData.h || 0
                        source: deco.kind === "image" ? deco.modelData.src : ""
                        asynchronous: true
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        mipmap: true
                    }
                    // embedded note
                    Loader {
                        active: deco.kind === "embed"
                        visible: !deco.lineActive
                        x: deco.r.x
                        y: deco.r.y + (deco.r.height - (item ? item.height : 0)) / 2
                        width: area.width - deco.r.x
                        sourceComponent: EmbedCard {
                            width: area.width - deco.r.x
                            target: deco.modelData.target
                            notePath: ed.path
                            onContentHeightChanged: if (contentHeight > 0) hl.setEmbedHeight(target, Math.ceil(contentHeight))
                            onLinkActivated: (link) => ed.linkActivated(link)
                            onClicked: {
                                area.cursorPosition = deco.modelData.pos
                                area.forceActiveFocus()
                            }
                        }
                    }
                    // checklist progress after the heading
                    ProgressBadge {
                        readonly property var head: deco.kind === "heading" ? ed.headings.find(h => h.pos === deco.modelData.pos) : undefined
                        readonly property rect end: {
                            ed.layoutRev
                            if (!head || deco.modelData.pos > area.length) return Qt.rect(0, 0, 0, 0)
                            return area.positionToRectangle(hl.lineEnd(deco.modelData.pos))
                        }
                        visible: Prefs.showProgress && total > 0
                        done: head ? head.done || 0 : 0
                        total: head ? head.total || 0 : 0
                        fontSize: Math.max(11, Prefs.fontSize - 3)
                        x: Math.min(end.x + 14, area.width - width)
                        y: end.y + (end.height - height) / 2 + 1
                        clickable: visible
                        onClicked: { taskMenu.heading = ed.headings.findIndex(h => h.pos === deco.modelData.pos); taskMenu.popup(this, 0, height + 6) }
                    }
                    // fold arrow in the left margin
                    Item {
                        visible: deco.kind === "heading"
                        x: deco.r.x - 30
                        y: deco.r.y + (deco.r.height - 24) / 2
                        width: 24; height: 24
                        opacity: deco.modelData.folded || foldMouse.containsMouse ? 1 : 0.45
                        Rectangle {
                            anchors.fill: parent
                            radius: 12
                            color: foldMouse.containsMouse ? Theme.surfaceHi2 : "transparent"
                        }
                        Icon {
                            anchors.centerIn: parent
                            name: "chevron"
                            size: 16
                            strokeWidth: 2.2
                            rotation: deco.modelData.folded ? 0 : 90
                            color: deco.modelData.folded ? Theme.blue : Theme.muted
                            Behavior on rotation { NumberAnimation { duration: 160 } }
                        }
                        MouseArea {
                            id: foldMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: ed.toggleFold(deco.modelData.key)
                        }
                    }
                }
            }

            // live preview: a plain click on a rendered link follows it
            HoverHandler {
                onPointChanged: {
                    const p = point.position
                    if (!hovered || LinkHover.covered(area, p)) return
                    const pos = area.positionAt(p.x, p.y)
                    const r = area.positionToRectangle(pos)
                    // an embedded note or image has its own card over the line
                    if (ed.mode === "live") {
                        const blk = hl.blockAt(pos)
                        if (ed.decos.some(d => (d.type === "embed" || d.type === "image") && d.block === blk)) return
                    }
                    if (!ed.onText(p, pos)) { LinkHover.leave(); return }
                    LinkHover.track(area, r, NoteStore.linkAt(area.text, pos), ed.path, point.modifiers)
                }
                onHoveredChanged: if (!hovered) LinkHover.leave()
            }

            TapHandler {
                id: liveTap
                enabled: ed.mode === "live"
                acceptedModifiers: Qt.NoModifier
                acceptedButtons: Qt.LeftButton
                gesturePolicy: TapHandler.DragThreshold
                onPressedChanged: {
                    if (!pressed) return
                    LinkHover.dismiss()
                    ed.pendingLink = ""
                    const p = liveTap.point.position
                    const pos = area.positionAt(p.x, p.y)
                    if (!ed.onText(p, pos)) return   // the empty space beside a link isn't the link
                    const blk = hl.blockAt(pos)
                    if (blk >= ed.activeFirst && blk <= ed.activeLast) return   // editing this line
                    // embeds (images) aren't followed on a plain click: it just edits that line
                    if (ed.decos.some(d => d.type === "image" && d.block === blk)) return
                    let link = NoteStore.linkAt(area.text, pos)
                    if (link === "") {
                        const tag = NoteStore.tagAt(area.text, pos)
                        if (tag !== "") link = "tag:" + tag
                    }
                    ed.pendingLink = link
                }
                onTapped: {
                    if (ed.pendingLink !== "") {
                        const l = ed.pendingLink
                        ed.pendingLink = ""
                        ed.linkActivated(l)
                    }
                }
            }

            onCursorRectangleChanged: if (activeFocus) flick.ensureVisible(cursorRectangle)
            property int lastCaret: 0
            onCursorPositionChanged: {
                // finished tasks that are hidden: step over them
                if (ed.hideDone && ed.mode === "live" && !ed.loading) {
                    const to = selectionStart === selectionEnd ? hl.skipDone(cursorPosition, cursorPosition >= lastCaret) : -1
                    if (to >= 0) { cursorPosition = to; return }
                    foldTimer.restart()     // a line that was being edited can hide now
                }
                lastCaret = cursorPosition
                hl.setCaret(cursorPosition)
                Qt.callLater(ed.updateAutocomplete)
                ed.updateActiveHeading()
                if (ed.mode === "live") {
                    // moving into a folded section opens it
                    const k = hl.foldHiding(cursorPosition)
                    if (k !== "") ed.toggleFold(k)
                    Qt.callLater(ed.updateActive)
                }
            }
            onSelectionStartChanged: if (ed.mode === "live") Qt.callLater(ed.updateActive)
            onSelectionEndChanged: if (ed.mode === "live") Qt.callLater(ed.updateActive)
            onActiveFocusChanged: {
                if (!activeFocus) ed.acActive = false
                Qt.callLater(ed.updateActive)
            }

            onTextChanged: {
                LinkHover.dismiss()
                // even without new mistakes: the marked words may have moved, or belong to the previous note
                spellTimer.restart()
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
                if (ed.previewShown) previewTimer.restart()
                if (ed.mode === "live") ed.refreshDecos()
            }

            // styled right-click menu (also suppresses newer Qt's default one)
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.RightButton
                onPressed: (mouse) => {
                    LinkHover.dismiss()
                    area.forceActiveFocus()
                    const pos = area.positionAt(mouse.x, mouse.y)
                    editorMenu.spell = hl.misspelledAt(pos)
                    editorMenu.suggestions = editorMenu.spell.word ? SpellChecker.suggestions(editorMenu.spell.word, 5) : []
                    const inSel = area.selectionStart !== area.selectionEnd
                                  && pos >= area.selectionStart && pos <= area.selectionEnd
                    if (!inSel) area.cursorPosition = pos
                    let link = NoteStore.linkAt(area.text, pos)
                    if (link === "") {
                        const tag = NoteStore.tagAt(area.text, pos)
                        if (tag !== "") link = "tag:" + tag
                    }
                    editorMenu.link = link
                    editorMenu.onTable = ed.inTable()
                    editorMenu.onTask = ed.canEdit && ed.onTask()
                    editorMenu.popup()
                }
            }

            // drop files (images etc.) to attach them
            DropArea {
                anchors.fill: parent
                onEntered: (drag) => { drag.accepted = drag.hasUrls }
                onDropped: (drop) => {
                    if (!drop.hasUrls) return
                    const t = NoteStore.importFiles(drop.urls, ed.path)
                    if (t === "") return
                    const pos = area.positionAt(drop.x, drop.y)
                    area.insert(pos, t)
                    area.cursorPosition = pos + t.length
                    area.forceActiveFocus()
                    drop.accept()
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
                if (m && m[3] !== undefined) {   // numbered: the items below count on from it
                    ed.applyEdit(TextTools.insertRenumbered(text, pos, ins))
                    return true
                }
                insert(pos, ins)
                cursorPosition = pos + ins.length
                return true
            }

            function isListLine(pos) {
                const ls = lineStart(pos)
                return /^\s*([-*+]|\d+[.)]) /.test(text.substring(ls, lineEnd(pos)))
            }

            function indent() {
                if (ed.applyEdit(TextTools.tableMove(text, cursorPosition, "next"))) return
                if (ed.applyEdit(TextTools.indent(text, selectionStart, selectionEnd, false))) return
                if (isListLine(selectionStart)) return       // already as deep as it can go
                const s = selectionStart
                if (selectionStart !== selectionEnd) remove(selectionStart, selectionEnd)
                insert(s, "    ")
                cursorPosition = s + 4
            }

            function outdent() {
                if (ed.applyEdit(TextTools.tableMove(text, cursorPosition, "prev"))) return
                ed.applyEdit(TextTools.indent(text, selectionStart, selectionEnd, true))
            }

            function wrapSelection(marker) {
                const s = selectionStart, e = selectionEnd
                ed.applyEdit({ start: s, length: e - s, replacement: marker + text.substring(s, e) + marker,
                               selStart: s + marker.length, selEnd: e + marker.length })
            }

            function toggleTask() {
                if (getText(selectionStart, selectionEnd).indexOf("\n") >= 0) {
                    ed.applyEdit(TextTools.toggleTasks(text, selectionStart, selectionEnd))
                    return
                }
                const pos = cursorPosition
                const ls = lineStart(pos)
                const line = text.substring(ls, lineEnd(pos))
                let m = /^(\s*(?:[-*+]|\d+[.)]) )\[( |x|X)\]/.exec(line)
                if (m) {
                    const at = ls + m[1].length + 1
                    ed.applyEdit({ start: at, length: 1, replacement: m[2] === " " ? "x" : " ", selStart: pos, selEnd: pos })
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
                if (ed.handleAppKey(event, true)) return
                if (!ed.canEdit) { event.accepted = true; return }     // hidden: nothing may change it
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
                // images / files on the clipboard become attachments, web pages Markdown
                if ((ctrl && !shift && event.key === Qt.Key_V) || (shift && event.key === Qt.Key_Insert)) {
                    if (ed.pasteSmart()) { event.accepted = true; return }
                }
                // auto-close wiki links: typing the second [ adds ]]
                if (event.text === "[" && !ctrl && selectionStart === selectionEnd
                        && text.charAt(cursorPosition - 1) === "[" && text.substr(cursorPosition, 2) !== "]]"
                        && Prefs.autoPairLinks) {
                    const p = cursorPosition
                    insert(p, "[]]")
                    cursorPosition = p + 1
                    event.accepted = true
                    return
                }
                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                    if (ctrl) event.accepted = true
                    else if (!shift && selectionStart === selectionEnd
                             && text.substring(lineStart(cursorPosition), cursorPosition).trim() !== ""
                             && ed.applyEdit(TextTools.tableMove(text, cursorPosition, "down"))) event.accepted = true
                    else if (!shift && handleReturn()) event.accepted = true
                } else if (event.key === Qt.Key_Tab && !ctrl) {
                    indent(); event.accepted = true
                } else if (event.key === Qt.Key_Backtab) {
                    outdent(); event.accepted = true
                } else if (ctrl && event.key === Qt.Key_Up && cursorPosition === 0) {
                    title.forceActiveFocus(); event.accepted = true
                }
            }
        }
    }

    Rectangle {
        visible: ed.showNote && ed.mode === "split"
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
        visible: ed.showNote && ed.previewShown
        anchors.top: flick.top
        anchors.bottom: flick.bottom
        x: ed.mode === "split" ? flick.width + 1 : 0
        width: ed.mode === "split" ? ed.width - flick.width - 1 : ed.width
        maxTextWidth: ed.maxTextWidth
        markdown: ed.previewShown ? ed.previewText : ""
        notePath: ed.path
        onLinkActivated: (link) => ed.linkActivated(link)
        onToggleTask: (ordinal) => ed.toggleTaskAt(ordinal)
        folded: ed.folded
        hideDone: ed.hideDone
        onSectionMenu: (heading, anchor) => { taskMenu.heading = heading; taskMenu.popup(anchor, 0, anchor.height + 6) }
        headings: ed.headings
        keyHandler: (event) => ed.handleAppKey(event)
        onToggleFold: (key) => ed.toggleFold(key)
        onRendered: {
            if (ed.pendingHeading >= 0) {
                const i = ed.pendingHeading
                ed.pendingHeading = -1
                preview.scrollToHeading(i)
            }
            if (ed.pendingTask >= 0) {
                const t = ed.pendingTask
                ed.pendingTask = -1
                preview.scrollToTask(t)
            }
            if (ed.mode === "read") ed.updateActiveHeading()
        }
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
        id: tableMenu
        MAction { text: qsTr("Add row above"); iconName: "plus"; onTriggered: ed.tableEdit("rowAbove") }
        MAction { text: qsTr("Add row below"); iconName: "plus"; onTriggered: ed.tableEdit("rowBelow") }
        MAction { text: qsTr("Add column to the left"); iconName: "plus"; onTriggered: ed.tableEdit("colLeft") }
        MAction { text: qsTr("Add column to the right"); iconName: "plus"; onTriggered: ed.tableEdit("colRight") }
        MenuSeparator { contentItem: Rectangle { implicitHeight: 1; color: Theme.outline } }
        MAction { text: qsTr("Align column left"); iconName: "alignLeft"; onTriggered: ed.tableEdit("alignLeft") }
        MAction { text: qsTr("Align column centre"); iconName: "alignCenter"; onTriggered: ed.tableEdit("alignCenter") }
        MAction { text: qsTr("Align column right"); iconName: "alignRight"; onTriggered: ed.tableEdit("alignRight") }
        MAction { text: qsTr("Line up columns"); iconName: "table"; onTriggered: ed.tableEdit("format") }
        MenuSeparator { contentItem: Rectangle { implicitHeight: 1; color: Theme.outline } }
        MAction { text: qsTr("Delete row"); iconName: "trash"; danger: true; onTriggered: ed.tableEdit("deleteRow") }
        MAction { text: qsTr("Delete column"); iconName: "trash"; danger: true; onTriggered: ed.tableEdit("deleteCol") }
    }

    MMenu {
        id: editorMenu
        property string link: ""
        property var spell: ({})          // misspelled word under the click: {start, length, word}
        property var suggestions: []
        property bool onTable: false
        property bool onTask: false
        readonly property bool hasSel: area.selectedText.length > 0
        readonly property bool onMisspelling: spell.word !== undefined
        // spelling suggestions first
        MAction { text: editorMenu.suggestions[0] || ""; iconName: "spell"; hidden: !editorMenu.onMisspelling || editorMenu.suggestions.length < 1; onTriggered: hl.replaceWord(editorMenu.spell.start, editorMenu.spell.length, text) }
        MAction { text: editorMenu.suggestions[1] || ""; iconName: "blank"; hidden: !editorMenu.onMisspelling || editorMenu.suggestions.length < 2; onTriggered: hl.replaceWord(editorMenu.spell.start, editorMenu.spell.length, text) }
        MAction { text: editorMenu.suggestions[2] || ""; iconName: "blank"; hidden: !editorMenu.onMisspelling || editorMenu.suggestions.length < 3; onTriggered: hl.replaceWord(editorMenu.spell.start, editorMenu.spell.length, text) }
        MAction { text: editorMenu.suggestions[3] || ""; iconName: "blank"; hidden: !editorMenu.onMisspelling || editorMenu.suggestions.length < 4; onTriggered: hl.replaceWord(editorMenu.spell.start, editorMenu.spell.length, text) }
        MAction { text: editorMenu.suggestions[4] || ""; iconName: "blank"; hidden: !editorMenu.onMisspelling || editorMenu.suggestions.length < 5; onTriggered: hl.replaceWord(editorMenu.spell.start, editorMenu.spell.length, text) }
        MAction { text: qsTr("No suggestions"); iconName: "spell"; enabled: false; hidden: !editorMenu.onMisspelling || editorMenu.suggestions.length > 0 }
        MAction { text: qsTr("Add to dictionary"); iconName: "plus"; hidden: !editorMenu.onMisspelling; onTriggered: SpellChecker.addToDictionary(editorMenu.spell.word) }
        MAction { text: qsTr("Ignore for now"); iconName: "close"; hidden: !editorMenu.onMisspelling; onTriggered: SpellChecker.ignore(editorMenu.spell.word) }
        MenuSeparator {
            visible: editorMenu.onMisspelling
            height: visible ? implicitHeight : 0
            contentItem: Rectangle { implicitHeight: 1; color: Theme.outline }
        }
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
        MAction { text: qsTr("Paste"); iconName: "paste"; onTriggered: { if (!ed.pasteSmart()) area.paste() } }
        MAction { text: qsTr("Paste as plain text"); iconName: "paste"; hidden: !Prefs.smartPaste; onTriggered: ed.pastePlain() }
        MenuSeparator { contentItem: Rectangle { implicitHeight: 1; color: Theme.outline } }
        MAction { text: qsTr("Bold"); iconName: "bold"; onTriggered: area.wrapSelection("**") }
        MAction { text: qsTr("Italic"); iconName: "italic"; onTriggered: area.wrapSelection("*") }
        MAction {
            text: qsTr("Link to note"); iconName: "link"
            onTriggered: {
                const s = area.selectionStart, e = area.selectionEnd
                if (s !== e) {
                    ed.applyEdit({ start: s, length: e - s, replacement: "[[" + area.text.substring(s, e) + "]]", selStart: e + 4, selEnd: e + 4 })
                } else {
                    area.insert(s, "[[]]")
                    area.cursorPosition = s + 2
                    Qt.callLater(ed.updateAutocomplete)
                }
            }
        }
        MAction { text: qsTr("Toggle checkbox"); iconName: "task"; onTriggered: area.toggleTask() }
        MAction { text: qsTr("Due date…"); iconName: "calendar"; hidden: !editorMenu.onTask; onTriggered: Qt.callLater(ed.chooseDue) }
        MAction { text: qsTr("Table…"); iconName: "table"; hidden: !editorMenu.onTable; onTriggered: Qt.callLater(() => tableMenu.popup()) }
        MAction { text: qsTr("Callout…"); iconName: "info"; onTriggered: Qt.callLater(() => ed.pickCallout()) }
        MAction { text: qsTr("Insert table"); iconName: "table"; hidden: editorMenu.onTable; onTriggered: ed.insertTable() }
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
        width: Math.min(520, ed.width - 32)
        height: ed.replaceOpen ? 96 : 48
        radius: 24
        color: Theme.surfaceHi
        border.color: findField.activeFocus || replaceField.activeFocus ? Theme.blue : Theme.outline
        border.width: 1
        Behavior on height { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
        clip: true

        Item {
            id: findRow
            width: parent.width
            height: 48
            IconButton {
                id: replaceToggle
                x: 7
                anchors.verticalCenter: parent.verticalCenter
                size: 34; iconSize: 16
                icon: ed.replaceOpen ? "chevronUp" : "replace"
                enabled: ed.mode !== "read"
                opacity: enabled ? 1 : 0.4
                tooltip: ed.replaceOpen ? qsTr("Hide replace") : qsTr("Replace") + Keymap.hints.replace
                onClicked: { ed.replaceOpen = !ed.replaceOpen; ed.runFind(0, true) }
            }
            TextField {
                id: findField
                anchors.left: replaceToggle.right
                anchors.leftMargin: 2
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
                Keys.onTabPressed: if (ed.replaceOpen) replaceField.forceActiveFocus()
                Keys.onPressed: (e) => ed.findBarKey(e)
                TextMenuArea {}
            }
            Text {
                id: findCount
                anchors.right: optRow.left
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                text: findField.text === "" ? "" : ed.findError !== "" ? qsTr("Invalid pattern")
                      : ed.findHits.length === 0 ? qsTr("No results")
                      : (ed.findIndex + 1) + " / " + ed.findHits.length
                color: (ed.findHits.length === 0 && findField.text !== "") ? Theme.red : Theme.muted
                font.pixelSize: 12
            }
            Row {
                id: optRow
                anchors.right: findPrev.left
                anchors.rightMargin: 4
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2
                OptionChip { label: "Aa"; checked: ed.findCase; tooltip: qsTr("Match case (Alt+C)"); onToggled: ed.findCase = !ed.findCase }
                OptionChip { label: "W"; underline: true; checked: ed.findWord; tooltip: qsTr("Whole words (Alt+W)"); onToggled: ed.findWord = !ed.findWord }
                OptionChip { label: ".*"; mono: true; checked: ed.findRegex; tooltip: qsTr("Regular expression (Alt+R)"); onToggled: ed.findRegex = !ed.findRegex }
            }
            IconButton { id: findPrev; anchors.right: findNext.left; anchors.verticalCenter: parent.verticalCenter; size: 34; iconSize: 18; icon: "chevronUp"; tooltip: qsTr("Previous (Shift+Enter)"); onClicked: ed.runFind(-1, false) }
            IconButton { id: findNext; anchors.right: findClose.left; anchors.verticalCenter: parent.verticalCenter; size: 34; iconSize: 18; icon: "chevronDown"; tooltip: qsTr("Next (Enter)"); onClicked: ed.runFind(1, false) }
            IconButton { id: findClose; anchors.right: parent.right; anchors.rightMargin: 7; anchors.verticalCenter: parent.verticalCenter; size: 34; iconSize: 16; icon: "close"; onClicked: ed.closeFind() }
        }
        Item {
            y: 48
            width: parent.width
            height: 48
            visible: ed.replaceOpen
            Rectangle { x: 16; width: parent.width - 32; height: 1; color: Theme.outline; opacity: 0.6 }
            TextField {
                id: replaceField
                anchors.left: parent.left
                anchors.leftMargin: 43
                anchors.right: replaceOne.left
                anchors.verticalCenter: parent.verticalCenter
                placeholderText: ed.findRegex ? qsTr("Replace with ($1 for groups)") : qsTr("Replace with")
                placeholderTextColor: Theme.muted
                color: Theme.fg
                selectionColor: Theme.selectionStrong
                selectedTextColor: Theme.fg
                font.pixelSize: 14
                background: null
                onTextChanged: ed.runFind(0, true)
                Keys.onReturnPressed: (e) => (e.modifiers & Qt.ControlModifier) ? ed.replaceAll() : ed.replaceCurrent()
                Keys.onEnterPressed: (e) => (e.modifiers & Qt.ControlModifier) ? ed.replaceAll() : ed.replaceCurrent()
                Keys.onEscapePressed: ed.closeFind()
                Keys.onBacktabPressed: findField.forceActiveFocus()
                Keys.onPressed: (e) => ed.findBarKey(e)
                TextMenuArea {}
            }
            TextButton {
                id: replaceOne
                anchors.right: replaceAllBtn.left
                anchors.rightMargin: 4
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Replace")
                enabled: ed.findHits.length > 0
                tooltip: qsTr("Replace this match (Enter)")
                onClicked: ed.replaceCurrent()
            }
            TextButton {
                id: replaceAllBtn
                anchors.right: parent.right
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("All")
                enabled: ed.findHits.length > 0
                tooltip: qsTr("Replace all matches in this note (Ctrl+Enter)")
                onClicked: ed.replaceAll()
            }
        }
    }
    function findBarKey(e) {
        if (!(e.modifiers & Qt.AltModifier)) return
        if (e.key === Qt.Key_C) { findCase = !findCase; e.accepted = true }
        else if (e.key === Qt.Key_W) { findWord = !findWord; e.accepted = true }
        else if (e.key === Qt.Key_R) { findRegex = !findRegex; e.accepted = true }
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
            WheelScroll { view: acList; parent: acList }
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
                        name: ed.acDates ? "calendar" : modelData.create ? "noteAdd" : "note"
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
                        width: Math.min(implicitWidth, ed.acDates ? 150 : 90)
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

    // stats chip: words, reading time and the word goal; click for more
    Rectangle {
        id: statsChip
        visible: ed.showNote && ed.width > 520 && Prefs.showWordCount
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 14
        height: 30
        width: statsRow.implicitWidth + 24
        radius: statsMouse.pressed ? 10 : 15
        color: statsMouse.containsMouse || statsCard.visible ? Theme.surfaceHi2 : Theme.surface
        opacity: area.activeFocus && ed.dirty && !statsMouse.containsMouse ? 0.4 : 0.92
        Behavior on opacity { NumberAnimation { duration: 300 } }
        Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
        Behavior on width { NumberAnimation { duration: Theme.fast } }

        readonly property real progress: ed.wordGoal > 0 ? Math.min(1, ed.words / ed.wordGoal) : 0
        readonly property bool reached: ed.wordGoal > 0 && ed.words >= ed.wordGoal

        Row {
            id: statsRow
            anchors.centerIn: parent
            spacing: 8
            // goal ring
            Item {
                visible: ed.wordGoal > 0
                width: 16
                height: 16
                anchors.verticalCenter: parent.verticalCenter
                Shape {
                    anchors.fill: parent
                    layer.enabled: true
                    layer.samples: 4
                    ShapePath {
                        strokeColor: Theme.outline
                        strokeWidth: 2.5
                        fillColor: "transparent"
                        PathAngleArc { centerX: 8; centerY: 8; radiusX: 6.5; radiusY: 6.5; startAngle: 0; sweepAngle: 360 }
                    }
                    ShapePath {
                        strokeColor: statsChip.reached ? Theme.green : Theme.blue
                        strokeWidth: 2.5
                        capStyle: ShapePath.RoundCap
                        fillColor: "transparent"
                        PathAngleArc {
                            centerX: 8; centerY: 8; radiusX: 6.5; radiusY: 6.5
                            startAngle: -90
                            sweepAngle: Math.max(0.01, 360 * statsChip.progress)
                            Behavior on sweepAngle { NumberAnimation { duration: 400; easing.type: Easing.OutCubic } }
                        }
                    }
                }
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: {
                    if (ed.selectedWords > 0)
                        return qsTr("%1 of %2 words").arg(ed.selectedWords).arg(ed.words)
                    const w = ed.wordGoal > 0 ? qsTr("%1 / %2 words").arg(ed.words).arg(ed.wordGoal)
                                              : (ed.words === 1 ? qsTr("1 word") : qsTr("%1 words").arg(ed.words))
                    return w + "  ·  " + ed.readingTime(ed.minutes)
                }
                color: statsChip.reached ? Theme.green : Theme.muted
                font.pixelSize: 12
            }
        }
        MouseArea {
            id: statsMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: statsCard.visible ? statsCard.close() : statsCard.open()
        }
    }

    // more stats and the word goal
    Popup {
        id: statsCard
        parent: ed
        x: ed.width - width - 14
        y: statsChip.y - height - 8
        width: 330
        padding: 18
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        enter: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 }
                NumberAnimation { property: "scale"; from: 0.92; to: 1; duration: 240; easing.type: Easing.OutBack }
            }
        }
        exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 90 } }
        background: Rectangle { color: Theme.surfaceHi; radius: Theme.radiusL; border.color: Theme.outline; border.width: 1 }
        onOpened: goalField.text = ed.wordGoal > 0 ? String(ed.wordGoal) : ""

        contentItem: Column {
            spacing: 12
            Grid {
                columns: 2
                columnSpacing: 16
                rowSpacing: 6
                Repeater {
                    model: [
                        qsTr("Words"), ed.words.toLocaleString(Qt.locale(), "f", 0),
                        qsTr("Characters"), ed.chars.toLocaleString(Qt.locale(), "f", 0),
                        qsTr("Without spaces"), ed.charsNoSpaces.toLocaleString(Qt.locale(), "f", 0),
                        qsTr("Reading time"), ed.readingTime(ed.minutes).replace(/ read$/, "")
                    ]
                    delegate: Text {
                        required property var modelData
                        required property int index
                        text: modelData
                        color: index % 2 === 0 ? Theme.muted : Theme.fg
                        font.pixelSize: 13
                    }
                }
            }
            Rectangle { width: parent.width; height: 1; color: Theme.outlineDim }
            Text {
                text: qsTr("Word goal")
                color: Theme.fg
                font.pixelSize: 14
                font.weight: Font.Medium
            }
            Row {
                spacing: 6
                Rectangle {
                    width: 88
                    height: 34
                    radius: goalField.activeFocus ? 10 : 17
                    color: Theme.bg
                    border.width: 1.5
                    border.color: goalField.activeFocus ? Theme.blue : "transparent"
                    Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                    TextField {
                        id: goalField
                        anchors.fill: parent
                        leftPadding: 14
                        rightPadding: 10
                        placeholderText: qsTr("None")
                        placeholderTextColor: Theme.muted
                        color: Theme.fg
                        font.pixelSize: 13
                        background: null
                        validator: IntValidator { bottom: 0; top: 1000000 }
                        inputMethodHints: Qt.ImhDigitsOnly
                        onAccepted: { ed.setGoal(Number(text) || 0); statsCard.close() }
                        onActiveFocusChanged: if (!activeFocus && statsCard.visible) ed.setGoal(Number(text) || 0)
                    }
                }
                Repeater {
                    model: [500, 1000, 2000]
                    delegate: TextButton {
                        required property var modelData
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.toLocaleString(Qt.locale(), "f", 0)
                        onClicked: { ed.setGoal(modelData); goalField.text = String(modelData) }
                    }
                }
            }
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                text: ed.wordGoal <= 0 ? qsTr("Set a goal to see your progress as a ring in the corner.")
                    : ed.words >= ed.wordGoal ? qsTr("Goal reached. ✓")
                    : qsTr("%1 words to go.").arg((ed.wordGoal - ed.words).toLocaleString(Qt.locale(), "f", 0))
                color: ed.wordGoal > 0 && ed.words >= ed.wordGoal ? Theme.green : Theme.muted
                font.pixelSize: 12
            }
            TextButton {
                visible: ed.wordGoal > 0
                text: qsTr("Remove goal")
                onClicked: { ed.setGoal(0); goalField.text = "" }
            }
        }
    }

    // ---------------------------------------------------------- graph tab
    Loader {
        id: graphLoader
        property bool used: false       // made when its tab is first opened
        active: used
        anchors.top: toolbar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 6
        sourceComponent: GraphView {
            visible: ed.graphActive
            centerPath: ed.path
            onOpenNote: (p, newTab) => ed.graphOpen(p, newTab)
            onCreateNote: (name) => ed.graphCreate(name)
        }
    }

    // ---------------------------------------------------------- tasks tab
    Loader {
        id: tasksLoader
        property bool used: false
        active: used
        anchors.top: toolbar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 6
        sourceComponent: TasksView {
            visible: ed.tasksActive
            onOpenTask: (p, ordinal) => ed.taskOpen(p, ordinal)
            onOpenNote: (p) => ed.tasksOpenNote(p)
            onPickDue: (anchor, current, callback) => ed.pickDue(anchor, Qt.rect(0, 0, anchor.width, anchor.height), current, callback)
        }
    }

    // --------------------------------------------------------- empty state
    EmptyState {
        anchors.fill: parent
        anchors.topMargin: 60
        visible: ed.path === "" && ed.special === ""
        hasNotes: NoteStore.noteCount > 0
        onNewNote: ed.requestNewNote()
    }
}
