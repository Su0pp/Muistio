import QtQuick
import QtQuick.Controls
import Muistio

// Rendered (reading) view of a note
Item {
    id: pv
    property string markdown
    property string notePath
    property real maxTextWidth: 760
    readonly property real sidePad: Math.max(28, (width - maxTextWidth) / 2)
    property alias flick: flick
    property var folded: []
    property var keyHandler: null
    property var quotes: []
    property var callouts: []
    property var embeds: []
    property var headings: []      // for checklist progress next to them
    property var headingPos: []
    property int layoutRev: 0
    property bool interactive: true     // off where the note is only shown, as in the trash
    signal toggleFold(string key)

    signal linkActivated(string link)
    signal toggleTask(int ordinal)
    signal sectionMenu(int heading, var anchor)
    property bool hideDone: false       // leaves out finished tasks
    signal rendered()

    function focusView() { view.forceActiveFocus() }
    function headingPositions() { return renderer.headingPositions() }
    function scrollToHeading(i) {
        const list = renderer.headingPositions()
        if (i < 0 || i >= list.length || list[i] < 0) return
        const r = view.positionToRectangle(list[i])
        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, view.y + r.y - 16))
    }
    function headingIndexAtTop() {
        const list = renderer.headingPositions()
        const top = view.positionAt(10, flick.contentY - view.y + 40)
        let idx = -1
        for (let i = 0; i < list.length; ++i)
            if (list[i] >= 0 && list[i] <= top) idx = i
        return idx
    }
    function scrollToTask(ordinal) {
        const at = renderer.taskPosition(ordinal)
        if (at < 0) return
        view.select(at + 1, renderer.blockEnd(at))
        const r = view.positionToRectangle(at)
        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, view.y + r.y - flick.height / 3))
    }
    function plainText() { return view.getText(0, view.length) }
    function selectRange(start, end) {
        view.select(start, end)
        const r = view.positionToRectangle(start)
        const top = view.y + r.y - 60
        if (top < flick.contentY || top + r.height + 120 > flick.contentY + flick.height)
            flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, top - flick.height / 3))
    }
    function overCheckbox(p) {
        const pos = view.positionAt(p.x, p.y)
        if (renderer.taskIndexAt(pos) < 0) return false
        const bs = renderer.blockStart(pos)
        const r0 = view.positionToRectangle(bs)
        const r1 = view.positionToRectangle(bs + 1)
        return p.x >= r0.x - 4 && p.x <= r1.x + 2 && p.y >= r0.y - 4 && p.y <= r0.y + r0.height + 4
    }

    Flickable {
        id: flick
        WheelScroll { view: flick; parent: flick }
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: view.y + view.height + Math.max(80, height * 0.3)
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds
        onContentYChanged: LinkHover.dismiss()
        ScrollBar.vertical: ThinScrollBar {}

        TextEdit {
            id: view
            x: pv.sidePad
            y: 8
            width: flick.width - 2 * pv.sidePad
            readOnly: true
            selectByMouse: true
            persistentSelection: true
            textFormat: TextEdit.RichText
            wrapMode: TextEdit.Wrap
            color: Theme.fg
            selectionColor: Theme.selectionStrong
            selectedTextColor: Theme.fg
            font.pixelSize: Prefs.fontSize
            activeFocusOnPress: true

            Keys.onPressed: (event) => { if (pv.keyHandler) pv.keyHandler(event) }
            onLinkActivated: (link) => {
                LinkHover.dismiss()
                if (link.startsWith("fold:")) pv.toggleFold(renderer.foldKey(parseInt(link.substring(5))))
                else pv.linkActivated(link)
            }

            HoverHandler {
                id: hover
                cursorShape: view.hoveredLink !== "" || pv.overCheckbox(hover.point.position)
                             ? Qt.PointingHandCursor : Qt.IBeamCursor
                onPointChanged: {
                    const p = point.position
                    if (!pv.interactive || !hovered || LinkHover.covered(view, p)) return
                    LinkHover.track(view, view.positionToRectangle(view.positionAt(p.x, p.y)), view.hoveredLink, pv.notePath, point.modifiers)
                }
                onHoveredChanged: if (!hovered) LinkHover.leave()
            }

            // tick checkboxes in the rendered view
            TapHandler {
                acceptedButtons: Qt.LeftButton
                gesturePolicy: TapHandler.DragThreshold
                onTapped: (point) => {
                    const p = point.position
                    const pos = view.positionAt(p.x, p.y)
                    const idx = renderer.taskIndexAt(pos)
                    if (idx < 0) return
                    // the checkbox is the first character of the line
                    const bs = renderer.blockStart(pos)
                    const r0 = view.positionToRectangle(bs)
                    const r1 = view.positionToRectangle(bs + 1)
                    if (p.x >= r0.x - 4 && p.x <= r1.x + 2 && p.y >= r0.y - 4 && p.y <= r0.y + r0.height + 4)
                        pv.toggleTask(idx)
                }
            }

            TextMenuArea {}

            onWidthChanged: Qt.callLater(() => pv.layoutRev++)
            onContentHeightChanged: Qt.callLater(() => pv.layoutRev++)

            CalloutCards { z: -1; view: view; callouts: pv.callouts; layoutRev: pv.layoutRev }
            CalloutCards { front: true; view: view; callouts: pv.callouts; layoutRev: pv.layoutRev; interactive: pv.interactive; onToggle: (key) => pv.toggleFold(key) }

            // embedded notes: a card behind the text
            Repeater {
                model: pv.embeds
                delegate: Rectangle {
                    required property var modelData
                    readonly property rect a: (pv.layoutRev, view.positionToRectangle(modelData.start))
                    readonly property rect b: (pv.layoutRev, view.positionToRectangle(Math.max(modelData.start, modelData.end)))
                    z: -1
                    x: a.x - 14
                    y: a.y - 12
                    width: view.width - a.x + 14
                    height: Math.max(a.height, b.y + b.height - a.y) + 24
                    radius: Theme.radiusL
                    color: Theme.surface
                    border.width: 1
                    border.color: Theme.outlineDim
                    Rectangle {   // accent on the left, like a quote bar
                        x: 0; y: 14; width: 3; height: parent.height - 28; radius: 1.5
                        color: Theme.blue
                        opacity: 0.8
                    }
                }
            }

            // checklist progress after headings with tasks under them
            Repeater {
                model: Prefs.showProgress ? pv.headings.length : 0
                delegate: ProgressBadge {
                    required property int index
                    readonly property var head: pv.headings[index]
                    readonly property int start: index < pv.headingPos.length ? pv.headingPos[index] : -1
                    readonly property rect end: (pv.layoutRev, start >= 0 ? view.positionToRectangle(renderer.blockEnd(start)) : Qt.rect(0, 0, 0, 0))
                    visible: start >= 0 && total > 0
                    done: head ? head.done || 0 : 0
                    total: head ? head.total || 0 : 0
                    fontSize: Math.max(11, Prefs.fontSize - 3)
                    x: Math.min(end.x + 14, view.width - width)
                    y: end.y + (end.height - height) / 2 + 1
                    clickable: pv.interactive
                    onClicked: pv.sectionMenu(index, this)
                }
            }

            // purple bar beside each quote (same as live preview)
            Repeater {
                model: pv.quotes
                delegate: Rectangle {
                    required property var modelData
                    readonly property rect a: (pv.layoutRev, view.positionToRectangle(modelData.start))
                    readonly property rect b: (pv.layoutRev, view.positionToRectangle(Math.max(modelData.start, modelData.end)))
                    x: a.x - 14
                    y: a.y
                    width: 3
                    height: Math.max(a.height, b.y + b.height - a.y)
                    radius: 1.5
                    color: Theme.purple
                }
            }

            MarkdownRenderer {
                id: renderer
                textDocument: view.textDocument
                markdown: pv.markdown
                notePath: pv.notePath
                baseFontSize: view.font.pixelSize
                contentWidth: view.width
                folded: pv.folded
                strictLineBreaks: Prefs.strictLineBreaks
                foldArrows: pv.interactive
                hideDone: pv.hideDone
                onRendered: {
                    pv.quotes = renderer.quoteRanges()
                    pv.callouts = renderer.calloutRanges()
                    pv.embeds = renderer.embedRanges()
                    pv.headingPos = renderer.headingPositions()
                    Qt.callLater(() => pv.layoutRev++)
                    pv.rendered()
                }
            }
        }
    }

    // embedded notes follow edits to them
    function refresh() { renderer.refresh() }
    Connections {
        target: NoteStore
        function onIndexChanged() { if (pv.embeds.length > 0) renderer.refresh() }
    }

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 40
        visible: pv.markdown.trim() === ""
        text: pv.interactive ? qsTr("This note is empty — switch to Edit%1 to write").arg(Keymap.hints.toggleRead) : qsTr("This note is empty")
        color: Theme.muted
        font.pixelSize: 14
    }
}
