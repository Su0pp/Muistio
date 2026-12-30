import QtQuick
import QtQuick.Controls
import Muistio

// Ctrl+P: run any command by name
Popup {
    id: cp
    // [{ title, icon, id: its name in Keymap, or `like` one that does the same,
    //    run: function, available: function }]
    function keysFor(c) { return (c.id && Keymap.names[c.id]) || (c.like && Keymap.names[c.like]) || "" }
    property var commands: []
    property var items: []
    property int index: 0
    readonly property string query: field.text.trim().toLowerCase()

    parent: Overlay.overlay
    x: Math.round((parent.width - width) / 2)
    y: Math.min(110, parent.height * 0.12)
    width: Math.min(620, parent.width - 48)
    modal: true
    focus: true
    padding: 10
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    Overlay.modal: Rectangle { color: "#80000000" }

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 140 }
            NumberAnimation { property: "scale"; from: 0.94; to: 1; duration: 280; easing.type: Easing.OutBack }
        }
    }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }
    background: Rectangle { color: Theme.surfaceHi; radius: Theme.radiusXL; border.color: Theme.outline; border.width: 1 }

    function score(title) {
        const t = title.toLowerCase()
        const q = query
        if (q === "") return 1
        if (t.startsWith(q)) return 1000 - t.length
        const words = t.split(/\s+/)
        if (words.some(w => w.startsWith(q))) return 700 - t.length
        if (t.indexOf(q) >= 0) return 500 - t.length
        let qi = 0, gaps = 0, last = -1
        for (let i = 0; i < t.length && qi < q.length; ++i)
            if (t[i] === q[qi]) { if (last >= 0) gaps += i - last - 1; last = i; ++qi }
        return qi === q.length ? Math.max(1, 200 - gaps * 4) : -1
    }
    function refresh() {
        const scored = []
        for (const c of commands) {
            if (c.available && !c.available()) continue
            const s = score(c.title)
            if (s >= 0) scored.push({ s: s, c: c })
        }
        if (query !== "") scored.sort((a, b) => b.s - a.s)
        items = scored.map(x => x.c)
        index = 0
    }
    function runCurrent() {
        if (items.length === 0) return
        const c = items[index]
        close()
        Qt.callLater(c.run)
    }

    onOpened: { field.text = ""; refresh(); field.forceActiveFocus() }

    contentItem: Column {
        spacing: 8
        Rectangle {
            width: parent.width
            height: 52
            radius: 26
            color: Theme.bg
            Icon { x: 18; anchors.verticalCenter: parent.verticalCenter; name: "command"; color: Theme.purple; size: 19 }
            TextField {
                id: field
                anchors.fill: parent
                leftPadding: 50
                rightPadding: 16
                placeholderText: qsTr("Type a command…")
                placeholderTextColor: Theme.muted
                color: Theme.fg
                selectionColor: Theme.selectionStrong
                selectedTextColor: Theme.fg
                persistentSelection: true
                font.pixelSize: 16
                background: null
                onTextChanged: cp.refresh()
                Keys.onUpPressed: cp.index = Math.max(0, cp.index - 1)
                Keys.onDownPressed: cp.index = Math.min(cp.items.length - 1, cp.index + 1)
                Keys.onReturnPressed: cp.runCurrent()
                Keys.onEnterPressed: cp.runCurrent()
                TextMenuArea {}
            }
        }
        ListView {
            id: list
            WheelScroll { view: list; parent: list }
            width: parent.width
            height: Math.min(contentHeight, 400)
            clip: true
            model: cp.items
            currentIndex: cp.index
            boundsBehavior: Flickable.StopAtBounds
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
            ScrollBar.vertical: ThinScrollBar {}
            delegate: Rectangle {
                required property var modelData
                required property int index
                readonly property bool current: index === cp.index
                width: ListView.view.width
                height: 44
                radius: current ? 22 : 14
                color: current ? Theme.selection : (hov.hovered ? Theme.surfaceHi2 : "transparent")
                Behavior on radius { NumberAnimation { duration: 220; easing.type: Easing.OutBack } }
                Icon {
                    x: 16
                    anchors.verticalCenter: parent.verticalCenter
                    name: modelData.icon || "command"
                    size: 18
                    color: current ? Theme.blue : Theme.muted
                }
                Text {
                    x: 48
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - x - keyChip.width - 24
                    text: modelData.title
                    elide: Text.ElideRight
                    color: Theme.fg
                    font.pixelSize: 14
                    font.weight: current ? Font.Medium : Font.Normal
                }
                Rectangle {
                    id: keyChip
                    visible: keyText.text !== ""
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    height: 24
                    width: visible ? keyText.implicitWidth + 16 : 0
                    radius: 8
                    color: Theme.bg
                    border.color: Theme.outline
                    Text { id: keyText; anchors.centerIn: parent; text: cp.keysFor(modelData); color: Theme.fgDim; font.pixelSize: 11 }
                }
                HoverHandler { id: hov }
                TapHandler { onTapped: { cp.index = index; cp.runCurrent() } }
            }
        }
        Text {
            visible: cp.items.length === 0
            x: 14
            text: qsTr("No matching commands")
            color: Theme.muted
            font.pixelSize: 13
        }
    }
}
