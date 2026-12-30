import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Muistio

// Ctrl+, : everything applies at once and is remembered
Popup {
    id: page
    signal showCheatsheet()
    signal showShortcuts()

    property var templateList: []
    property string templateFolder
    property string dailyTemplate
    function loadTemplates() {
        templateFolder = NoteStore.setting("templateFolder", "Templates") || "Templates"
        dailyTemplate = NoteStore.setting("dailyTemplate", "")
        templateList = NoteStore.templates()
    }
    function setDailyTemplate(t) { NoteStore.setSetting("dailyTemplate", t); dailyTemplate = t }
    onAboutToShow: loadTemplates()

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(720, parent.width - 48)
    height: Math.min(760, parent.height - 48)
    modal: true
    focus: true
    padding: 0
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

    // ------------------------------------------------------------ pieces
    // a titled group of rows in one rounded container (M3 Expressive grouped list)
    component Group: Column {
        id: group
        property string title
        default property alias rows: box.data
        width: parent ? parent.width : 0
        spacing: 8
        Text {
            x: 6
            text: group.title
            color: Theme.purple
            font.pixelSize: 12
            font.weight: Font.DemiBold
            font.capitalization: Font.AllUppercase
            font.letterSpacing: 0.8
        }
        Rectangle {
            width: parent.width
            height: box.implicitHeight
            radius: 22
            color: Theme.bg
            Column { id: box; width: parent.width }
        }
    }

    // one setting: title + explanation on the left, its control on the right
    component SettingRow: Item {
        id: row
        property string title
        property string subtitle
        property bool divider: true
        default property alias control: slot.data
        width: parent ? parent.width : 0
        height: Math.max(64, texts.implicitHeight + 26)
        Rectangle {
            visible: row.divider
            anchors.top: parent.top
            x: 18
            width: parent.width - 36
            height: 1
            color: Theme.outlineDim
        }
        Column {
            id: texts
            anchors.left: parent.left
            anchors.leftMargin: 20
            anchors.right: slot.left
            anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            spacing: 3
            Text { width: parent.width; text: row.title; color: Theme.fg; font.pixelSize: 14; font.weight: Font.Medium; wrapMode: Text.Wrap }
            Text {
                visible: row.subtitle !== ""
                width: parent.width
                text: row.subtitle
                color: Theme.textMuted
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
        }
        Item {
            id: slot
            anchors.right: parent.right
            anchors.rightMargin: 18
            anchors.verticalCenter: parent.verticalCenter
            width: childrenRect.width
            height: childrenRect.height
        }
    }

    // pill segments; the chosen one becomes a full pill
    component Choice: Row {
        id: choice
        property var options: []        // [{ value, label }]
        property var value
        signal picked(var v)
        spacing: 2
        Repeater {
            model: choice.options
            delegate: Rectangle {
                required property var modelData
                required property int index
                readonly property bool on: choice.value === modelData.value
                height: 34
                width: lbl.implicitWidth + 26
                radius: on ? 17 : (cm.pressed ? 6 : 10)
                color: on ? Theme.blue : cm.containsMouse ? Theme.surfaceHi2 : Theme.surface
                Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                Behavior on color { ColorAnimation { duration: Theme.fast } }
                Text { id: lbl; anchors.centerIn: parent; text: modelData.label; color: parent.on ? Theme.onAccent : Theme.fgDim; font.pixelSize: 13; font.weight: parent.on ? Font.DemiBold : Font.Normal }
                MouseArea { id: cm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: choice.picked(modelData.value) }
            }
        }
    }

    // a folder name or path, saved when you press Enter or leave the field
    component PathField: Rectangle {
        id: pf
        property string value
        property string placeholder
        signal committed(string text)
        width: 230
        height: 38
        radius: field.activeFocus ? 12 : 19
        color: Theme.surface
        border.width: 1.5
        border.color: field.activeFocus ? Theme.blue : "transparent"
        Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
        TextField {
            id: field
            anchors.fill: parent
            leftPadding: 14
            rightPadding: 14
            text: pf.value
            placeholderText: pf.placeholder
            placeholderTextColor: Theme.muted
            color: Theme.fg
            selectionColor: Theme.selectionStrong
            selectedTextColor: Theme.fg
            font.pixelSize: 13
            background: null
            onEditingFinished: if (text.trim() !== pf.value) pf.committed(text.trim())
            TextMenuArea {}
        }
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("Choose the notes folder")
        currentFolder: "file://" + NoteStore.rootPath
        onAccepted: NoteStore.setRootPath(selectedFolder.toString())
    }

    // ------------------------------------------------------------ layout
    contentItem: Item {
        RowLayout {
            id: header
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: 20
            anchors.leftMargin: 26
            height: 40
            Text { Layout.fillWidth: true; text: qsTr("Settings"); color: Theme.fg; font.pixelSize: 22; font.weight: Font.DemiBold }
            IconButton { icon: "close"; size: 36; iconSize: 16; onClicked: page.close() }
        }

        Flickable {
            id: settingsFlick
            WheelScroll { view: settingsFlick; parent: settingsFlick }
            anchors.top: header.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 20
            anchors.topMargin: 12
            contentHeight: content.implicitHeight + 10
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ThinScrollBar {}

            Column {
                id: content
                width: parent.width - 8
                spacing: 22

                // ---------------- appearance
                Group {
                    title: qsTr("Appearance")
                    SettingRow {
                        divider: false
                        title: qsTr("Colours")
                        subtitle: Prefs.colors !== "wallpaper" ? qsTr("Tokyo Night")
                                 : ColorScheme.busy ? qsTr("Reading the wallpaper…")
                                 : ColorScheme.fromWallpaper ? qsTr("From %1").arg(ColorScheme.wallpaper.split("/").pop() || qsTr("your wallpaper"))
                                 : qsTr("No wallpaper found, using Tokyo Night")
                        Row {
                            spacing: 10
                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                visible: Prefs.colors === "wallpaper" && ColorScheme.fromWallpaper
                                width: 22; height: 22; radius: 11
                                color: ColorScheme.source
                                border.color: Theme.outline
                            }
                            Choice {
                                options: [ { value: "wallpaper", label: qsTr("Wallpaper") }, { value: "tokyonight", label: qsTr("Tokyo Night") } ]
                                value: Prefs.colors
                                onPicked: (v) => Prefs.colors = v
                            }
                        }
                    }
                    SettingRow {
                        title: qsTr("Text size")
                        subtitle: qsTr("For the editor and the reading view")
                        Row {
                            spacing: 6
                            IconButton { anchors.verticalCenter: parent.verticalCenter; icon: "minus"; size: 34; iconSize: 16; restColor: Theme.surface; onClicked: Prefs.fontSize = Math.max(12, Prefs.fontSize - 1) }
                            Text { anchors.verticalCenter: parent.verticalCenter; width: 52; horizontalAlignment: Text.AlignHCenter; text: Prefs.fontSize + " px"; color: Theme.fg; font.pixelSize: 14 }
                            IconButton { anchors.verticalCenter: parent.verticalCenter; icon: "plus"; size: 34; iconSize: 16; restColor: Theme.surface; onClicked: Prefs.fontSize = Math.min(24, Prefs.fontSize + 1) }
                        }
                    }
                    SettingRow {
                        title: qsTr("Line width")
                        subtitle: qsTr("How wide a column of text can get")
                        Choice {
                            options: [ { value: 640, label: qsTr("Narrow") }, { value: 760, label: qsTr("Normal") },
                                       { value: 960, label: qsTr("Wide") }, { value: 0, label: qsTr("Full") } ]
                            value: Prefs.lineWidth
                            onPicked: (v) => Prefs.lineWidth = v
                        }
                    }
                    SettingRow {
                        title: qsTr("Scroll speed")
                        subtitle: qsTr("How far one turn of the mouse wheel scrolls")
                        Row {
                            spacing: 6
                            IconButton { anchors.verticalCenter: parent.verticalCenter; icon: "minus"; size: 34; iconSize: 16; restColor: Theme.surface; onClicked: Prefs.scrollSpeed = Math.max(25, Prefs.scrollSpeed - 25) }
                            Text { anchors.verticalCenter: parent.verticalCenter; width: 52; horizontalAlignment: Text.AlignHCenter; text: Prefs.scrollSpeed + " %"; color: Theme.fg; font.pixelSize: 14 }
                            IconButton { anchors.verticalCenter: parent.verticalCenter; icon: "plus"; size: 34; iconSize: 16; restColor: Theme.surface; onClicked: Prefs.scrollSpeed = Math.min(400, Prefs.scrollSpeed + 25) }
                        }
                    }
                    SettingRow {
                        title: qsTr("Smooth scrolling")
                        subtitle: qsTr("Glide to the new position instead of jumping")
                        MSwitch { checked: Prefs.smoothScroll; onToggled: Prefs.smoothScroll = !Prefs.smoothScroll }
                    }
                    SettingRow {
                        title: qsTr("Checklist progress")
                        subtitle: qsTr("How many tasks are done, next to headings and in the sidebar")
                        MSwitch { checked: Prefs.showProgress; onToggled: Prefs.showProgress = !Prefs.showProgress }
                    }
                    SettingRow {
                        title: qsTr("Word count")
                        subtitle: qsTr("Words, reading time and word goal in the corner")
                        MSwitch { checked: Prefs.showWordCount; onToggled: Prefs.showWordCount = !Prefs.showWordCount }
                    }
                }

                // ---------------- editing
                Group {
                    title: qsTr("Editing")
                    SettingRow {
                        divider: false
                        title: qsTr("Editing mode")
                        subtitle: qsTr("Live preview hides Markdown except on the line you're on; source shows it all")
                        Choice {
                            options: [ { value: "live", label: qsTr("Live preview") }, { value: "edit", label: qsTr("Source") } ]
                            value: Prefs.editMode
                            onPicked: (v) => Prefs.editMode = v
                        }
                    }
                    SettingRow {
                        title: qsTr("Open notes in the reading view")
                        subtitle: qsTr("New notes still open for editing")
                        MSwitch { checked: Prefs.openInReading; onToggled: Prefs.openInReading = !Prefs.openInReading }
                    }
                    SettingRow {
                        title: qsTr("Close [[ links automatically")
                        subtitle: qsTr("Typing [[ adds the closing ]]")
                        MSwitch { checked: Prefs.autoPairLinks; onToggled: Prefs.autoPairLinks = !Prefs.autoPairLinks }
                    }
                    SettingRow {
                        title: qsTr("Preview links")
                        subtitle: qsTr("Shows the note behind a link when you point at it")
                        Choice {
                            options: [ { value: "hover", label: qsTr("On hover") }, { value: "ctrl", label: qsTr("Ctrl+hover") }, { value: "off", label: qsTr("Off") } ]
                            value: Prefs.linkPreview
                            onPicked: (v) => Prefs.linkPreview = v
                        }
                    }
                    SettingRow {
                        title: qsTr("Smart paste")
                        subtitle: qsTr("Keeps formatting copied from web pages, and turns selected words into a link when you paste a URL. %1 always pastes plain text").arg(Keymap.names.pastePlain || qsTr("“Paste as plain text”"))
                        MSwitch { checked: Prefs.smartPaste; onToggled: Prefs.smartPaste = !Prefs.smartPaste }
                    }
                    SettingRow {
                        title: qsTr("Strict line breaks")
                        subtitle: qsTr("Like standard Markdown: a single newline doesn't start a new line in the reading view")
                        MSwitch { checked: Prefs.strictLineBreaks; onToggled: Prefs.strictLineBreaks = !Prefs.strictLineBreaks }
                    }
                }

                // ---------------- shortcuts
                Group {
                    title: qsTr("Keyboard")
                    SettingRow {
                        divider: false
                        title: qsTr("Keyboard shortcuts")
                        subtitle: Keymap.customized ? qsTr("You've changed some of them") : qsTr("See them all, and choose your own")
                        FilledButton { text: qsTr("Change…"); icon: "keyboard"; tonal: true; onClicked: { page.close(); page.showShortcuts() } }
                    }
                }

                // ---------------- spelling
                Group {
                    title: qsTr("Spelling")
                    SettingRow {
                        divider: false
                        title: qsTr("Check spelling")
                        subtitle: SpellChecker.available ? qsTr("Underlines misspelled words while you write; right-click one for suggestions")
                                                         : qsTr("Not available: Muistio was built without Hunspell or Voikko")
                        MSwitch {
                            enabled: SpellChecker.available
                            opacity: enabled ? 1 : 0.5
                            checked: SpellChecker.available && SpellChecker.enabled
                            onToggled: SpellChecker.enabled = !SpellChecker.enabled
                        }
                    }
                    SettingRow {
                        id: langRow
                        visible: SpellChecker.available
                        enabled: SpellChecker.enabled
                        opacity: enabled ? 1 : 0.5
                        title: qsTr("Languages")
                        subtitle: langs.length === 0 ? qsTr("No dictionaries found. Install one, e.g. hunspell-en_us (or voikko-fi from the AUR for Finnish).")
                                                     : qsTr("A word is right if any chosen language knows it")
                        property var langs: SpellChecker.available ? SpellChecker.availableLanguages() : []
                        Flow {
                            width: Math.min(330, langRow.width * 0.55)
                            spacing: 4
                            layoutDirection: Qt.RightToLeft
                            Repeater {
                                model: langRow.langs
                                delegate: Rectangle {
                                    required property var modelData
                                    readonly property bool on: SpellChecker.languages.indexOf(modelData.code) >= 0
                                    height: 34
                                    width: langLabel.implicitWidth + 26
                                    radius: on ? 17 : (langMouse.pressed ? 6 : 10)
                                    color: on ? Theme.blue : langMouse.containsMouse ? Theme.surfaceHi2 : Theme.surface
                                    Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                                    Text { id: langLabel; anchors.centerIn: parent; text: modelData.name; color: parent.on ? Theme.onAccent : Theme.fgDim; font.pixelSize: 13; font.weight: parent.on ? Font.DemiBold : Font.Normal }
                                    MouseArea {
                                        id: langMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            const l = SpellChecker.languages.slice()
                                            const i = l.indexOf(modelData.code)
                                            if (i >= 0) l.splice(i, 1); else l.push(modelData.code)
                                            SpellChecker.languages = l
                                        }
                                    }
                                }
                            }
                        }
                    }
                    SettingRow {
                        visible: SpellChecker.available
                        title: qsTr("Personal dictionary")
                        subtitle: SpellChecker.personalCount === 1 ? qsTr("1 word you've added") : qsTr("%1 words you've added").arg(SpellChecker.personalCount)
                        FilledButton {
                            text: qsTr("Edit")
                            icon: "pencil"
                            tonal: true
                            tooltip: qsTr("Opens the word list, one word per line")
                            onClicked: {
                                const f = SpellChecker.dictionaryFile()
                                if (!NoteStore.exists(f)) SpellChecker.addToDictionary("Muistio")
                                Qt.openUrlExternally("file://" + f)
                            }
                        }
                    }
                }

                // ---------------- files
                Group {
                    title: qsTr("Files")
                    SettingRow {
                        divider: false
                        title: qsTr("Notes folder")
                        subtitle: NoteStore.rootPath.replace(/^\/home\/[^/]+/, "~")
                        FilledButton { text: qsTr("Change…"); icon: "folder"; tonal: true; onClicked: folderDialog.open() }
                    }
                    SettingRow {
                        title: qsTr("Daily notes folder")
                        subtitle: qsTr("Inside the notes folder")
                        PathField {
                            value: NoteStore.setting("dailyFolder", "Daily")
                            placeholder: "Daily"
                            onCommitted: (t) => NoteStore.setSetting("dailyFolder", t === "" ? "Daily" : t)
                        }
                    }
                    SettingRow {
                        title: qsTr("Templates folder")
                        subtitle: qsTr("Every note in here can be used as a template")
                        PathField {
                            value: page.templateFolder
                            placeholder: "Templates"
                            onCommitted: (t) => { NoteStore.setSetting("templateFolder", t === "" ? "Templates" : t); page.loadTemplates() }
                        }
                    }
                    SettingRow {
                        title: qsTr("Daily note template")
                        subtitle: page.dailyTemplate !== "" ? qsTr("New daily notes start as a copy of this")
                                                            : qsTr("New daily notes start with the date as a heading")
                        FilledButton {
                            text: page.dailyTemplate === "" ? qsTr("None") : page.dailyTemplate.replace(/^.*\//, "").replace(/\.md$/i, "")
                            icon: "template"
                            tonal: true
                            onClicked: templateMenu.popup(this, 0, height + 6)
                            MMenu {
                                id: templateMenu
                                MAction { text: qsTr("None"); iconName: "blank"; onTriggered: page.setDailyTemplate("") }
                                Instantiator {
                                    model: page.templateList
                                    delegate: MAction {
                                        required property var modelData
                                        text: modelData.name
                                        iconName: modelData.relative === page.dailyTemplate ? "check" : "template"
                                        onTriggered: page.setDailyTemplate(modelData.relative)
                                    }
                                    onObjectAdded: (i, action) => templateMenu.insertAction(i + 1, action)
                                    onObjectRemoved: (i, action) => templateMenu.removeAction(action)
                                }
                                MAction {
                                    text: qsTr("Add examples")
                                    iconName: "plus"
                                    hidden: page.templateList.length > 0
                                    onTriggered: { NoteStore.addExampleTemplates(); page.loadTemplates() }
                                }
                            }
                        }
                    }
                    SettingRow {
                        title: qsTr("Quick capture adds")
                        subtitle: qsTr("What muistio --add and muistio --capture write. In tasks, “@friday” becomes a due date")
                        Choice {
                            id: captureAs
                            options: [ { value: "task", label: qsTr("Tasks") }, { value: "item", label: qsTr("List items") }, { value: "text", label: qsTr("Plain text") } ]
                            value: NoteStore.setting("captureAs", "task")
                            onPicked: (v) => { NoteStore.setSetting("captureAs", v); captureAs.value = v }
                        }
                    }
                    SettingRow {
                        title: qsTr("Quick capture goes to")
                        subtitle: qsTr("The name of a note, or empty for today's daily note")
                        PathField {
                            value: NoteStore.setting("captureNote", "")
                            placeholder: qsTr("Today's note")
                            onCommitted: (t) => NoteStore.setSetting("captureNote", t)
                        }
                    }
                    SettingRow {
                        title: qsTr("Under the heading")
                        subtitle: qsTr("Added there, or at the end of the note if this is empty")
                        PathField {
                            value: NoteStore.setting("captureHeading", "")
                            placeholder: qsTr("End of the note")
                            onCommitted: (t) => NoteStore.setSetting("captureHeading", t.replace(/^#+\s*/, ""))
                        }
                    }
                    SettingRow {
                        title: qsTr("Attachments folder")
                        subtitle: qsTr("Where pasted and dropped files go")
                        PathField {
                            value: NoteStore.setting("attachmentFolder", "Attachments")
                            placeholder: "Attachments"
                            onCommitted: (t) => NoteStore.setSetting("attachmentFolder", t === "" ? "Attachments" : t)
                        }
                    }
                    SettingRow {
                        title: qsTr("New notes go in")
                        Choice {
                            options: [ { value: false, label: qsTr("Selected folder") }, { value: true, label: qsTr("Notes folder") } ]
                            value: Prefs.newNoteInRoot
                            onPicked: (v) => Prefs.newNoteInRoot = v
                        }
                    }
                    SettingRow {
                        title: qsTr("Update links when renaming or moving")
                        subtitle: qsTr("Rewrites links in other notes to the new name or place")
                        MSwitch { checked: Prefs.updateLinks; onToggled: Prefs.updateLinks = !Prefs.updateLinks }
                    }
                    SettingRow {
                        title: qsTr("Ask before moving to the trash")
                        MSwitch { checked: Prefs.confirmTrash; onToggled: Prefs.confirmTrash = !Prefs.confirmTrash }
                    }
                }

                // ---------------- history
                Group {
                    title: qsTr("History")
                    SettingRow {
                        divider: false
                        title: qsTr("Keep note history")
                        subtitle: qsTr("Earlier versions of each note, stored outside the notes folder")
                        MSwitch { checked: Prefs.historyEnabled; onToggled: Prefs.historyEnabled = !Prefs.historyEnabled }
                    }
                    SettingRow {
                        title: qsTr("Keep a version every")
                        subtitle: qsTr("While you edit; bigger changes always keep one")
                        enabled: Prefs.historyEnabled
                        opacity: enabled ? 1 : 0.5
                        Choice {
                            options: [ { value: 2, label: qsTr("2 min") }, { value: 5, label: qsTr("5 min") },
                                       { value: 15, label: qsTr("15 min") }, { value: 60, label: qsTr("1 hour") } ]
                            value: Prefs.historyInterval
                            onPicked: (v) => Prefs.historyInterval = v
                        }
                    }
                    SettingRow {
                        title: qsTr("Keep versions for")
                        subtitle: qsTr("The newest 5 of each note are always kept")
                        enabled: Prefs.historyEnabled
                        opacity: enabled ? 1 : 0.5
                        Choice {
                            options: [ { value: 7, label: qsTr("A week") }, { value: 30, label: qsTr("A month") },
                                       { value: 365, label: qsTr("A year") }, { value: 0, label: qsTr("Forever") } ]
                            value: Prefs.historyDays
                            onPicked: (v) => Prefs.historyDays = v
                        }
                    }
                    SettingRow {
                        title: qsTr("History folder")
                        subtitle: NoteHistory.folder().replace(/^\/home\/[^/]+/, "~").replace(/^\/root/, "~")
                        FilledButton {
                            text: qsTr("Open")
                            icon: "external"
                            tonal: true
                            onClicked: { NoteStore.ensureDir(NoteHistory.folder()); Qt.openUrlExternally("file://" + NoteHistory.folder()) }
                        }
                    }
                }

                // ---------------- about
                Group {
                    title: qsTr("About")
                    SettingRow {
                        divider: false
                        title: qsTr("Muistio %1").arg(Qt.application.version)
                        subtitle: qsTr("%1 notes · Markdown files, no vault").arg(NoteStore.noteCount)
                        Row {
                            spacing: 8
                            FilledButton { text: qsTr("Cheatsheet"); icon: "help"; tonal: true; onClicked: { page.close(); page.showCheatsheet() } }
                            FilledButton { text: qsTr("Open folder"); icon: "external"; tonal: true; onClicked: NoteStore.showInFileManager("") }
                        }
                    }
                }
            }
        }
    }
}
