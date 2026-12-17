import QtQuick
import QtQuick.Controls
import Muistio

// Month calendar for daily notes: dots mark days that have a note
Popup {
    id: cal
    property int year: new Date().getFullYear()
    property int month: new Date().getMonth()     // 0-based
    property var noteDays: []
    property string selectedIso: ""
    signal picked(string isoDate)

    padding: 16
    width: 320
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 140 }
            NumberAnimation { property: "scale"; from: 0.9; to: 1; duration: 280; easing.type: Easing.OutBack }
        }
    }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }

    background: Rectangle { color: Theme.surfaceHi; radius: Theme.radiusXL; border.color: Theme.outline; border.width: 1 }

    function pad(n) { return n < 10 ? "0" + n : "" + n }
    function iso(y, m, d) { return y + "-" + pad(m + 1) + "-" + pad(d) }
    function refresh() { noteDays = NoteStore.dailyNoteDays(year, month + 1) }
    function shift(delta) {
        let m = month + delta, y = year
        while (m < 0) { m += 12; y-- }
        while (m > 11) { m -= 12; y++ }
        month = m; year = y
        refresh()
    }
    function goToday() {
        const t = new Date()
        year = t.getFullYear(); month = t.getMonth()
        refresh()
    }

    // ignore hover until the open animation has finished (avoids a stuck highlight)
    property bool settled: false
    onAboutToShow: settled = false
    onOpened: { refresh(); settleTimer.restart() }
    Timer { id: settleTimer; interval: 320; onTriggered: cal.settled = true }
    Connections {
        target: NoteStore
        function onIndexChanged() { if (cal.opened) cal.refresh() }
    }

    readonly property var cells: {
        const first = new Date(year, month, 1)
        const offset = (first.getDay() + 6) % 7          // Monday first
        const days = new Date(year, month + 1, 0).getDate()
        const out = []
        for (let i = 0; i < offset; ++i) out.push(0)
        for (let d = 1; d <= days; ++d) out.push(d)
        while (out.length % 7 !== 0) out.push(0)
        return out
    }

    contentItem: Column {
        spacing: 10

        Row {
            width: parent.width
            IconButton { icon: "chevronLeft"; size: 36; iconSize: 18; onClicked: cal.shift(-1) }
            Text {
                width: parent.width - 72
                height: 36
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                text: Qt.locale().standaloneMonthName(cal.month) + " " + cal.year
                color: Theme.fg
                font.pixelSize: 16
                font.weight: Font.DemiBold
                font.capitalization: Font.Capitalize
                MouseArea { anchors.fill: parent; onClicked: cal.goToday() }
            }
            IconButton { icon: "chevron"; size: 36; iconSize: 18; onClicked: cal.shift(1) }
        }

        Grid {
            columns: 7
            columnSpacing: 2
            rowSpacing: 2
            readonly property real cell: (parent.width - 12) / 7

            Repeater {
                model: 7
                Text {
                    required property int index
                    width: parent.cell
                    height: 24
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    text: {
                        const n = Qt.locale().dayName((index + 1) % 7, Locale.ShortFormat)
                        return /^\d+$/.test(n) || n === "" ? ["Mo","Tu","We","Th","Fr","Sa","Su"][index] : n.substring(0, 2)
                    }
                    color: Theme.muted
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                }
            }
            Repeater {
                model: cal.cells
                Item {
                    id: day
                    required property int modelData
                    readonly property bool real: modelData > 0
                    readonly property bool today: {
                        const t = new Date()
                        return real && t.getFullYear() === cal.year && t.getMonth() === cal.month && t.getDate() === modelData
                    }
                    readonly property bool hasNote: real && cal.noteDays.indexOf(modelData) >= 0
                    readonly property bool selected: real && cal.selectedIso === cal.iso(cal.year, cal.month, modelData)
                    width: parent.cell
                    height: parent.cell
                    Rectangle {
                        anchors.centerIn: parent
                        width: parent.width - 2
                        height: width
                        visible: day.real
                        radius: day.selected || dayMouse.pressed ? width * 0.3 : width / 2
                        color: day.selected ? Theme.blue : (dayHover.hovered && cal.settled) ? Theme.surfaceHi2 : "transparent"
                        border.width: day.today && !day.selected ? 1.5 : 0
                        border.color: Theme.blue
                        Behavior on radius { NumberAnimation { duration: 220; easing.type: Easing.OutBack } }
                        Behavior on color { ColorAnimation { duration: 120 } }
                    }
                    Text {
                        anchors.centerIn: parent
                        visible: day.real
                        text: day.modelData
                        color: day.selected ? Theme.onAccent : day.today ? Theme.blue : Theme.fg
                        font.pixelSize: 13
                        font.weight: day.today || day.selected ? Font.Bold : Font.Normal
                    }
                    Rectangle {
                        visible: day.hasNote
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 5
                        width: 5; height: 5; radius: 2.5
                        color: day.selected ? Theme.onAccent : Theme.purple
                    }
                    HoverHandler { id: dayHover; enabled: day.real; cursorShape: Qt.PointingHandCursor }
                    MouseArea {
                        id: dayMouse
                        anchors.fill: parent
                        enabled: day.real
                        onClicked: { cal.picked(cal.iso(cal.year, cal.month, day.modelData)); cal.close() }
                    }
                }
            }
        }

        FilledButton {
            width: parent.width
            text: qsTr("Today's note")
            icon: "calendar"
            tonal: true
            onClicked: {
                const t = new Date()
                cal.picked(cal.iso(t.getFullYear(), t.getMonth(), t.getDate()))
                cal.close()
            }
        }
    }
}
