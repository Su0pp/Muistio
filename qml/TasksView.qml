import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Muistio

// Every task from every note, grouped by note and heading or by due date. Ticking one here
// changes the note. A task you tick stays in place, struck through, until you
// leave the view or change the filter, so the list doesn't jump about.
Item {
    id: tv
    property bool showDone: NoteStore.setting("tasksShowDone", false)
    property var collapsed: loadCollapsed()   // key -> true
    property var kept: ({})                   // tasks ticked here, still listed
    property var notes: []
    property int openCount: 0
    property int doneCount: 0
    property bool stale: true

    signal openTask(string path, int ordinal)
    signal openNote(string path)
    signal pickDue(Item anchor, string current, var callback)
    property bool byDate: NoteStore.setting("tasksByDate", false)
    onByDateChanged: { NoteStore.setSetting("tasksByDate", byDate); kept = ({}); rebuild(); list.positionViewAtBeginning() }
    property var groups: []                   // keys of the groups shown
    Connections { target: When; function onTodayChanged() { tv.reload() } }

    onShowDoneChanged: { NoteStore.setSetting("tasksShowDone", showDone); kept = ({}); rebuild() }
    onVisibleChanged: {
        kept = ({})
        if (visible) reload()
    }

    Component.onCompleted: reload()
    function focusFilter() { filter.forceActiveFocus(); filter.selectAll() }

    function loadCollapsed() {
        try { return JSON.parse(NoteStore.setting("tasksCollapsed", "{}")) || {} } catch (e) { return {} }
    }
    function rel(p) { return p.substring(NoteStore.rootPath.length + 1) }
    function setCollapsed(c) {
        collapsed = c
        NoteStore.setSetting("tasksCollapsed", JSON.stringify(c))
        rebuild()
    }
    function toggleCollapsed(key) {
        const c = Object.assign({}, collapsed)
        if (c[key]) delete c[key]; else c[key] = true
        setCollapsed(c)
    }
    readonly property bool anyExpanded: {
        for (const k of groups) if (!collapsed[k]) return true
        return false
    }
    function toggleAll() {
        const c = Object.assign({}, collapsed)
        const fold = anyExpanded
        for (const k of groups) { if (fold) c[k] = true; else delete c[k] }
        setCollapsed(c)
    }

    function reload() {
        if (!visible) return
        notes = NoteStore.taskList(filter.text)
        rebuild()
    }

    function dateRows() {
        const sets = { overdue: [], today: [], later: [], none: [], done: [] }
        let open = 0, done = 0
        for (const n of notes)
            for (const t of n.tasks) {
                if (t.done) ++done; else ++open
                const stays = kept[n.path + "|" + t.ordinal]
                if (t.done && !stays && !showDone) continue
                const g = t.done && !stays ? "done" : t.due === "" ? "none" : When.dueState(t.due, false)
                sets[g].push({ n: n, t: t })
            }
        openCount = open
        doneCount = done
        const titles = { overdue: qsTr("Overdue"), today: qsTr("Today"), later: qsTr("Upcoming"), none: qsTr("No date"), done: qsTr("Done") }
        const out = [], keys = []
        for (const g of ["overdue", "today", "later", "none", "done"]) {
            const set = sets[g]
            if (set.length === 0) continue
            // by date; the rest stay in the order of their notes (sorting is stable)
            if (g !== "none") set.sort((a, b) => a.t.due < b.t.due ? -1 : a.t.due > b.t.due ? 1 : 0)
            const key = "due:" + g
            keys.push(key)
            out.push({ path: "", ordinal: -1, isDone: false, indent: 0, folded: collapsed[key] === true, done: 0, total: 0,
                       folder: set.length === 1 ? qsTr("1 task") : qsTr("%1 tasks").arg(set.length),
                       due: "", dueText: "", note: "", kind: "note", key: key, title: titles[g] })
            if (collapsed[key]) continue
            for (const e of set)
                out.push({ path: e.n.path, ordinal: e.t.ordinal, isDone: e.t.done, indent: 0, folded: false, done: 0, total: 0,
                           folder: "", due: e.t.due, dueText: NoteStore.dueLabel(e.t.due), note: e.n.name,
                           kind: "task", key: e.n.path + "|" + e.t.ordinal, title: e.t.text })
        }
        groups = keys
        return out
    }

    function makeRows() {
        if (byDate) return dateRows()
        const out = [], keys = []
        let open = 0, done = 0
        for (const n of notes) {
            const nk = rel(n.path)
            const shown = []
            for (const t of n.tasks) {
                if (t.done) ++done; else ++open
                if (!t.done || showDone || kept[n.path + "|" + t.ordinal]) shown.push(t)
            }
            if (shown.length === 0) continue
            const base = { path: n.path, ordinal: -1, isDone: false, indent: 0, folded: false, done: 0, total: 0, folder: "", due: "", dueText: "", note: "" }
            out.push(Object.assign({}, base, { kind: "note", key: nk, title: n.name, folder: n.folder,
                                               done: n.done, total: n.total, folded: collapsed[nk] === true }))
            keys.push(nk)
            if (collapsed[nk]) continue
            let section = -1
            for (const t of shown) {
                const sk = nk + "#" + t.section + "|" + t.heading
                if (t.section !== section) {
                    section = t.section
                    out.push(Object.assign({}, base, { kind: "heading", key: sk, title: t.heading,
                                                       done: t.sectionDone, total: t.sectionTotal,
                                                       folded: collapsed[sk] === true }))
                }
                if (section >= 0 && collapsed[sk]) continue
                out.push(Object.assign({}, base, { kind: "task", key: n.path + "|" + t.ordinal, title: t.text,
                                                   ordinal: t.ordinal, isDone: t.done, indent: t.indent,
                                                   due: t.due, dueText: NoteStore.dueLabel(t.due) }))
            }
        }
        openCount = open
        doneCount = done
        groups = keys
        return out
    }
    function rebuild() {
        const rows = makeRows()
        let same = rows.length === taskModel.count
        for (let i = 0; same && i < rows.length; ++i)
            same = taskModel.get(i).key === rows[i].key && taskModel.get(i).kind === rows[i].kind
        if (same) {       // only ticks and counts changed: update in place
            for (let i = 0; i < rows.length; ++i) {
                const m = taskModel.get(i), r = rows[i]
                for (const k of ["title", "isDone", "done", "total", "folded", "folder", "indent", "due", "dueText", "note"])
                    if (m[k] !== r[k]) taskModel.setProperty(i, k, r[k])
            }
            return
        }
        // keep the row at the top of the view where it is
        const top = list.indexAt(10, list.contentY + 1)
        const topKey = top >= 0 && top < taskModel.count ? taskModel.get(top).key : ""
        const item = top >= 0 ? list.itemAtIndex(top) : null
        const offset = item ? list.contentY - item.y : 0
        taskModel.clear()
        if (rows.length > 0) taskModel.append(rows)
        const at = topKey === "" ? -1 : rows.findIndex(r => r.key === topKey)
        if (at > 0) {
            list.positionViewAtIndex(at, ListView.Beginning)
            list.contentY += offset
            list.returnToBounds()
        } else {
            list.positionViewAtBeginning()
        }
    }

    function setDone(path, ordinal, text, done) {
        const k = Object.assign({}, kept)
        k[path + "|" + ordinal] = true
        kept = k
        NoteStore.setTaskDone(path, ordinal, text, done)
        reload()
    }

    // the row may be gone by the time a day is chosen
    function dueSetter(path, ordinal, text) { return (iso) => setDue(path, ordinal, text, iso) }
    function setDue(path, ordinal, text, iso) {
        NoteStore.setTaskDue(path, ordinal, text, iso)
        reload()
    }

    Connections {
        target: NoteStore
        function onIndexChanged() { tv.reload() }
        function onRootPathChanged() { tv.kept = ({}); tv.collapsed = ({}); tv.reload() }
    }

    ListModel { id: taskModel }
    Timer { id: filterTimer; interval: 150; onTriggered: { tv.kept = ({}); tv.reload() } }

    ColumnLayout {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(parent.width - 56, 860)
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 14
            spacing: 14
            Text { text: qsTr("Tasks"); color: Theme.fg; font.pixelSize: 30; font.weight: Font.Bold }
            Text {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignBottom
                Layout.bottomMargin: 5
                text: qsTr("%1 open  ·  %2 done").arg(tv.openCount).arg(tv.doneCount)
                color: Theme.muted
                font.pixelSize: 13
                elide: Text.ElideRight
            }
            Segmented {
                options: [ { value: false, label: qsTr("By note") }, { value: true, label: qsTr("By date") } ]
                value: tv.byDate
                onPicked: (v) => tv.byDate = v
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 42
                radius: filter.activeFocus ? Theme.radiusL : height / 2
                color: filter.activeFocus ? Theme.surfaceHi : Theme.surface
                border.width: 1.5
                border.color: filter.activeFocus ? Theme.blue : "transparent"
                Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                Icon { x: 16; anchors.verticalCenter: parent.verticalCenter; name: "search"; size: 17; color: filter.activeFocus ? Theme.blue : Theme.muted }
                TextField {
                    id: filter
                    anchors.fill: parent
                    leftPadding: 44
                    rightPadding: 40
                    placeholderText: qsTr("Filter tasks (tag: path: file: work too)")
                    placeholderTextColor: Theme.muted
                    color: Theme.fg
                    selectionColor: Theme.selectionStrong
                    selectedTextColor: Theme.fg
                    font.pixelSize: 14
                    background: null
                    onTextChanged: filterTimer.restart()
                    Keys.onEscapePressed: { text = ""; list.forceActiveFocus() }
                    TextMenuArea {}
                }
                IconButton {
                    visible: filter.text !== ""
                    anchors.right: parent.right
                    anchors.rightMargin: 5
                    anchors.verticalCenter: parent.verticalCenter
                    size: 32; iconSize: 15
                    icon: "close"
                    onClicked: filter.text = ""
                }
            }
            Segmented {
                options: [ { value: false, label: qsTr("Open") }, { value: true, label: qsTr("All") } ]
                value: tv.showDone
                onPicked: (v) => tv.showDone = v
            }
            IconButton {
                icon: tv.anyExpanded ? "foldAll" : "chevronDown"
                size: 38; iconSize: 18
                tooltip: tv.anyExpanded ? qsTr("Collapse all") : qsTr("Expand all")
                onClicked: tv.toggleAll()
            }
        }

        ListView {
            id: list
            WheelScroll { view: list; parent: list }
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: taskModel
            boundsBehavior: Flickable.StopAtBounds
            reuseItems: false
            cacheBuffer: 400
            ScrollBar.vertical: ThinScrollBar {}
            footer: Item { width: 1; height: 40 }

            Column {
                anchors.centerIn: parent
                visible: list.count === 0
                spacing: 12
                Icon { anchors.horizontalCenter: parent.horizontalCenter; name: "task"; size: 40; color: Theme.outline }
                Text {
                    width: Math.min(380, list.width - 40)
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: filter.text !== "" ? qsTr("No tasks match “%1”").arg(filter.text)
                        : tv.doneCount > 0 ? qsTr("Everything is done.")
                        : qsTr("No tasks yet. Start a line with “- [ ]” in any note and it shows up here. Add “@tomorrow” or another day to give it a due date.")
                    color: Theme.muted
                    font.pixelSize: 14
                }
            }

            delegate: Item {
                id: row
                required property int index
                required property string kind
                required property string key
                required property string path
                required property string title
                required property string folder
                required property int ordinal
                required property bool isDone
                required property int indent
                required property bool folded
                required property int done
                required property int total
                required property string due
                required property string dueText
                required property string note
                readonly property bool isTask: kind === "task"
                readonly property bool isNote: kind === "note"
                readonly property real inset: isNote ? 8 : isTask ? 34 + Math.min(4, Math.floor(indent / 2)) * 20 : 30

                width: ListView.view.width - 8
                height: isNote ? 50 : isTask ? Math.max(34, label.implicitHeight + 14) : (title === "" ? 0 : 36)
                visible: height > 0

                Rectangle {
                    anchors.fill: parent
                    anchors.topMargin: row.isNote ? 8 : 0
                    radius: mouse.pressed ? Theme.radiusPressed : Math.min(height / 2, 17)
                    color: row.isNote ? (hov.hovered ? Theme.surfaceHi : Theme.surface)
                                      : (hov.hovered ? Theme.surface : "transparent")
                    Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                }
                HoverHandler { id: hov }
                MouseArea {
                    id: mouse
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: row.isTask ? tv.openTask(row.path, row.ordinal) : tv.toggleCollapsed(row.key)
                }

                // note and heading rows
                Icon {
                    visible: !row.isTask
                    x: row.inset + 2
                    anchors.verticalCenter: label.verticalCenter
                    name: "chevron"
                    size: 15
                    color: Theme.muted
                    rotation: row.folded ? 0 : 90
                    Behavior on rotation { NumberAnimation { duration: 160 } }
                }

                // checkbox
                Rectangle {
                    visible: row.isTask
                    x: row.inset + 2
                    y: 7 + (label.font.pixelSize * 1.3 - height) / 2
                    width: 18; height: 18
                    radius: row.isDone ? 6 : 5
                    color: row.isDone ? Theme.blue : box.containsMouse ? Theme.surfaceHi2 : "transparent"
                    border.width: row.isDone ? 0 : 1.6
                    border.color: box.containsMouse ? Theme.blue : Theme.textMuted
                    Behavior on color { ColorAnimation { duration: 120 } }
                    Icon { anchors.centerIn: parent; visible: row.isDone; name: "check"; size: 14; strokeWidth: 2.6; color: Theme.onAccent }
                    MouseArea {
                        id: box
                        anchors.fill: parent
                        anchors.margins: -7
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: tv.setDone(row.path, row.ordinal, row.title, !row.isDone)
                    }
                }

                // which note it's from, and when it's due
                Row {
                    id: extras
                    visible: row.isTask
                    anchors.right: parent.right
                    anchors.rightMargin: 8
                    y: 7 + (label.font.pixelSize * 1.3 - height) / 2
                    spacing: 8
                    Text {
                        visible: row.note !== ""
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(implicitWidth, 170)
                        elide: Text.ElideRight
                        text: row.note
                        textFormat: Text.PlainText
                        color: Theme.muted
                        font.pixelSize: 12
                    }
                    DueChip {
                        id: chip
                        visible: row.due !== ""
                        anchors.verticalCenter: parent.verticalCenter
                        label: row.dueText
                        state_: row.due === "" ? "later" : When.dueState(row.due, row.isDone)
                        onClicked: tv.pickDue(chip, row.due, tv.dueSetter(row.path, row.ordinal, row.title))
                    }
                    IconButton {    // always takes up its room, so text doesn't rewrap on hover
                        id: addDue
                        visible: row.isTask && row.due === ""
                        opacity: hov.hovered ? 1 : 0
                        anchors.verticalCenter: parent.verticalCenter
                        size: 26; iconSize: 14
                        icon: "calendar"
                        tooltip: qsTr("Set a due date")
                        onClicked: tv.pickDue(addDue, "", tv.dueSetter(row.path, row.ordinal, row.title))
                    }
                }

                Text {
                    id: label
                    x: row.inset + (row.isTask ? 30 : 24)
                    y: row.isNote ? 8 + (parent.height - 8 - height) / 2 : (parent.height - height) / 2
                    width: row.isTask ? row.width - x - 12 - (extras.width > 0 ? extras.width + 10 : 0)
                                      : Math.min(implicitWidth, row.width - x - progress.width - 24)
                    text: row.isTask && row.title === "" ? qsTr("(empty task)") : row.title
                    textFormat: Text.PlainText
                    wrapMode: row.isTask ? Text.Wrap : Text.NoWrap
                    elide: row.isTask ? Text.ElideNone : Text.ElideRight
                    color: row.isTask ? (row.isDone ? Theme.muted : Theme.fg) : row.key === "due:overdue" ? Theme.red
                         : row.key === "due:today" ? Theme.orange : row.isNote ? Theme.fg : Theme.cyan
                    font.pixelSize: row.isNote ? 15 : 14
                    font.weight: row.isNote ? Font.DemiBold : row.isTask ? Font.Normal : Font.Medium
                    font.strikeout: row.isTask && row.isDone
                }
                Text {
                    visible: row.isNote && row.folder !== "" && x + 60 < progress.x
                    x: label.x + label.width + 10
                    anchors.verticalCenter: label.verticalCenter
                    width: Math.min(implicitWidth, progress.x - x - 40)
                    text: row.folder
                    elide: Text.ElideMiddle
                    color: Theme.muted
                    font.pixelSize: 12
                }
                IconButton {
                    visible: row.isNote && row.path !== "" && hov.hovered
                    anchors.right: progress.left
                    anchors.rightMargin: 6
                    anchors.verticalCenter: label.verticalCenter
                    size: 28; iconSize: 14
                    icon: "external"
                    tooltip: qsTr("Open note")
                    onClicked: tv.openNote(row.path)
                }
                ProgressBadge {
                    id: progress
                    visible: !row.isTask && total > 0
                    anchors.right: parent.right
                    anchors.rightMargin: 14
                    anchors.verticalCenter: label.verticalCenter
                    done: row.done
                    total: row.total
                }
            }
        }
    }
}
