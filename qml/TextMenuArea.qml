import QtQuick

// Drop inside a TextField/TextEdit to give it the styled right-click menu.
// Accepting the right press also stops newer Qt versions' unstyled default menu.
MouseArea {
    id: area
    property Item target: parent
    anchors.fill: parent
    acceptedButtons: Qt.RightButton
    onPressed: (mouse) => {
        target.forceActiveFocus()
        if (target.positionAt !== undefined) {
            const pos = target.positionAt(mouse.x, mouse.y)
            const inSel = target.selectionStart !== target.selectionEnd
                          && pos >= target.selectionStart && pos <= target.selectionEnd
            if (!inSel)
                target.cursorPosition = pos
        }
        menu.popup()
    }
    EditMenu { id: menu; target: area.target }
}
