import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Muistio

// Search across all notes, with options, filters and replace.
// The query comes from the sidebar's search field.
Item {
    id: panel
    property string query: ""
    property bool active: false            // the Search tab is showing

    property bool caseSensitive: NoteStore.setting("searchCase", false)
    property bool wholeWord: NoteStore.setting("searchWord", false)
    property bool regex: NoteStore.setting("searchRegex", false)
    property bool replaceOpen: false
    property alias replaceText: replaceField.text

    property var result: ({})
    property var rows: []                  // flattened: note headers and their matches
    property var collapsed: ({})           // path -> true
    property var excluded: ({})            // path -> true: left out of "Replace all"

    signal openMatch(string path, int start, int length)
    signal openNote(string path)
    signal requestReplaceAll(string query, var options, string replacement, var paths, int matches, int notes)

    onCaseSensitiveChanged: { NoteStore.setSetting("searchCase", caseSensitive); schedule() }
    onWholeWordChanged: { NoteStore.setSetting("searchWord", wholeWord); schedule() }
    onRegexChanged: { NoteStore.setSetting("searchRegex", regex); schedule() }
    onQueryChanged: { excluded = ({}); schedule() }
    onReplaceOpenChanged: schedule()
    onActiveChanged: if (active) schedule()

    function options() { return { caseSensitive: caseSensitive, wholeWord: wholeWord, regex: regex } }
    function schedule() { if (active) searchTimer.restart() }

    Timer { id: searchTimer; interval: 160; onTriggered: panel.run() }
    Connections {
        target: NoteStore
        function onIndexChanged() { if (panel.active && panel.query.trim() !== "") refreshTimer.restart() }
    }
    Timer { id: refreshTimer; interval: 500; onTriggered: panel.run() }

    function run() {
        if (query.trim() === "") { result = ({}); rows = []; return }
        result = NoteStore.searchAll(query, options(), replaceOpen ? replaceField.text : undefined)
        rebuildRows()
    }
    function rebuildRows() {
        const out = []
        for (const n of (result.notes || [])) {
            if (excluded[n.path]) continue
            out.push({ kind: "note", note: n })
            if (collapsed[n.path]) continue
            for (const m of n.matches) out.push({ kind: "match", note: n, match: m })
            if (n.matches.length < n.count)
                out.push({ kind: "more", note: n, more: n.count - n.matches.length })
        }
        rows = out
    }
    function toggleCollapsed(path) {
        const c = Object.assign({}, collapsed)
        if (c[path]) delete c[path]; else c[path] = true
        collapsed = c
        rebuildRows()
    }
    function exclude(path) {
        const e = Object.assign({}, excluded)
        e[path] = true
        excluded = e
        rebuildRows()
    }
    function openFirst() {
        for (const r of rows) {
            if (r.kind === "match") { openMatch(r.note.path, r.match.start, r.match.length); return }
            if (r.kind === "note" && !result.hasText) { openNote(r.note.path); return }
        }
    }
    function includedNotes() { return (result.notes || []).filter(n => !excluded[n.path]) }
    function replaceAll() {
        const notes = includedNotes()
        let matches = 0
        for (const n of notes) matches += n.count
        if (matches === 0) return
        requestReplaceAll(query, options(), replaceField.text, notes.map(n => n.path), matches, notes.length)
    }

    function esc(s) {
        return s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 8

        // options
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            OptionChip { label: "Aa"; checked: panel.caseSensitive; tooltip: qsTr("Match case"); onToggled: panel.caseSensitive = !panel.caseSensitive }
            OptionChip { label: "W"; underline: true; checked: panel.wholeWord; tooltip: qsTr("Whole words"); onToggled: panel.wholeWord = !panel.wholeWord }
            OptionChip { label: ".*"; mono: true; checked: panel.regex; tooltip: qsTr("Regular expression"); onToggled: panel.regex = !panel.regex }
            Item { Layout.fillWidth: true }
            IconButton {
                size: 32; iconSize: 16
                icon: "replace"
                checked: panel.replaceOpen
                iconColor: panel.replaceOpen ? Theme.blue : Theme.fgDim
                tooltip: panel.replaceOpen ? qsTr("Hide replace") : qsTr("Replace in notes")
                onClicked: panel.replaceOpen = !panel.replaceOpen
            }
        }

        // replace
        RowLayout {
            Layout.fillWidth: true
            visible: panel.replaceOpen
            spacing: 6
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 40
                radius: replaceField.activeFocus ? Theme.radiusL : height / 2
                color: replaceField.activeFocus ? Theme.surfaceHi : Theme.surface
                border.width: 1.5
                border.color: replaceField.activeFocus ? Theme.blue : "transparent"
                Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                TextField {
                    id: replaceField
                    anchors.fill: parent
                    leftPadding: 16
                    rightPadding: 12
                    placeholderText: panel.regex ? qsTr("Replace with ($1 for groups)") : qsTr("Replace with")
                    placeholderTextColor: Theme.muted
                    color: Theme.fg
                    selectionColor: Theme.selectionStrong
                    selectedTextColor: Theme.fg
                    font.pixelSize: 14
                    background: null
                    onTextChanged: panel.schedule()
                    Keys.onReturnPressed: panel.replaceAll()
                    Keys.onEnterPressed: panel.replaceAll()
                    TextMenuArea {}
                }
            }
            TextButton {
                text: qsTr("Replace all")
                enabled: (panel.result.total || 0) > 0 && panel.includedNotes().length > 0
                tooltip: qsTr("Replace in every note listed below")
                onClicked: panel.replaceAll()
            }
        }

        // status
        Text {
            Layout.fillWidth: true
            leftPadding: 4
            visible: text !== ""
            wrapMode: Text.Wrap
            font.pixelSize: 12
            color: panel.result.error ? Theme.red : Theme.muted
            text: {
                if (panel.query.trim() === "") return ""
                if (panel.result.error) return qsTr("Invalid pattern: %1").arg(panel.result.error)
                const notes = panel.includedNotes().length
                if (notes === 0) return panel.result.notes === undefined ? "" : qsTr("No results")
                if (!panel.result.hasText) return notes === 1 ? qsTr("1 note") : qsTr("%1 notes").arg(notes)
                let total = 0
                for (const n of panel.includedNotes()) total += n.count
                const t = (total === 1 ? qsTr("1 result") : qsTr("%1 results").arg(total))
                        + (notes === 1 ? qsTr(" in 1 note") : qsTr(" in %1 notes").arg(notes))
                return panel.result.truncated ? t + qsTr(" (stopped at 5000)") : t
            }
        }

        // help when there's no query
        Column {
            Layout.fillWidth: true
            Layout.topMargin: 12
            visible: panel.query.trim() === ""
            spacing: 10
            Text {
                width: parent.width
                leftPadding: 4
                wrapMode: Text.Wrap
                text: qsTr("Search the text of every note. Narrow it down with filters:")
                color: Theme.fgDim
                font.pixelSize: 13
            }
            Repeater {
                model: [
                    { code: "tag:recipes", text: qsTr("notes with a tag") },
                    { code: "path:Projects", text: qsTr("notes in a folder") },
                    { code: "file:todo", text: qsTr("notes whose name contains it") },
                    { code: "\"two words\"", text: qsTr("quotes for values with spaces") }
                ]
                delegate: Row {
                    required property var modelData
                    leftPadding: 4
                    spacing: 8
                    Rectangle {
                        width: codeText.implicitWidth + 14
                        height: 22
                        radius: 11
                        color: Theme.surface
                        Text { id: codeText; anchors.centerIn: parent; text: modelData.code; color: Theme.cyan; font.pixelSize: 12; font.family: "monospace" }
                    }
                    Text { anchors.verticalCenter: parent.verticalCenter; text: modelData.text; color: Theme.muted; font.pixelSize: 12 }
                }
            }
        }

        ListView {
            id: results
            WheelScroll { view: results; parent: results }
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 1
            boundsBehavior: Flickable.StopAtBounds
            model: panel.rows
            ScrollBar.vertical: ThinScrollBar {}

            delegate: Item {
                id: row
                required property var modelData
                required property int index
                readonly property bool isNote: modelData.kind === "note"
                width: ListView.view.width - 6
                height: isNote ? 36 : matchText.implicitHeight + 10

                Rectangle {
                    anchors.fill: parent
                    radius: rowMouse.pressed ? Theme.radiusPressed : (row.isNote ? height / 2 : 10)
                    color: rowHover.hovered ? Theme.surface : "transparent"
                    Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                }

                // note header
                Row {
                    visible: row.isNote
                    x: 6
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: panel.result.hasText === true
                        name: "chevron"; size: 14; color: Theme.muted
                        rotation: row.isNote && panel.collapsed[row.modelData.note.path] ? 0 : 90
                        Behavior on rotation { NumberAnimation { duration: Theme.fast } }
                    }
                    Icon { anchors.verticalCenter: parent.verticalCenter; name: "note"; size: 15; color: Theme.blue }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.isNote ? row.modelData.note.name : ""
                        color: Theme.fg
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                        width: Math.min(implicitWidth, row.width - 120 - folderText.implicitWidth)
                    }
                    Text {
                        id: folderText
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.isNote && row.modelData.note.folder !== "" ? row.modelData.note.folder : ""
                        color: Theme.muted
                        font.pixelSize: 11
                        elide: Text.ElideMiddle
                        width: Math.min(implicitWidth, 90)
                    }
                }
                Rectangle {
                    visible: row.isNote && panel.result.hasText === true && !rowHover.hovered
                    anchors.right: parent.right
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    height: 20
                    width: Math.max(22, countText.implicitWidth + 12)
                    radius: 10
                    color: Theme.surfaceHi2
                    Text { id: countText; anchors.centerIn: parent; text: row.isNote ? row.modelData.note.count : ""; color: Theme.fgDim; font.pixelSize: 11 }
                }

                // a match: line number and the line with the match highlighted
                Text {
                    id: matchText
                    visible: !row.isNote
                    x: 26
                    width: row.width - x - 8
                    anchors.verticalCenter: parent.verticalCenter
                    wrapMode: Text.Wrap
                    textFormat: Text.RichText
                    font.pixelSize: 12
                    color: Theme.fgDim
                    text: {
                        if (row.modelData.kind === "more")
                            return "<font color='" + Theme.muted + "'>" + qsTr("%1 more in this note").arg(row.modelData.more) + "</font>"
                        if (row.isNote) return ""
                        const m = row.modelData.match
                        let hit = "<span style='background-color:" + Theme.selectionStrong + "; color:" + Theme.fg + "'>"
                                  + panel.esc(m.hit) + "</span>"
                        if (m.replacement !== undefined)
                            hit = "<s><font color='" + Theme.red + "'>" + panel.esc(m.hit) + "</font></s>"
                                  + "<font color='" + Theme.green + "'>" + panel.esc(m.replacement) + "</font>"
                        return "<font color='" + Theme.muted + "'>" + m.line + "</font>&nbsp;&nbsp;"
                               + panel.esc(m.pre) + hit + panel.esc(m.post)
                    }
                }

                HoverHandler { id: rowHover }
                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        const d = row.modelData
                        if (d.kind === "note") {
                            if (panel.result.hasText) panel.toggleCollapsed(d.note.path)
                            else panel.openNote(d.note.path)
                        } else if (d.kind === "match") {
                            panel.openMatch(d.note.path, d.match.start, d.match.length)
                        } else {
                            panel.openNote(d.note.path)
                        }
                    }
                }
                // on a hovered note: open it, or leave it out of the results
                Row {
                    visible: row.isNote && rowHover.hovered && panel.result.hasText === true
                    anchors.right: parent.right
                    anchors.rightMargin: 4
                    anchors.verticalCenter: parent.verticalCenter
                    IconButton { size: 28; iconSize: 14; icon: "external"; tooltip: qsTr("Open note"); onClicked: panel.openNote(row.modelData.note.path) }
                    IconButton { size: 28; iconSize: 14; icon: "close"; tooltip: qsTr("Leave out of results and Replace all"); onClicked: panel.exclude(row.modelData.note.path) }
                }
            }
        }
    }
}
