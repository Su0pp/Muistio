import QtQuick
import QtQuick.Shapes
import Muistio

// "Cookie" shape from the M3 Expressive shape set, slowly turning
Item {
    id: root
    property bool hasNotes: true
    signal newNote()

    function cookiePath(cx, cy, r, amp, lobes) {
        let d = ""
        const steps = 240
        for (let i = 0; i <= steps; ++i) {
            const t = i / steps * Math.PI * 2
            const rr = r + amp * Math.cos(lobes * t)
            const x = cx + rr * Math.cos(t)
            const y = cy + rr * Math.sin(t)
            d += (i === 0 ? "M" : "L") + x.toFixed(2) + " " + y.toFixed(2) + " "
        }
        return d + "Z"
    }

    Column {
        anchors.centerIn: parent
        spacing: 20

        Item {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 150
            height: 150

            Shape {
                anchors.fill: parent
                RotationAnimation on rotation {
                    from: 0; to: 360; duration: 60000
                    loops: Animation.Infinite
                    running: root.visible
                }
                ShapePath {
                    fillColor: Theme.surfaceHi2
                    strokeColor: "transparent"
                    PathSvg { path: root.cookiePath(75, 75, 64, 7, 9) }
                }
            }
            Icon {
                anchors.centerIn: parent
                name: "note"
                size: 56
                strokeWidth: 1.5
                color: Theme.blue
            }
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.hasNotes ? qsTr("Nothing open") : qsTr("No notes yet")
            color: Theme.fg
            font.pixelSize: 24
            font.weight: Font.DemiBold
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.hasNotes ? qsTr("Pick a note from the sidebar, or start a new one.")
                                : qsTr("Your notes are plain Markdown files in %1").arg(NoteStore.rootPath)
            color: Theme.muted
            font.pixelSize: 14
        }
        Item { width: 1; height: 4 }
        FilledButton {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("New note")
            icon: "plus"
            onClicked: root.newNote()
        }
    }
}
