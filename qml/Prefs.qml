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
    property bool showProgress: NoteStore.setting("showProgress", true)      // checklist counts
    property bool strictLineBreaks: NoteStore.setting("strictLineBreaks", false)
    property bool autoPairLinks: NoteStore.setting("autoPairLinks", true)
    property bool smartPaste: NoteStore.setting("smartPaste", true)
    property string linkPreview: NoteStore.setting("linkPreview", "hover")   // "hover" | "ctrl" | "off"
    property bool updateLinks: NoteStore.setting("updateLinks", true)
    property bool newNoteInRoot: NoteStore.setting("newNoteInRoot", false)
    property bool confirmTrash: NoteStore.setting("confirmTrash", true)
    property int scrollSpeed: NoteStore.setting("scrollSpeed", 100)        // percent
    property bool smoothScroll: NoteStore.setting("smoothScroll", true)
    property bool historyEnabled: NoteStore.setting("historyEnabled", true)
    property int historyInterval: NoteStore.setting("historyInterval", 5)   // minutes
    property int historyDays: NoteStore.setting("historyDays", 30)          // 0 = forever

    // Before 0.7.2 a wheel notch on Wayland scrolled 15 px × speed; now it's
    // 50 px × speed everywhere. Convert a saved speed so it feels the same.
    Component.onCompleted: {
        if (NoteStore.setting("scrollSpeedVersion", 1) < 2) {
            const old = NoteStore.setting("scrollSpeed", -1)
            if (old > 0)
                scrollSpeed = Math.max(25, Math.min(400, Math.round(old * 15 / 50 / 25) * 25))
            NoteStore.setSetting("scrollSpeedVersion", 2)
        }
    }

    onColorsChanged: NoteStore.setSetting("colors", colors)
    onFontSizeChanged: NoteStore.setSetting("fontSize", fontSize)
    onLineWidthChanged: NoteStore.setSetting("lineWidth", lineWidth)
    onEditModeChanged: NoteStore.setSetting("lastEditMode", editMode)
    onOpenInReadingChanged: NoteStore.setSetting("openInReading", openInReading)
    onShowWordCountChanged: NoteStore.setSetting("showWordCount", showWordCount)
    onShowProgressChanged: NoteStore.setSetting("showProgress", showProgress)
    onStrictLineBreaksChanged: NoteStore.setSetting("strictLineBreaks", strictLineBreaks)
    onAutoPairLinksChanged: NoteStore.setSetting("autoPairLinks", autoPairLinks)
    onSmartPasteChanged: NoteStore.setSetting("smartPaste", smartPaste)
    onLinkPreviewChanged: NoteStore.setSetting("linkPreview", linkPreview)
    onUpdateLinksChanged: NoteStore.setSetting("updateLinks", updateLinks)
    onNewNoteInRootChanged: NoteStore.setSetting("newNoteInRoot", newNoteInRoot)
    onConfirmTrashChanged: NoteStore.setSetting("confirmTrash", confirmTrash)
    onScrollSpeedChanged: NoteStore.setSetting("scrollSpeed", scrollSpeed)
    onSmoothScrollChanged: NoteStore.setSetting("smoothScroll", smoothScroll)
    onHistoryEnabledChanged: NoteStore.setSetting("historyEnabled", historyEnabled)
    onHistoryIntervalChanged: NoteStore.setSetting("historyInterval", historyInterval)
    onHistoryDaysChanged: NoteStore.setSetting("historyDays", historyDays)
}
