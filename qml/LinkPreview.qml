import QtQuick
import QtQuick.Controls
import Muistio

// A look at the note behind a link, shown while the pointer rests on the link.
// The pointer can move onto the card to scroll it or follow links in it.
Item {
    id: lp
    property var note: ({})             // from NoteStore.linkPreview
    property bool shown: false
    property string shownLink
    property rect anchorRect
    readonly property bool above: anchorRect.y + anchorRect.height + height + 20 > parent.height
                                  && anchorRect.y > parent.height / 2
    readonly property real room: (above ? anchorRect.y : parent.height - anchorRect.y - anchorRect.height) - 24

    signal linkActivated(string link, string from)
    signal openNote(string path)

    width: Math.min(460, parent.width - 32)
    height: Math.min(header.height + body.contentHeight + 30, 380, Math.max(120, room))
    x: Math.max(16, Math.min(parent.width - width - 16, anchorRect.x - 40))
    y: above ? anchorRect.y - height - 8 : anchorRect.y + anchorRect.height + 8
    visible: opacity > 0
    enabled: shown
    opacity: shown ? 1 : 0
    scale: shown ? 1 : 0.96
    transformOrigin: above ? Item.Bottom : Item.Top
    Behavior on opacity { NumberAnimation { duration: 120 } }
    Behavior on scale { NumberAnimation { duration: 240; easing.type: Easing.OutBack } }

    function close() { openTimer.stop(); closeTimer.stop(); shown = false }

    Component.onCompleted: LinkHover.card = lp

    Connections {
        target: LinkHover
        function onLinkChanged() {
            openTimer.stop()
            if (LinkHover.link === "") { if (lp.shown) closeTimer.restart(); return }
            if (lp.shown && LinkHover.link === lp.shownLink) closeTimer.stop()   // back on the same link
            else openTimer.start()
        }
        function onDismissed() { lp.close() }
    }
    Timer {
        id: openTimer
        interval: 450
        onTriggered: {
            const n = NoteStore.linkPreview(LinkHover.link, LinkHover.from)
            if (n.path === undefined) { lp.close(); return }
            closeTimer.stop()
            lp.anchorRect = LinkHover.area
            lp.note = n
            lp.shownLink = LinkHover.link
            body.contentY = 0
            lp.shown = true
        }
    }
    // a moment to get from the link to the card
    Timer {
        id: closeTimer
        interval: 280
        onTriggered: if (!cardHover.hovered) lp.shown = false
    }
    HoverHandler {
        id: cardHover
        onHoveredChanged: {
            if (hovered) closeTimer.stop()
            else if (lp.shown) closeTimer.restart()
        }
    }

    // soft shadow
    Repeater {
        model: 4
        Rectangle {
            required property int index
            anchors.fill: parent
            anchors.margins: -index * 2 - 1
            anchors.topMargin: -index * 2 + 3
            radius: 22 + index * 2
            color: "#000000"
            opacity: 0.07
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: 22
        color: Theme.surfaceHi
        border.width: 1
        border.color: Theme.outline
    }
    // keeps clicks from reaching the text behind the card
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; hoverEnabled: true; onWheel: (w) => w.accepted = true }

    Item {
        id: header
        width: parent.width
        height: 44
        Icon { x: 18; anchors.verticalCenter: titleText.verticalCenter; name: "note"; size: 16; color: Theme.blue }
        Text {
            id: titleText
            x: 42
            y: 13
            width: Math.min(implicitWidth, parent.width - x - 18 - (folderText.visible ? folderText.width + 10 : 0))
            text: lp.note.title || ""
            textFormat: Text.PlainText
            elide: Text.ElideRight
            color: titleMouse.containsMouse ? Theme.blue : Theme.fg
            font.pixelSize: 14
            font.weight: Font.DemiBold
        }
        Text {
            id: folderText
            anchors.right: parent.right
            anchors.rightMargin: 18
            anchors.baseline: titleText.baseline
            width: Math.min(implicitWidth, parent.width * 0.4)
            visible: text !== ""
            text: lp.note.folder || ""
            textFormat: Text.PlainText
            elide: Text.ElideLeft
            color: Theme.muted
            font.pixelSize: 11
        }
        MouseArea {
            id: titleMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: { const p = lp.note.path; LinkHover.dismiss(); lp.openNote(p) }
        }
    }

    Flickable {
        id: body
        WheelScroll { view: body; parent: body }
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 16
        clip: true
        contentWidth: width
        contentHeight: text.y + text.height + (moreText.visible ? moreText.height + 12 : 0)
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ThinScrollBar {}

        TextEdit {
            id: text
            property var quotes: []
            property var callouts: []
            property int layoutRev: 0
            x: 18
            y: 2
            width: body.width - 36
            readOnly: true
            selectByMouse: false
            activeFocusOnPress: false
            textFormat: TextEdit.RichText
            wrapMode: TextEdit.Wrap
            color: Theme.fg
            font.pixelSize: Math.max(12, Prefs.fontSize - 2)
            onLinkActivated: (link) => {
                if (link.startsWith("fold:")) return
                const from = lp.note.path
                LinkHover.dismiss()
                lp.linkActivated(link, from)
            }
            onContentHeightChanged: Qt.callLater(() => text.layoutRev++)
            HoverHandler { cursorShape: text.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor }

            CalloutCards { z: -1; view: text; callouts: text.callouts; layoutRev: text.layoutRev }
            CalloutCards { front: true; view: text; callouts: text.callouts; layoutRev: text.layoutRev; interactive: false }
            Repeater {
                model: text.quotes
                delegate: Rectangle {
                    required property var modelData
                    readonly property rect a: (text.layoutRev, text.positionToRectangle(modelData.start))
                    readonly property rect b: (text.layoutRev, text.positionToRectangle(Math.max(modelData.start, modelData.end)))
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
                textDocument: text.textDocument
                notePath: lp.note.path || ""
                markdown: lp.note.text === undefined ? "" : lp.note.text === "" ? "*" + qsTr("Empty note") + "*" : lp.note.text
                baseFontSize: text.font.pixelSize
                contentWidth: text.width
                strictLineBreaks: Prefs.strictLineBreaks
                foldArrows: false
                onRendered: { text.quotes = renderer.quoteRanges(); text.callouts = renderer.calloutRanges(); Qt.callLater(() => text.layoutRev++) }
            }
        }
        Text {
            id: moreText
            visible: lp.note.more === true
            x: 18
            y: text.y + text.height + 6
            text: qsTr("Open the note to see the rest")
            color: Theme.muted
            font.pixelSize: 12
        }
    }
}
