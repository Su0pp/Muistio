import QtQuick
import QtQuick.Controls
import Muistio

// Pick a template: for a new note (then asks for its title) or to insert into the open one
Popup {
    id: tp
    property bool inserting: false
    property string where           // the folder a new note goes into
    property var items: []
    property int index: 0
    property var picked: null       // the template, once chosen for a new note
    readonly property bool none: picked === null && items.length === 0 && field.text.trim() === ""

    signal insertChosen(string templatePath)
    signal newChosen(string templatePath, string title, string where)

    parent: Overlay.overlay
    x: Math.round((parent.width - width) / 2)
    y: Math.min(110, parent.height * 0.12)
    width: Math.min(560, parent.width - 48)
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

    function openToInsert() { inserting = true; open() }
    function openForNew(folder) { inserting = false; where = folder; open() }

    function refresh() {
        if (picked !== null) return
        const q = field.text.trim().toLowerCase()
        items = NoteStore.templates().filter(t => t.name.toLowerCase().indexOf(q) >= 0)
        index = 0
    }
    function accept() {
        if (picked !== null) {
            const t = picked.path, title = field.text.trim()
            close()
            newChosen(t, title, where)
        } else if (items.length > 0) {
            const t = items[index]
            if (inserting) { close(); insertChosen(t.path) }
            else { picked = t; field.text = "" }
        } else if (none) {
            addExamples()
        }
    }
    function back() { picked = null; field.text = ""; refresh() }
    function addExamples() { if (NoteStore.addExampleTemplates()) refresh() }

    onAboutToShow: { picked = null; field.text = ""; refresh() }
    onOpened: field.forceActiveFocus()

    contentItem: Column {
        spacing: 8

        Rectangle {
            width: parent.width
            height: 52
            radius: 26
            color: Theme.bg
            Icon { x: 18; anchors.verticalCenter: parent.verticalCenter; name: tp.picked ? "noteAdd" : "template"; color: Theme.blue; size: 20 }
            TextField {
                id: field
                anchors.fill: parent
                leftPadding: 50
                rightPadding: 16
                placeholderText: tp.picked ? qsTr("Title of the new note")
                               : tp.inserting ? qsTr("Insert a template") : qsTr("New note from a template")
                placeholderTextColor: Theme.muted
                color: Theme.fg
                selectionColor: Theme.selectionStrong
                selectedTextColor: Theme.fg
                font.pixelSize: 16
                background: null
                onTextChanged: tp.refresh()
                Keys.onUpPressed: tp.index = Math.max(0, tp.index - 1)
                Keys.onDownPressed: tp.index = Math.min(tp.items.length - 1, tp.index + 1)
                Keys.onReturnPressed: tp.accept()
                Keys.onEnterPressed: tp.accept()
                Keys.onPressed: (event) => {
                    if (event.key === Qt.Key_Backspace && text === "" && tp.picked !== null) {
                        tp.back()
                        event.accepted = true
                    }
                }
                TextMenuArea {}
            }
        }

        ListView {
            id: list
            WheelScroll { view: list; parent: list }
            visible: tp.picked === null && count > 0
            width: parent.width
            height: Math.min(contentHeight, 380)
            clip: true
            model: tp.items
            currentIndex: tp.index
            boundsBehavior: Flickable.StopAtBounds
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
            ScrollBar.vertical: ThinScrollBar {}
            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                width: ListView.view.width
                height: 56
                radius: index === tp.index ? 28 : 16
                color: index === tp.index ? Theme.selection : (hov.hovered ? Theme.surfaceHi2 : "transparent")
                Behavior on radius { NumberAnimation { duration: 220; easing.type: Easing.OutBack } }
                Icon {
                    x: 18
                    anchors.verticalCenter: parent.verticalCenter
                    name: "template"
                    size: 18
                    color: row.index === tp.index ? Theme.blue : Theme.muted
                }
                Column {
                    x: 50
                    width: parent.width - x - 20
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Text {
                        width: parent.width
                        text: row.modelData.name
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: Theme.fg
                        font.pixelSize: 15
                        font.weight: row.index === tp.index ? Font.Medium : Font.Normal
                    }
                    Text {
                        width: parent.width
                        visible: text !== ""
                        text: row.modelData.preview
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: Theme.muted
                        font.pixelSize: 12
                    }
                }
                HoverHandler { id: hov }
                TapHandler { onTapped: { tp.index = row.index; tp.accept(); field.forceActiveFocus() } }
            }
        }

        // nothing here yet
        Column {
            visible: tp.none
            width: parent.width
            topPadding: 14
            bottomPadding: 14
            spacing: 14
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                leftPadding: 24
                rightPadding: 24
                text: qsTr("No templates yet. Any note in the “%1” folder is one.").arg(NoteStore.setting("templateFolder", "Templates") || "Templates")
                color: Theme.fgDim
                font.pixelSize: 14
            }
            FilledButton {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Add some examples")
                icon: "plus"
                onClicked: { tp.addExamples(); field.forceActiveFocus() }
            }
        }

        Text {
            x: 14
            text: tp.picked !== null ? qsTr("↵ to create from “%1”  ·  Backspace to go back").arg(tp.picked.name)
                : tp.none ? qsTr("Esc to close")
                : tp.items.length === 0 ? qsTr("No matching templates")
                : tp.inserting ? qsTr("↵ to insert  ·  Esc to close") : qsTr("↵ to choose  ·  Esc to close")
            color: Theme.muted
            font.pixelSize: 12
        }
    }
}
