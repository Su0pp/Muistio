import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Muistio

// Older versions of a note: what changed since each one, and putting one back.
Popup {
    id: hd
    property string path
    property string current: ""          // the note's text now
    property var versions: []
    property int index: 0
    property string mode: "changes"      // "changes" | "text"
    readonly property var selected: versions.length > 0 ? versions[index] : null
    property string selectedText: ""
    property var rows: []

    signal restored()

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(1000, parent.width - 48)
    height: Math.min(740, parent.height - 48)
    modal: true
    focus: true
    padding: 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    Overlay.modal: Rectangle { color: "#80000000" }
    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 140 }
            NumberAnimation { property: "scale"; from: 0.95; to: 1; duration: 280; easing.type: Easing.OutBack }
        }
    }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }
    background: Rectangle { color: Theme.surfaceHi; radius: Theme.radiusXL; border.color: Theme.outline; border.width: 1 }

    function openFor(p) {
        path = p
        reload()
        open()
    }
    onOpened: versionList.forceActiveFocus()
    function reload() {
        current = NoteStore.readNote(path)
        const vs = NoteHistory.versions(path)
        for (const v of vs) v.stats = NoteHistory.diffStats(NoteHistory.versionText(v.id), current)
        versions = vs
        index = 0
        select(0)
    }
    function select(i) {
        index = i
        if (!selected) { selectedText = ""; rows = []; return }
        selectedText = NoteHistory.versionText(selected.id)
        rows = NoteHistory.diff(selectedText, current, 3)
        diffList.positionViewAtBeginning()
        textView.contentY = 0
    }
    function restore() {
        if (!selected) return
        if (NoteStore.restoreVersion(path, selected.id)) {
            restored()
            close()
        }
    }

    function when(ms) {
        const d = new Date(ms)
        const now = new Date()
        const day = 24 * 3600 * 1000
        const startToday = new Date(now.getFullYear(), now.getMonth(), now.getDate()).getTime()
        const time = d.toLocaleTimeString(Qt.locale(), "HH:mm")
        if (ms >= startToday) return qsTr("Today %1").arg(time)
        if (ms >= startToday - day) return qsTr("Yesterday %1").arg(time)
        if (d.getFullYear() === now.getFullYear()) return d.toLocaleDateString(Qt.locale(), "d MMM") + " " + time
        return d.toLocaleDateString(Qt.locale(), "d MMM yyyy") + " " + time
    }
    function ago(ms) {
        const s = Math.max(0, (Date.now() - ms) / 1000)
        if (s < 60) return qsTr("just now")
        if (s < 3600) return qsTr("%1 min ago").arg(Math.floor(s / 60))
        if (s < 86400) return Math.floor(s / 3600) === 1 ? qsTr("1 hour ago") : qsTr("%1 hours ago").arg(Math.floor(s / 3600))
        const days = Math.floor(s / 86400)
        return days === 1 ? qsTr("1 day ago") : qsTr("%1 days ago").arg(days)
    }
    function reasonText(r) {
        switch (r) {
        case "replace": return qsTr("Before replace")
        case "restore": return qsTr("Before restoring")
        case "outside": return qsTr("Before a change outside Muistio")
        case "links": return qsTr("Before link update")
        default: return ""
        }
    }

    contentItem: ColumnLayout {
        spacing: 0

        // header
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 20
            Layout.bottomMargin: 12
            spacing: 12
            Icon { name: "history"; size: 22; color: Theme.blue }
            Column {
                Layout.fillWidth: true
                Text {
                    text: qsTr("History")
                    color: Theme.fg
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                }
                Text {
                    text: hd.path.substring(hd.path.lastIndexOf("/") + 1).replace(/\.md$/i, "")
                          + (hd.versions.length > 0 ? "  ·  " + (hd.versions.length === 1 ? qsTr("1 earlier version")
                                                                                         : qsTr("%1 earlier versions").arg(hd.versions.length)) : "")
                    color: Theme.muted
                    font.pixelSize: 13
                }
            }
            Row {
                visible: hd.versions.length > 0
                spacing: 2
                Repeater {
                    model: [ { key: "changes", text: qsTr("Changes") }, { key: "text", text: qsTr("Full text") } ]
                    delegate: Rectangle {
                        required property var modelData
                        width: segText.implicitWidth + 28
                        height: 34
                        radius: hd.mode === modelData.key ? 17 : 10
                        color: hd.mode === modelData.key ? Theme.selectionStrong : (segHover.hovered ? Theme.surfaceHi2 : Theme.surface)
                        Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                        Text { id: segText; anchors.centerIn: parent; text: modelData.text; color: Theme.fg; font.pixelSize: 13; font.weight: Font.Medium }
                        HoverHandler { id: segHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: hd.mode = modelData.key }
                    }
                }
            }
            IconButton { icon: "close"; size: 36; iconSize: 18; onClicked: hd.close() }
        }

        // empty
        Column {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: hd.versions.length === 0
            spacing: 10
            Item { width: 1; height: 60 }
            Icon { anchors.horizontalCenter: parent.horizontalCenter; name: "history"; size: 40; color: Theme.outline }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(420, parent.width - 40)
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: Prefs.historyEnabled
                      ? qsTr("No earlier versions yet. While you edit, Muistio keeps a copy of how the note was every %1 minutes, and before bigger changes like replacing across notes.").arg(Prefs.historyInterval)
                      : qsTr("Note history is turned off in Settings.")
                color: Theme.muted
                font.pixelSize: 14
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 12
            Layout.rightMargin: 20
            visible: hd.versions.length > 0
            spacing: 12

            // versions
            ListView {
                id: versionList
                WheelScroll { view: versionList; parent: versionList }
                Layout.preferredWidth: 270
                Layout.fillHeight: true
                clip: true
                spacing: 2
                model: hd.versions
                currentIndex: hd.index
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ThinScrollBar {}
                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    readonly property bool sel: index === hd.index
                    width: ListView.view.width - 6
                    height: col.implicitHeight + 16
                    radius: sel ? 22 : 14
                    color: sel ? Theme.selection : (vHover.hovered ? Theme.surface : "transparent")
                    Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                    Column {
                        id: col
                        x: 14
                        width: parent.width - 28
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3
                        RowLayout {
                            width: parent.width
                            Text {
                                Layout.fillWidth: true
                                text: hd.when(modelData.time)
                                color: Theme.fg
                                font.pixelSize: 14
                                font.weight: sel ? Font.DemiBold : Font.Medium
                                elide: Text.ElideRight
                            }
                            Text {
                                text: "+" + modelData.stats.added
                                visible: modelData.stats.added > 0
                                color: Theme.green
                                font.pixelSize: 12
                            }
                            Text {
                                text: "−" + modelData.stats.removed
                                visible: modelData.stats.removed > 0
                                color: Theme.red
                                font.pixelSize: 12
                            }
                        }
                        Text {
                            width: parent.width
                            text: hd.ago(modelData.time) + "  ·  " + (modelData.words === 1 ? qsTr("1 word") : qsTr("%1 words").arg(modelData.words))
                            color: Theme.muted
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                        Text {
                            width: parent.width
                            visible: text !== ""
                            text: hd.reasonText(modelData.reason)
                            color: Theme.yellow
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }
                    }
                    HoverHandler { id: vHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: hd.select(index) }
                }
                Keys.onUpPressed: hd.select(Math.max(0, hd.index - 1))
                Keys.onDownPressed: hd.select(Math.min(hd.versions.length - 1, hd.index + 1))
            }

            // the selected version
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: Theme.radiusL
                color: Theme.bg
                clip: true

                // what's different now
                ListView {
                    id: diffList
                    WheelScroll { view: diffList; parent: diffList }
                    anchors.fill: parent
                    anchors.margins: 8
                    visible: hd.mode === "changes"
                    clip: true
                    model: hd.rows
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ThinScrollBar {}
                    header: Item {
                        width: diffList.width
                        height: hd.rows.length === 0 ? 120 : 34
                        Text {
                            x: 10
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - 20
                            wrapMode: Text.Wrap
                            horizontalAlignment: hd.rows.length === 0 ? Text.AlignHCenter : Text.AlignLeft
                            text: hd.rows.length === 0 || (hd.selected && hd.selected.stats.added + hd.selected.stats.removed === 0)
                                  ? qsTr("This version is the same as the note now.")
                                  : qsTr("<font color='%1'>−</font> only in this version     <font color='%2'>+</font> added since")
                                        .arg(Theme.red).arg(Theme.green)
                            textFormat: Text.StyledText
                            color: Theme.muted
                            font.pixelSize: 12
                        }
                    }
                    delegate: Rectangle {
                        required property var modelData
                        width: ListView.view.width - 6
                        height: modelData.kind === "skip" ? 28 : Math.max(22, lineText.implicitHeight + 4)
                        radius: 4
                        color: modelData.kind === "add" ? Qt.rgba(Theme.green.r, Theme.green.g, Theme.green.b, 0.13)
                             : modelData.kind === "del" ? Qt.rgba(Theme.red.r, Theme.red.g, Theme.red.b, 0.13)
                             : "transparent"
                        Text {
                            id: sign
                            x: 8
                            y: 2
                            text: modelData.kind === "add" ? "+" : modelData.kind === "del" ? "−" : ""
                            color: modelData.kind === "add" ? Theme.green : Theme.red
                            font.pixelSize: 13
                            font.family: "monospace"
                        }
                        Text {
                            id: lineText
                            x: 26
                            y: 2
                            width: parent.width - 34
                            visible: modelData.kind !== "skip"
                            text: modelData.kind === "skip" ? "" : (modelData.text === "" ? " " : modelData.text)
                            wrapMode: Text.WrapAnywhere
                            textFormat: Text.PlainText
                            color: modelData.kind === "same" ? Theme.muted : Theme.fg
                            font.pixelSize: 13
                            font.family: "monospace"
                        }
                        Text {
                            visible: modelData.kind === "skip"
                            anchors.centerIn: parent
                            text: modelData.count === 1 ? qsTr("· 1 unchanged line ·") : qsTr("· %1 unchanged lines ·").arg(modelData.count)
                            color: Theme.outline
                            font.pixelSize: 12
                        }
                    }
                }

                // the whole version
                Flickable {
                    id: textView
                    WheelScroll { view: textView; parent: textView }
                    anchors.fill: parent
                    anchors.margins: 16
                    visible: hd.mode === "text"
                    clip: true
                    contentHeight: fullText.contentHeight
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ThinScrollBar {}
                    TextEdit {
                        id: fullText
                        width: textView.width - 10
                        readOnly: true
                        selectByMouse: true
                        wrapMode: TextEdit.Wrap
                        textFormat: TextEdit.PlainText
                        text: hd.selectedText
                        color: Theme.fg
                        selectionColor: Theme.selectionStrong
                        selectedTextColor: Theme.fg
                        font.pixelSize: 14
                        font.family: "monospace"
                    }
                }
            }
        }

        // actions
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 20
            Layout.topMargin: 14
            spacing: 8
            visible: hd.versions.length > 0
            TextButton {
                text: qsTr("Delete this version")
                danger: true
                onClicked: {
                    if (!hd.selected) return
                    NoteHistory.deleteVersion(hd.selected.id)
                    const keep = hd.index
                    hd.reload()
                    if (hd.versions.length > 0) hd.select(Math.min(keep, hd.versions.length - 1))
                }
            }
            Item { Layout.fillWidth: true }
            FilledButton {
                text: qsTr("Copy text")
                icon: "copy"
                tonal: true
                onClicked: NoteStore.copyText(hd.selectedText)
            }
            FilledButton {
                text: qsTr("Restore this version")
                icon: "history"
                tooltip: qsTr("The note as it is now is kept in history first")
                onClicked: hd.restore()
            }
        }
    }
}
