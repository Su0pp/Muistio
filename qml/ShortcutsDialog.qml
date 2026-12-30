import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Muistio

// Keyboard shortcuts: click one and press the new keys
Popup {
    id: dlg
    signal resetAll()
    property string recordId: ""        // the action waiting for keys
    property int recordIndex: -1        // which of its shortcuts; -1 adds one
    property string problem: ""
    property var taken: null            // {sequence, id, title}: it belongs to another action

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(720, parent.width - 48)
    height: Math.min(760, parent.height - 48)
    modal: true
    focus: true
    padding: 20
    closePolicy: recordId !== "" ? Popup.CloseOnPressOutside : Popup.CloseOnEscape | Popup.CloseOnPressOutside
    Overlay.modal: Rectangle { color: "#80000000" }
    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 150 }
            NumberAnimation { property: "scale"; from: 0.93; to: 1; duration: 300; easing.type: Easing.OutBack }
        }
    }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }
    background: Rectangle { color: Theme.surfaceHi; radius: Theme.radiusXL; border.color: Theme.outline; border.width: 1 }

    onOpened: { filter.text = ""; filter.forceActiveFocus() }
    onClosed: stop()

    function record(id, index) {
        recordId = id
        recordIndex = index
        problem = ""
        taken = null
        catcher.forceActiveFocus()
    }
    function stop() { recordId = ""; problem = ""; taken = null; if (opened) filter.forceActiveFocus() }
    function pressed(sequence) {
        const r = Keymap.check(recordId, sequence)
        problem = r.problem || ""
        taken = r.id ? { sequence: sequence, id: r.id, title: r.title } : null
        if (problem === "" && !taken) use(sequence)
    }
    function use(sequence) { const id = recordId, i = recordIndex; stop(); Keymap.assign(id, i, sequence) }

    // the rows shown: groups, then what matches the filter by name or by keys
    readonly property var rows: {
        const q = filter.text.trim().toLowerCase(), out = []
        let group = ""
        for (const a of Keymap.actions) {
            if (q !== "" && a.title.toLowerCase().indexOf(q) < 0 && a.group.toLowerCase().indexOf(q) < 0
                && !a.names.some(n => n.toLowerCase().indexOf(q) >= 0)) continue
            if (a.group !== group) { group = a.group; out.push({ header: group }) }
            out.push(a)
        }
        return out
    }
    // keeps the place in the list when a shortcut changes
    onRowsChanged: {
        const y = list.contentY, same = list.count === rows.length
        list.model = rows
        if (same) { list.forceLayout(); list.contentY = Math.max(0, Math.min(y, list.contentHeight - list.height)) }
    }

    contentItem: ColumnLayout {
        spacing: 14

        // takes every key while a shortcut is being recorded, before anything else sees it
        Item {
            id: catcher
            Layout.preferredHeight: 0
            Keys.onShortcutOverride: (e) => e.accepted = dlg.recordId !== ""
            Keys.onPressed: (e) => {
                if (dlg.recordId === "") return
                e.accepted = true
                if (e.isAutoRepeat) return
                if (e.key === Qt.Key_Escape && !(e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))) { dlg.stop(); return }
                if (dlg.taken && (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && e.modifiers === Qt.NoModifier) { dlg.use(dlg.taken.sequence); return }
                const s = Keymap.sequence(e.key, e.modifiers)
                if (s !== "") dlg.pressed(s)
            }
            onActiveFocusChanged: if (!activeFocus && dlg.recordId !== "") dlg.stop()
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: -14
            Text { Layout.fillWidth: true; text: qsTr("Keyboard shortcuts"); color: Theme.fg; font.pixelSize: 22; font.weight: Font.DemiBold }
            TextButton {
                visible: Keymap.customized
                text: qsTr("Reset all")
                onClicked: dlg.resetAll()
            }
            IconButton { icon: "close"; size: 36; iconSize: 16; onClicked: dlg.close() }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            radius: filter.activeFocus ? Theme.radiusL : height / 2
            color: Theme.bg
            border.width: 1.5
            border.color: filter.activeFocus ? Theme.blue : "transparent"
            Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
            Icon { x: 16; anchors.verticalCenter: parent.verticalCenter; name: "search"; size: 17; color: filter.activeFocus ? Theme.blue : Theme.muted }
            TextField {
                id: filter
                anchors.fill: parent
                leftPadding: 44
                rightPadding: 16
                placeholderText: qsTr("Find an action, or a shortcut like Ctrl+E")
                placeholderTextColor: Theme.muted
                color: Theme.fg
                selectionColor: Theme.selectionStrong
                selectedTextColor: Theme.fg
                font.pixelSize: 14
                background: null
                TextMenuArea {}
            }
        }

        ListView {
            id: list
            WheelScroll { view: list; parent: list }
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 4
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ThinScrollBar {}

            Text {
                anchors.centerIn: parent
                visible: list.count === 0
                text: qsTr("Nothing matches “%1”").arg(filter.text)
                color: Theme.muted
                font.pixelSize: 14
            }

            delegate: Item {
                id: row
                required property var modelData
                readonly property bool isHeader: modelData.header !== undefined
                readonly property bool recording: !isHeader && dlg.recordId === modelData.id
                width: ListView.view.width - 8
                height: isHeader ? 34 : recording && (dlg.problem !== "" || dlg.taken) ? 88 : 46

                Text {
                    visible: row.isHeader
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 4
                    x: 6
                    text: row.modelData.header || ""
                    color: Theme.purple
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    font.capitalization: Font.AllUppercase
                    font.letterSpacing: 0.8
                }
                Rectangle {
                    visible: !row.isHeader
                    anchors.fill: parent
                    radius: 16
                    color: Theme.bg
                    border.width: row.recording ? 1.5 : 0
                    border.color: Theme.blue
                }
                HoverHandler { id: hov; enabled: !row.isHeader }

                Text {
                    visible: !row.isHeader
                    x: 16
                    height: 46
                    width: parent.width - keyRow.width - 40
                    verticalAlignment: Text.AlignVCenter
                    text: row.modelData.title || ""
                    color: Theme.fg
                    font.pixelSize: 14
                    elide: Text.ElideRight
                }

                Row {
                    id: keyRow
                    visible: !row.isHeader
                    anchors.right: parent.right
                    anchors.rightMargin: 8
                    height: 46
                    spacing: 6

                    IconButton {
                        visible: row.modelData.custom === true && !row.recording
                        anchors.verticalCenter: parent.verticalCenter
                        size: 28; iconSize: 14
                        icon: "undo"
                        tooltip: qsTr("Back to the default")
                        onClicked: Keymap.reset(row.modelData.id)
                    }
                    Repeater {
                        model: row.isHeader ? [] : row.modelData.names
                        delegate: Rectangle {
                            id: keyChip
                            required property var modelData
                            required property int index
                            readonly property bool active: row.recording && dlg.recordIndex === index
                            anchors.verticalCenter: parent.verticalCenter
                            height: 30
                            width: keyText.implicitWidth + 24 + (removeArea.visible ? 18 : 0)
                            radius: active || keyMouse.pressed ? 8 : 15
                            color: active ? Theme.selectionStrong : keyMouse.containsMouse || removeArea.containsMouse ? Theme.surfaceHi2 : Theme.surface
                            Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                            Behavior on color { ColorAnimation { duration: Theme.fast } }
                            Text {
                                id: keyText
                                x: 12
                                anchors.verticalCenter: parent.verticalCenter
                                text: keyChip.active ? qsTr("Press keys…") : keyChip.modelData
                                color: keyChip.active ? Theme.fg : row.modelData.custom ? Theme.green : Theme.blue
                                font.pixelSize: 13
                                font.weight: Font.Medium
                            }
                            MouseArea {
                                id: keyMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: keyChip.active ? dlg.stop() : dlg.record(row.modelData.id, keyChip.index)
                            }
                            MouseArea {
                                id: removeArea
                                visible: hov.hovered && !row.recording
                                anchors.right: parent.right
                                width: 26
                                height: parent.height
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: Keymap.remove(row.modelData.id, keyChip.index)
                                Icon { anchors.centerIn: parent; anchors.horizontalCenterOffset: -2; name: "close"; size: 11; strokeWidth: 2.4; color: removeArea.containsMouse ? Theme.red : Theme.muted }
                                Tip { visible: removeArea.containsMouse; text: qsTr("Remove this shortcut") }
                            }
                        }
                    }
                    // a new one, while it's being pressed
                    Rectangle {
                        visible: row.recording && dlg.recordIndex < 0
                        anchors.verticalCenter: parent.verticalCenter
                        height: 30
                        width: newText.implicitWidth + 24
                        radius: 8
                        color: Theme.selectionStrong
                        Text { id: newText; anchors.centerIn: parent; text: qsTr("Press keys…"); color: Theme.fg; font.pixelSize: 13; font.weight: Font.Medium }
                    }
                    IconButton {
                        visible: !row.recording
                        opacity: hov.hovered || (row.modelData.names || []).length === 0 ? 1 : 0
                        anchors.verticalCenter: parent.verticalCenter
                        size: 30; iconSize: 15
                        icon: "plus"
                        tooltip: (row.modelData.names || []).length === 0 ? qsTr("Add a shortcut") : qsTr("Add another shortcut")
                        onClicked: dlg.record(row.modelData.id, -1)
                    }
                    IconButton {
                        visible: row.recording
                        anchors.verticalCenter: parent.verticalCenter
                        size: 30; iconSize: 13
                        icon: "close"
                        tooltip: qsTr("Cancel (Esc)")
                        onClicked: dlg.stop()
                    }
                }

                // why it can't be used, or whose it is
                RowLayout {
                    visible: row.recording && (dlg.problem !== "" || dlg.taken !== null)
                    x: 16
                    y: 44
                    width: parent.width - 24
                    height: 38
                    Text {
                        Layout.fillWidth: true
                        text: dlg.taken ? qsTr("%1 is used for “%2”").arg(Keymap.display(dlg.taken.sequence)).arg(dlg.taken.title) : dlg.problem
                        color: Theme.orange
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }
                    FilledButton {
                        visible: dlg.taken !== null
                        implicitHeight: 32
                        text: qsTr("Use it here")
                        onClicked: dlg.use(dlg.taken.sequence)
                    }
                }
            }
        }
    }
}
