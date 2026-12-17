import QtQuick
import QtQuick.Controls
import Muistio

// Ctrl+O: jump to any note by (fuzzy) name, or create one
Popup {
    id: qs
    property var items: []
    property int index: 0
    readonly property string query: field.text.trim()

    property bool openInNewTab: false
    signal chosen(string path, bool newTab)
    signal createRequested(string name)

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

    function refresh() {
        let r = query !== "" ? NoteStore.searchNotes(query, 50) : NoteStore.recentNotes()
        if (query === "" && r.length === 0) r = NoteStore.searchNotes("", 50)
        items = r
        index = 0
    }
    function accept(createNew, newTab) {
        if (createNew || items.length === 0) {
            if (query !== "") createRequested(query)
        } else {
            chosen(items[index].path, newTab === true)
        }
        close()
    }
    onClosed: Qt.callLater(() => openInNewTab = false)

    onOpened: { field.text = ""; refresh(); field.forceActiveFocus() }

    contentItem: Column {
        spacing: 8

        Rectangle {
            width: parent.width
            height: 52
            radius: 26
            color: Theme.bg
            Icon { x: 18; anchors.verticalCenter: parent.verticalCenter; name: "search"; color: Theme.blue; size: 20 }
            TextField {
                id: field
                anchors.fill: parent
                leftPadding: 50
                rightPadding: 16
                placeholderText: qsTr("Find or create a note…")
                placeholderTextColor: Theme.muted
                color: Theme.fg
                selectionColor: Theme.selectionStrong
                selectedTextColor: Theme.fg
                persistentSelection: true
                font.pixelSize: 16
                background: null
                onTextChanged: qs.refresh()
                Keys.onUpPressed: qs.index = Math.max(0, qs.index - 1)
                Keys.onDownPressed: qs.index = Math.min(qs.items.length - 1, qs.index + 1)
                Keys.onReturnPressed: (e) => qs.accept(e.modifiers & Qt.ShiftModifier, e.modifiers & Qt.ControlModifier)
                Keys.onEnterPressed: (e) => qs.accept(e.modifiers & Qt.ShiftModifier, e.modifiers & Qt.ControlModifier)
                TextMenuArea {}
            }
        }

        Text {
            x: 14
            visible: qs.query === "" && qs.items.length > 0
            text: qsTr("Recent")
            color: Theme.muted
            font.pixelSize: 12
            font.weight: Font.DemiBold
        }

        ListView {
            id: list
            WheelScroll { view: list; parent: list }
            width: parent.width
            height: Math.min(contentHeight, 380)
            clip: true
            model: qs.items
            currentIndex: qs.index
            boundsBehavior: Flickable.StopAtBounds
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
            ScrollBar.vertical: ThinScrollBar {}
            delegate: Rectangle {
                required property var modelData
                required property int index
                width: ListView.view.width
                height: 48
                radius: index === qs.index ? 24 : 14
                color: index === qs.index ? Theme.selection : (hov.hovered ? Theme.surfaceHi2 : "transparent")
                Behavior on radius { NumberAnimation { duration: 220; easing.type: Easing.OutBack } }
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    x: 16
                    spacing: 12
                    Icon { anchors.verticalCenter: parent.verticalCenter; name: "note"; size: 18; color: index === qs.index ? Theme.blue : Theme.muted }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.name
                        color: Theme.fg
                        font.pixelSize: 15
                        font.weight: index === qs.index ? Font.Medium : Font.Normal
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.folder
                        color: Theme.muted
                        font.pixelSize: 12
                    }
                }
                HoverHandler { id: hov }
                TapHandler { onTapped: { qs.index = index; qs.accept(false) } }
            }
        }

        Rectangle {
            visible: qs.query !== "" && qs.items.length === 0
            width: parent.width
            height: 48
            radius: 24
            color: Theme.selection
            Row {
                anchors.verticalCenter: parent.verticalCenter
                x: 16
                spacing: 12
                Icon { anchors.verticalCenter: parent.verticalCenter; name: "noteAdd"; size: 18; color: Theme.blue }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Create “%1”").arg(qs.query)
                    color: Theme.fg
                    font.pixelSize: 15
                }
            }
            TapHandler { onTapped: qs.accept(true) }
        }

        Text {
            x: 14
            text: qs.openInNewTab ? qsTr("Pick a note to open in a new tab  ·  Shift+↵ to create  ·  Esc to close")
                                  : qsTr("↑↓ to move  ·  ↵ to open  ·  Ctrl+↵ new tab  ·  Shift+↵ create  ·  Esc to close")
            color: Theme.muted
            font.pixelSize: 11
        }
    }
}
