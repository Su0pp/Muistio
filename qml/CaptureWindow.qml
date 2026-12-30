import QtQuick
import QtQuick.Controls
import Muistio

// Quick capture (muistio --capture): one line, saved with Enter. The size is
// fixed, which tiling compositors take as a sign to let the window float.
Window {
    id: cw
    title: qsTr("Quick capture")
    width: 580
    height: 132
    minimumWidth: width; maximumWidth: width
    minimumHeight: height; maximumHeight: height
    flags: Qt.Dialog | Qt.FramelessWindowHint
    transientParent: null           // it opens where you are, not where the main window is
    color: "transparent"

    property var preview: ({})
    property string note: ""        // shown for a moment after adding with Ctrl+Enter
    signal finished()

    function start() {
        field.text = ""
        note = ""
        update_()
        show()
        raise()
        requestActivate()
        field.forceActiveFocus()
    }
    function update_() { preview = NoteStore.capturePreview(field.text) }
    function submit(more) {
        if (field.text.trim() === "") { if (!more) finished(); return }
        const r = NoteStore.capture(field.text)
        if (!r.ok) { note = qsTr("Couldn't save that"); return }
        if (!more) { finished(); return }
        field.text = ""
        note = qsTr("Added to %1").arg(r.name)
        noteTimer.restart()
    }
    Timer { id: noteTimer; interval: 2000; onTriggered: cw.note = "" }

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusXL
        color: Theme.bg
        border.color: Theme.outline
        border.width: 1

        Rectangle {
            id: box
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: 16
            height: 52
            radius: 16
            color: Theme.surface
            border.width: 1.5
            border.color: Theme.blue
            Icon { x: 18; anchors.verticalCenter: parent.verticalCenter; name: "pencil"; size: 18; color: Theme.blue }
            TextField {
                id: field
                anchors.fill: parent
                leftPadding: 48
                rightPadding: 16
                placeholderText: qsTr("Write something…")
                placeholderTextColor: Theme.muted
                color: Theme.fg
                selectionColor: Theme.selectionStrong
                selectedTextColor: Theme.fg
                font.pixelSize: 16
                background: null
                onTextChanged: cw.update_()
                Keys.onEscapePressed: cw.finished()
                Keys.onReturnPressed: (e) => cw.submit((e.modifiers & Qt.ControlModifier) !== 0)
                Keys.onEnterPressed: (e) => cw.submit((e.modifiers & Qt.ControlModifier) !== 0)
            }
        }
        Row {
            anchors.left: parent.left
            anchors.leftMargin: 22
            anchors.verticalCenter: hint.verticalCenter
            spacing: 10
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: cw.note !== "" ? cw.note
                    : cw.preview.name ? qsTr("To “%1”").arg(cw.preview.name) : qsTr("To today's note")
                color: cw.note !== "" ? Theme.green : Theme.fgDim
                font.pixelSize: 13
                width: Math.min(implicitWidth, 200)
                elide: Text.ElideRight
            }
            DueChip {
                anchors.verticalCenter: parent.verticalCenter
                visible: (cw.preview.iso || "") !== ""
                label: visible ? NoteStore.dueLabel(cw.preview.iso) : ""
                state_: visible ? When.dueState(cw.preview.iso, false) : "later"
                clickable: false
            }
        }
        Text {
            id: hint
            anchors.right: parent.right
            anchors.rightMargin: 22
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 21
            text: qsTr("↵ save  ·  Ctrl+↵ save and write another  ·  Esc")
            color: Theme.muted
            font.pixelSize: 11
        }
    }
}
