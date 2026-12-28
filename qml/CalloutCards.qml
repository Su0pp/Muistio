import QtQuick
import Muistio

// The cards behind callouts, for any text view that shows them: the reading view,
// embedded notes, previews and the live preview. Use one behind the text (z: -1)
// and one with `front` set for the icons and fold arrows.
Item {
    id: cards
    property Item view                  // the TextEdit
    property var callouts: []           // [{start, end, color, icon, key, collapsed, label?, block?}]
    property int layoutRev: 0
    property bool front: false
    property bool interactive: true
    property real inset: 40             // from the card's edge to the title's text
    property real padTop: 12
    property real padBottom: 12
    property int activeFirst: -1        // lines being edited show their Markdown, not the icon
    property int activeLast: -1
    property int pixelSize: 15

    signal toggle(string key)
    signal iconClicked(int pos, Item anchor)
    property bool iconMenu: false

    Repeater {
        model: cards.callouts
        delegate: Item {
            id: card
            required property var modelData
            readonly property rect a: (cards.layoutRev, modelData.end <= cards.view.length ? cards.view.positionToRectangle(modelData.start) : Qt.rect(0, -1000, 0, 0))
            readonly property rect b: (cards.layoutRev, modelData.end <= cards.view.length ? cards.view.positionToRectangle(Math.max(modelData.start, modelData.end)) : Qt.rect(0, -1000, 0, 0))
            readonly property color tint: Theme[modelData.color] || Theme.blue
            readonly property bool active: modelData.block !== undefined && modelData.block >= cards.activeFirst && modelData.block <= cards.activeLast
            readonly property bool foldable: modelData.key !== "" && cards.interactive
            visible: a.y > -1000
            x: Math.max(0, a.x - cards.inset)
            y: a.y - cards.padTop
            width: cards.view.width - 2 * x
            height: Math.max(a.height, b.y + b.height - a.y) + cards.padTop + cards.padBottom

            Rectangle {
                visible: !cards.front
                anchors.fill: parent
                radius: Math.min(Theme.radiusL, height / 2)
                color: Qt.rgba(card.tint.r, card.tint.g, card.tint.b, titleMouse.containsMouse ? 0.15 : 0.1)
                border.width: 1
                border.color: Qt.rgba(card.tint.r, card.tint.g, card.tint.b, 0.22)
            }

            Item {
                visible: cards.front
                x: 0
                y: cards.padTop
                width: parent.width
                height: card.a.height

                Icon {
                    id: icon
                    x: 14
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !card.active
                    name: card.modelData.icon
                    size: 17
                    strokeWidth: 2.2
                    color: card.tint
                    MouseArea {
                        property bool clicked: false    // the menu is open: no tooltip over it
                        onEntered: clicked = false
                        anchors.fill: parent
                        anchors.margins: -5
                        enabled: cards.iconMenu
                        visible: cards.iconMenu
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: { clicked = true; cards.iconClicked(card.modelData.start, icon) }
                        Tip { visible: parent.containsMouse && !parent.clicked; text: qsTr("Change the type") }
                    }
                }
                // no title written: its type is the title
                Text {
                    x: cards.inset
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !card.active && text !== ""
                    text: card.modelData.label || ""
                    color: card.tint
                    font.pixelSize: cards.pixelSize
                    font.weight: Font.DemiBold
                }
                Icon {
                    anchors.right: parent.right
                    anchors.rightMargin: 14
                    anchors.verticalCenter: parent.verticalCenter
                    visible: card.foldable
                    name: "chevron"
                    size: 16
                    strokeWidth: 2.2
                    rotation: card.modelData.collapsed ? 0 : 90
                    color: card.tint
                }
                MouseArea {
                    id: titleMouse
                    // all of the title row when reading; only the arrow where the title can be edited
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: cards.iconMenu ? 44 : parent.width
                    height: parent.height + cards.padTop
                    enabled: card.foldable
                    visible: card.foldable
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: cards.toggle(card.modelData.key)
                }
            }
        }
    }
}
