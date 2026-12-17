import QtQuick
import QtQuick.Controls

// Styled cut/copy/paste menu for any text field or text edit
MMenu {
    id: m
    property Item target
    readonly property bool editable: target !== null && !target.readOnly
    readonly property bool hasSelection: target !== null && target.selectedText.length > 0

    MAction { text: qsTr("Undo"); iconName: "undo"; enabled: m.editable && m.target.canUndo; onTriggered: m.target.undo() }
    MAction { text: qsTr("Redo"); iconName: "redo"; enabled: m.editable && m.target.canRedo; onTriggered: m.target.redo() }
    MenuSeparator { contentItem: Rectangle { implicitHeight: 1; color: Theme.outline } }
    MAction { text: qsTr("Cut"); iconName: "cut"; enabled: m.editable && m.hasSelection; onTriggered: m.target.cut() }
    MAction { text: qsTr("Copy"); iconName: "copy"; enabled: m.hasSelection; onTriggered: m.target.copy() }
    MAction { text: qsTr("Paste"); iconName: "paste"; enabled: m.editable && m.target.canPaste; onTriggered: m.target.paste() }
    MAction {
        text: qsTr("Delete"); iconName: "trash"
        enabled: m.editable && m.hasSelection
        onTriggered: m.target.remove(m.target.selectionStart, m.target.selectionEnd)
    }
    MenuSeparator { contentItem: Rectangle { implicitHeight: 1; color: Theme.outline } }
    MAction { text: qsTr("Select all"); iconName: "selectAll"; enabled: m.target !== null && m.target.length > 0; onTriggered: m.target.selectAll() }
}
