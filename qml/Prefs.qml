pragma Singleton
import QtQuick
import Muistio

// App preferences: read once from the settings file, saved whenever they change
QtObject {
    property string colors: NoteStore.setting("colors", "wallpaper")       // "wallpaper" | "tokyonight"
    property int fontSize: NoteStore.setting("fontSize", 16)
    property int lineWidth: NoteStore.setting("lineWidth", 760)            // 0 = use the full width
    property string editMode: NoteStore.setting("lastEditMode", "live")    // "live" | "edit" (source)
    property bool openInReading: NoteStore.setting("openInReading", false)
    property bool showWordCount: NoteStore.setting("showWordCount", true)
    property bool strictLineBreaks: NoteStore.setting("strictLineBreaks", false)
    property bool autoPairLinks: NoteStore.setting("autoPairLinks", true)
    property bool updateLinks: NoteStore.setting("updateLinks", true)
    property bool newNoteInRoot: NoteStore.setting("newNoteInRoot", false)
    property bool confirmTrash: NoteStore.setting("confirmTrash", true)

    onColorsChanged: NoteStore.setSetting("colors", colors)
    onFontSizeChanged: NoteStore.setSetting("fontSize", fontSize)
    onLineWidthChanged: NoteStore.setSetting("lineWidth", lineWidth)
    onEditModeChanged: NoteStore.setSetting("lastEditMode", editMode)
    onOpenInReadingChanged: NoteStore.setSetting("openInReading", openInReading)
    onShowWordCountChanged: NoteStore.setSetting("showWordCount", showWordCount)
    onStrictLineBreaksChanged: NoteStore.setSetting("strictLineBreaks", strictLineBreaks)
    onAutoPairLinksChanged: NoteStore.setSetting("autoPairLinks", autoPairLinks)
    onUpdateLinksChanged: NoteStore.setSetting("updateLinks", updateLinks)
    onNewNoteInRootChanged: NoteStore.setSetting("newNoteInRoot", newNoteInRoot)
    onConfirmTrashChanged: NoteStore.setSetting("confirmTrash", confirmTrash)
}
