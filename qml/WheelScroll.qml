import QtQuick
import Muistio

// Mouse wheel and touchpad scrolling for a Flickable or ListView, at the speed
// chosen in Settings. Declare it inside the view: `WheelScroll { view: v; parent: v }`.
// It covers the view (not its scrolling content) and lets clicks, drags and hover through.
MouseArea {
    id: ws
    property Flickable view
    readonly property Flickable flick: view
    // pixels one wheel notch scrolls at 100 %
    property real step: 50

    anchors.fill: view
    acceptedButtons: Qt.NoButton
    z: 1

    property real targetY: 0

    function clampY(y) {
        const top = flick.originY - flick.topMargin
        const bottom = flick.originY + flick.contentHeight + flick.bottomMargin - flick.height
        return Math.max(top, Math.min(y, Math.max(top, bottom)))
    }

    onWheel: (w) => {
        // Ctrl+wheel and sideways scrolling are left to the view underneath
        if (!flick || (w.modifiers & Qt.ControlModifier)) { w.accepted = false; return }
        const speed = Prefs.scrollSpeed / 100
        let dy = 0
        let precise = false
        // Touchpads send a gesture phase. A mouse wheel doesn't, even though on
        // Wayland it also reports a small pixel delta (~15 px) with each notch.
        const touchpad = w.phase !== Qt.NoScrollPhase && w.pixelDelta.y !== 0
        if (touchpad) {                     // follow the fingers
            dy = w.pixelDelta.y * speed
            precise = true
        } else if (w.angleDelta.y !== 0) {  // wheel: 120 per notch (less on hi-res wheels)
            dy = w.angleDelta.y / 120 * step * speed
        } else if (w.pixelDelta.y !== 0) {  // anything else that only sends pixels
            dy = w.pixelDelta.y * speed
            precise = true
        }
        if (dy === 0) { w.accepted = false; return }
        if (flick.contentHeight <= flick.height) { w.accepted = true; return }

        flick.cancelFlick()
        const from = anim.running ? targetY : flick.contentY
        targetY = clampY(from - dy)
        if (precise || !Prefs.smoothScroll) {
            anim.stop()
            flick.contentY = targetY
        } else {
            anim.stop()
            anim.from = flick.contentY
            anim.to = targetY
            anim.start()
        }
        w.accepted = true
    }

    NumberAnimation {
        id: anim
        target: ws.view
        property: "contentY"
        duration: 160
        easing.type: Easing.OutCubic
    }
}
