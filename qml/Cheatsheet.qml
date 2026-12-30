import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Muistio

// F1: Markdown formatting and keyboard shortcuts at a glance
Popup {
    id: sheet
    property string tab: "format"

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(760, parent.width - 48)
    height: Math.min(680, parent.height - 48)
    modal: true
    focus: true
    padding: 20
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    Overlay.modal: Rectangle { color: "#80000000" }

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 150 }
            NumberAnimation { property: "scale"; from: 0.93; to: 1; duration: 300; easing.type: Easing.OutBack }
        }
    }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }
    background: Rectangle { color: Theme.surfaceHi; radius: Theme.radiusXL; border.color: Theme.outline; border.width: 1 }

    readonly property var formatting: [
        { group: qsTr("Text") },
        { code: "**bold**", html: "<b>bold</b>" },
        { code: "*italic*  or  _italic_", html: "<i>italic</i>" },
        { code: "~~strikethrough~~", html: "<s>strikethrough</s>" },
        { code: "==highlight==", html: "<span style='color:" + Theme.yellow + ";background:" + Theme.surfaceHi2 + "'>&nbsp;highlight&nbsp;</span>" },
        { code: "`inline code`", html: "<span style='color:" + Theme.cyan + ";font-family:monospace'>inline code</span>" },
        { group: qsTr("Headings") },
        { code: "# Heading 1", html: "<span style='color:" + Theme.blue + ";font-size:18px'><b>Heading 1</b></span>" },
        { code: "## Heading 2", html: "<span style='color:" + Theme.purple + ";font-size:16px'><b>Heading 2</b></span>" },
        { code: "### Heading 3 … ######", html: "<span style='color:" + Theme.cyan + "'><b>Heading 3</b></span>" },
        { group: qsTr("Links & tags") },
        { code: "[[Note name]]", html: "<span style='color:" + Theme.purple + "'><u>Note name</u></span>" },
        { code: "[[Note name|shown text]]", html: "<span style='color:" + Theme.purple + "'><u>shown text</u></span>" },
        { code: "[[Note name#Heading]]", html: "<span style='color:" + Theme.purple + "'><u>Note name › Heading</u></span>" },
        { code: qsTr("Point at a link"), html: qsTr("preview the note behind it") },
        { code: "[text](https://example.com)", html: "<span style='color:" + Theme.blue + "'><u>text</u></span>" },
        { code: "![[image.png]]", html: qsTr("embedded image (paste or drop one in)") },
        { code: "![[Note]]", html: qsTr("another note, shown in place (on a line of its own)") },
        { code: "![[Note#Heading]]", html: qsTr("just one section of another note") },
        { code: "#tag  #nested/tag", html: "<span style='color:" + Theme.cyan + "'>#tag</span>" },
        { group: qsTr("Lists") },
        { code: "- item", html: "• item" },
        { code: "1. item", html: "1. item" },
        { code: "- [ ] task", html: "☐ task" },
        { code: "- [x] done", html: "☑ <s style='color:" + Theme.muted + "'>done</s>" },
        { code: "- [ ] task @2026-12-31", html: qsTr("a due date; type @ and a day, like @friday") },
        { code: qsTr("Tab / Shift+Tab"), html: qsTr("indent / outdent a list item") },
        { code: qsTr("Alt+Up / Alt+Down"), html: qsTr("move an item, line or table row") },
        { group: qsTr("Blocks") },
        { code: "> quote", html: "<i style='color:" + Theme.fgDim + "'>quote</i>" },
        { code: "> [!tip] Title\n> text", html: qsTr("a callout: note, tip, warning, danger, question and more") },
        { code: "> [!note]- Title", html: qsTr("a callout that starts collapsed (+ starts open)") },
        { code: "> a quote with *style*", html: qsTr("styles combine: an italic word inside a quote") },
        { code: "***bold italic***", html: "<b><i>bold italic</i></b>" },
        { code: "```lang\ncode\n```", html: "<span style='color:" + Theme.green + ";font-family:monospace'>code block</span>" },
        { code: "| a | b |\n|---|---|\n| 1 | 2 |", html: qsTr("table") },
        { code: qsTr("Tab / Enter in a table"), html: qsTr("next cell / next row, adding rows at the end") },
        { code: "---", html: qsTr("horizontal line") },
        { code: "---\ntags: [a, b]\n---", html: qsTr("front matter (at the very top)") },
        { group: qsTr("Templates") },
        { code: "{{date}} {{time}} {{title}}", html: qsTr("filled in when a template is used") },
        { code: "{{date:dddd d MMMM}}", html: qsTr("a date in your own format") },
        { code: "{{yesterday}} {{tomorrow}}", html: qsTr("dates for linking daily notes") },
        { code: "{{cursor}}", html: qsTr("where typing starts") }
    ]

    readonly property var shortcuts: [
        { group: qsTr("Notes") },
        { keys: "Ctrl+N", what: qsTr("New note") },
        { keys: "Ctrl+Shift+K", what: qsTr("Hide or show finished tasks") },
        { keys: "Ctrl+Alt+N", what: qsTr("New note from a template") },
        { keys: "Ctrl+Shift+N", what: qsTr("New folder") },
        { keys: "Ctrl+Shift+D", what: qsTr("Today's daily note") },
        { keys: "F2", what: qsTr("Rename note") },
        { keys: "Ctrl+S", what: qsTr("Save now (it also autosaves)") },
        { group: qsTr("Finding") },
        { keys: "Ctrl+P", what: qsTr("Command palette") },
        { keys: "Ctrl+O", what: qsTr("Quick switcher") },
        { keys: "Ctrl+F", what: qsTr("Find in note") },
        { keys: "Ctrl+H", what: qsTr("Replace in note") },
        { keys: "Ctrl+Shift+H", what: qsTr("Note history") },
        { keys: "Ctrl+Shift+S", what: qsTr("Export as PDF or HTML") },
        { keys: "Ctrl+Shift+F", what: qsTr("Search all notes (tag: path: file: filters)") },
        { keys: "Ctrl+Shift+T", what: qsTr("All tasks") },
        { keys: "Ctrl+G", what: qsTr("Graph view") },
        { group: qsTr("Tabs & view") },
        { keys: "Ctrl+T", what: qsTr("New tab") },
        { keys: "Ctrl+W", what: qsTr("Close tab") },
        { keys: "Ctrl+Tab / Ctrl+Shift+Tab", what: qsTr("Next / previous tab") },
        { keys: "Ctrl+E", what: qsTr("Editing ↔ Reading view") },
        { keys: "Ctrl+Shift+E", what: qsTr("Split view") },
        { keys: "Ctrl+\\", what: qsTr("Toggle sidebar") },
        { keys: "Ctrl+Shift+B / O", what: qsTr("Links / Outline panel") },
        { group: qsTr("Editing") },
        { keys: "Ctrl+B / Ctrl+I", what: qsTr("Bold / italic") },
        { keys: "Ctrl+Enter", what: qsTr("Toggle checkbox") },
        { keys: "Ctrl+D", what: qsTr("Set a task's due date") },
        { keys: "[[", what: qsTr("Link to a note (with suggestions)") },
        { keys: "Ctrl+click", what: qsTr("Follow a link or tag") },
        { keys: "Ctrl+V", what: qsTr("Paste text, or an image as an attachment") },
        { keys: "F1", what: qsTr("This cheatsheet") }
    ]

    contentItem: ColumnLayout {
        spacing: 14

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: qsTr("Cheatsheet")
                color: Theme.fg
                font.pixelSize: 22
                font.weight: Font.DemiBold
            }
            Repeater {
                model: [ { key: "format", text: qsTr("Formatting") }, { key: "keys", text: qsTr("Shortcuts") } ]
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool on: sheet.tab === modelData.key
                    Layout.preferredHeight: 34
                    Layout.preferredWidth: tl.implicitWidth + 28
                    radius: on ? 17 : 10
                    color: on ? Theme.blue : (sm.containsMouse ? Theme.surfaceHi2 : Theme.bg)
                    Behavior on radius { NumberAnimation { duration: 220; easing.type: Easing.OutBack } }
                    Text { id: tl; anchors.centerIn: parent; text: modelData.text; color: parent.on ? Theme.onAccent : Theme.fgDim; font.pixelSize: 13; font.weight: Font.DemiBold }
                    MouseArea { id: sm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: sheet.tab = modelData.key }
                }
            }
            IconButton { icon: "close"; size: 34; iconSize: 16; onClicked: sheet.close() }
        }

        ListView {
            id: sheetList
            WheelScroll { view: sheetList; parent: sheetList }
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 4
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ThinScrollBar {}
            model: sheet.tab === "format" ? sheet.formatting : sheet.shortcuts
            delegate: Item {
                id: entry
                required property var modelData
                readonly property bool isGroup: modelData.group !== undefined
                width: ListView.view.width - 8
                height: isGroup ? 34 : Math.max(36, left.implicitHeight + 14)

                Text {
                    visible: entry.isGroup
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 4
                    x: 4
                    text: entry.modelData.group || ""
                    color: Theme.purple
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    font.capitalization: Font.AllUppercase
                    font.letterSpacing: 0.8
                }

                Rectangle {
                    visible: !entry.isGroup
                    anchors.fill: parent
                    radius: 14
                    color: Theme.bg
                }
                Rectangle {
                    id: left
                    visible: !entry.isGroup
                    x: 8
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(parent.width * 0.5, codeText.implicitWidth + 20)
                    implicitHeight: codeText.implicitHeight + 10
                    height: implicitHeight
                    radius: 9
                    color: Theme.surface
                    Text {
                        id: codeText
                        anchors.centerIn: parent
                        width: Math.min(implicitWidth, entry.width * 0.5 - 20)
                        text: entry.modelData.code !== undefined ? entry.modelData.code : (entry.modelData.keys || "")
                        color: entry.modelData.keys !== undefined ? Theme.blue : Theme.cyan
                        font.family: "monospace"
                        font.pixelSize: 13
                        wrapMode: Text.WrapAnywhere
                    }
                }
                Text {
                    visible: !entry.isGroup
                    x: parent.width * 0.52
                    width: parent.width * 0.46
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: entry.modelData.html !== undefined ? Text.RichText : Text.PlainText
                    text: entry.modelData.html !== undefined ? entry.modelData.html : (entry.modelData.what || "")
                    color: Theme.fg
                    font.pixelSize: 14
                    wrapMode: Text.Wrap
                }
            }
        }

        Text {
            text: qsTr("Tip: click the arrow next to a heading to collapse it. In live preview, the line you're on shows its Markdown.")
            color: Theme.muted
            font.pixelSize: 12
        }
    }
}
