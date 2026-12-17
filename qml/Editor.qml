import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Muistio

Item {
    id: ed

    property string path: ""
    property bool dirty: false
    property bool loading: false
    property bool sidebarShown: true
    property int words: 0
    property int chars: 0
    property var cursorMemory: ({})

    readonly property real maxTextWidth: 760
    readonly property real sidePad: Math.max(36, (width - maxTextWidth) / 2)

    signal toggleSidebar()
    signal requestDelete(string path)
    signal requestNewNote()
    signal message(string text)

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
        const c = cursorMemory[p]
        area.cursorPosition = (c !== undefined && c <= area.length) ? c : 0
        flick.contentY = 0
        loading = false
        dirty = false
        NoteStore.setOpenNote(p)
        NoteStore.setSetting("lastNote", p)
        updateStats()
    }

    function save() {
        saveTimer.stop()
        if (path === "" || !dirty) return
        if (NoteStore.writeNote(path, area.text))
            dirty = false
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

    function focusTitle() { title.forceActiveFocus(); title.selectAll() }
    function focusBody() { area.forceActiveFocus() }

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

    Connections {
        target: NoteStore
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
            area.cursorPosition = Math.min(pos, area.length)
            ed.loading = false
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
        x: ed.sidePad - 4
        width: ed.width - 2 * ed.sidePad + 8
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
        Keys.onReturnPressed: area.forceActiveFocus()
        Keys.onEnterPressed: area.forceActiveFocus()
        Keys.onDownPressed: area.forceActiveFocus()
        Keys.onEscapePressed: {
            text = NoteStore.baseName(ed.path)
            area.forceActiveFocus()
        }
    }

    // ---------------------------------------------------------------- body
    Flickable {
        id: flick
        visible: ed.path !== ""
        anchors.top: title.bottom
        anchors.topMargin: 8
        anchors.left: parent.left
        anchors.right: parent.right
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

            onTextChanged: {
                if (ed.loading) return
                ed.dirty = true
                saveTimer.restart()
                statsTimer.restart()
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
