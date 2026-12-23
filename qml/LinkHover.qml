pragma Singleton
import QtQuick
import Muistio

// Which link the pointer rests on, for the hover preview (LinkPreview, in Main).
// Views report every pointer move over their text through track().
QtObject {
    id: lh
    property string link            // the link under the pointer, "" when there's none
    property string from            // the note it's in
    property rect area              // where it is, in window coordinates
    property Item card: null        // the open preview, which covers what's under it

    signal dismissed()

    // `rect` is the text line at the pointer, in item's coordinates
    function track(item, rect, newLink, fromPath, modifiers) {
        const wanted = Prefs.linkPreview === "hover"
                       || (Prefs.linkPreview === "ctrl" && ((modifiers & Qt.ControlModifier) || link === newLink))
        if (newLink === "" || !wanted) { leave(); return }
        if (newLink === link && fromPath === from) return
        const p = item.mapToItem(null, rect.x, rect.y)
        area = Qt.rect(p.x, p.y, 1, rect.height)
        from = fromPath
        link = newLink
    }
    // whether a point is on the preview card, rather than on the text behind it
    function covered(item, point) {
        if (!card || !card.visible) return false
        const p = item.mapToItem(card, point.x, point.y)
        return p.x >= 0 && p.y >= 0 && p.x <= card.width && p.y <= card.height
    }
    function leave() { link = "" }
    // typing, clicking or scrolling: close straight away
    function dismiss() { link = ""; dismissed() }
}
