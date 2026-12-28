import QtQuick
import Muistio

// Checklist progress: a small ring and "34 / 120"; a green tick when complete
Row {
    id: badge
    property int done: 0
    property int total: 0
    property int fontSize: 12
    readonly property bool complete: total > 0 && done >= total
    readonly property real fraction: total > 0 ? done / total : 0
    spacing: 5
    // set to make it a button (for the section's checklist menu)
    property bool clickable: false
    signal clicked()

    Item {
        width: 0; height: 0
        visible: badge.clickable
        Rectangle {
            id: pill
            x: -8
            y: (badge.height - height) / 2
            width: badge.width + 16
            height: badge.height + 6
            radius: height / 2
            color: Theme.surfaceHi2
            opacity: area.containsMouse ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 120 } }
            z: -1
        }
        MouseArea {
            id: area
            x: pill.x; y: pill.y; width: pill.width; height: pill.height
            enabled: badge.clickable
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            property bool wasClicked: false // the menu is open: no tooltip over it
            onEntered: wasClicked = false
            onClicked: { wasClicked = true; badge.clicked() }
        }
        Tip { visible: area.containsMouse && !area.wasClicked; text: qsTr("Tick or untick everything here") }
    }

    Canvas {
        id: ring
        width: badge.fontSize + 2
        height: width
        anchors.verticalCenter: parent.verticalCenter
        readonly property color arc: badge.complete ? Theme.green : Theme.blue
        readonly property color track: Theme.outline
        readonly property real fraction: badge.fraction
        onArcChanged: requestPaint()
        onTrackChanged: requestPaint()
        onFractionChanged: requestPaint()
        onPaint: {
            const c = getContext("2d")
            c.reset()
            const m = width / 2, r = m - 1.2
            c.lineWidth = 2
            c.strokeStyle = track
            c.beginPath(); c.arc(m, m, r, 0, 2 * Math.PI); c.stroke()
            if (fraction <= 0) return
            c.strokeStyle = arc
            c.lineCap = "round"
            c.beginPath(); c.arc(m, m, r, -Math.PI / 2, -Math.PI / 2 + 2 * Math.PI * Math.min(1, fraction)); c.stroke()
        }
    }
    Text {
        anchors.verticalCenter: parent.verticalCenter
        text: badge.done + " / " + badge.total
        color: badge.complete ? Theme.green : Theme.textMuted
        font.pixelSize: badge.fontSize
    }
}
