import QtQuick
import Muistio

// An embedded note (![[Note]] or ![[Note#Heading]]) drawn in live preview.
// It renders through the same MarkdownRenderer as the reading view, so it
// looks the same there and here. The editor reserves `contentHeight` for it.
Item {
    id: card
    property string target       // "Note" or "Note#Heading"
    property string notePath     // the note that contains the embed
    readonly property real contentHeight: text.contentHeight
    property var embeds: []
    property var quotes: []
    property var callouts: []
    property int layoutRev: 0

    signal linkActivated(string link)
    signal clicked()             // anywhere that isn't a link: edit the line

    height: contentHeight

    TextEdit {
        id: text
        width: card.width
        readOnly: true
        selectByMouse: false
        activeFocusOnPress: false
        textFormat: TextEdit.RichText
        wrapMode: TextEdit.Wrap
        color: Theme.fg
        font.pixelSize: Prefs.fontSize
        onLinkActivated: (link) => card.linkActivated(link)
        onContentHeightChanged: Qt.callLater(() => card.layoutRev++)
        onWidthChanged: Qt.callLater(() => card.layoutRev++)

        HoverHandler {
            cursorShape: text.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.IBeamCursor
            onPointChanged: {
                const p = point.position
                if (!hovered || LinkHover.covered(text, p)) return
                LinkHover.track(text, text.positionToRectangle(text.positionAt(p.x, p.y)), text.hoveredLink, card.notePath, point.modifiers)
            }
            onHoveredChanged: if (!hovered) LinkHover.leave()
        }
        TapHandler {
            onTapped: if (text.hoveredLink === "") card.clicked()
        }

        Repeater {
            model: card.embeds
            delegate: Rectangle {
                required property var modelData
                readonly property rect a: (card.layoutRev, text.positionToRectangle(modelData.start))
                readonly property rect b: (card.layoutRev, text.positionToRectangle(Math.max(modelData.start, modelData.end)))
                z: -1
                x: a.x - 14
                y: a.y - 12
                width: text.width - a.x + 14
                height: Math.max(a.height, b.y + b.height - a.y) + 24
                radius: Theme.radiusL
                color: Theme.surface
                border.width: 1
                border.color: Theme.outlineDim
                Rectangle {
                    x: 0; y: 14; width: 3; height: parent.height - 28; radius: 1.5
                    color: Theme.blue
                    opacity: 0.8
                }
            }
        }
        CalloutCards { z: -1; view: text; callouts: card.callouts; layoutRev: card.layoutRev }
        CalloutCards { front: true; view: text; callouts: card.callouts; layoutRev: card.layoutRev; interactive: false }
        Repeater {
            model: card.quotes
            delegate: Rectangle {
                required property var modelData
                readonly property rect a: (card.layoutRev, text.positionToRectangle(modelData.start))
                readonly property rect b: (card.layoutRev, text.positionToRectangle(Math.max(modelData.start, modelData.end)))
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
            markdown: card.target === "" ? "" : "![[" + card.target + "]]"
            notePath: card.notePath
            baseFontSize: text.font.pixelSize
            contentWidth: text.width
            strictLineBreaks: Prefs.strictLineBreaks
            onRendered: {
                card.embeds = renderer.embedRanges()
                card.quotes = renderer.quoteRanges()
                card.callouts = renderer.calloutRanges()
                Qt.callLater(() => card.layoutRev++)
            }
        }
    }

    // follow edits to the embedded note
    Connections {
        target: NoteStore
        function onIndexChanged() { renderer.refresh() }
    }
}
