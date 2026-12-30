import QtQuick
import QtQuick.Controls
import Muistio

// Month calendar for daily notes and due dates. A purple dot marks a day with a
// note, an orange one (red once it's late) a day with tasks due.
Popup {
    id: cal
    property int year: new Date().getFullYear()
    property int month: new Date().getMonth()     // 0-based
    property var noteDays: []
    property string selectedIso: ""
    signal picked(string isoDate)
    // choosing a task's due date instead of a daily note; "" removes it
    property bool forDue: false
    property var onDue: null
    property var dueDays: ({})                    // day -> the tasks due on it
    property int hoveredDay: 0
    function pickDue(current, callback) {
        forDue = true
        onDue = callback
        selectedIso = current
        const d = current !== "" ? new Date(current + "T00:00") : new Date()
        year = d.getFullYear(); month = d.getMonth()
        open()
    }
    function choose(iso) {
        const f = onDue
        close()
        if (forDue) { if (f) f(iso) }
        else picked(iso)
    }
    function plusDays(n) { const t = new Date(); return When.iso(new Date(t.getFullYear(), t.getMonth(), t.getDate() + n)) }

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
    function refresh() {
        noteDays = NoteStore.dailyNoteDays(year, month + 1)
        const due = {}
        for (const d of NoteStore.dueDays(year, month + 1)) due[d.day] = d.tasks
        dueDays = due
    }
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
                    readonly property bool hasDue: real && cal.dueDays[modelData] !== undefined
                    Row {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 5
                        spacing: 3
                        Rectangle {
                            visible: day.hasNote
                            width: 5; height: 5; radius: 2.5
                            color: day.selected ? Theme.onAccent : Theme.purple
                        }
                        Rectangle {
                            visible: day.hasDue
                            width: 5; height: 5; radius: 2.5
                            color: day.selected ? Theme.onAccent
                                 : cal.iso(cal.year, cal.month, day.modelData) < When.today ? Theme.red : Theme.orange
                        }
                    }
                    HoverHandler {
                        id: dayHover
                        enabled: day.real
                        cursorShape: Qt.PointingHandCursor
                        onHoveredChanged: {
                            if (hovered) cal.hoveredDay = day.modelData
                            else if (cal.hoveredDay === day.modelData) cal.hoveredDay = 0
                        }
                    }
                    MouseArea {
                        id: dayMouse
                        anchors.fill: parent
                        enabled: day.real
                        onClicked: cal.choose(cal.iso(cal.year, cal.month, day.modelData))
                    }
                }
            }
        }

        // what's due on the day you point at
        Text {
            readonly property var tasks: cal.dueDays[cal.hoveredDay] || []
            visible: Object.keys(cal.dueDays).length > 0
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: tasks.length === 0 ? " " : tasks.length === 1 ? qsTr("Due: %1").arg(tasks[0])
                : qsTr("%1 due: %2").arg(tasks.length).arg(tasks.join(", "))
            textFormat: Text.PlainText
            color: Theme.fgDim
            font.pixelSize: 12
        }

        Row {
            visible: cal.forDue
            width: parent.width
            spacing: 4
            Repeater {
                model: [ { text: qsTr("Today"), iso: () => cal.plusDays(0) }, { text: qsTr("Tomorrow"), iso: () => cal.plusDays(1) },
                         { text: qsTr("In a week"), iso: () => cal.plusDays(7) } ]
                delegate: Rectangle {
                    required property var modelData
                    width: (parent.width - 8) / 3
                    height: 36
                    radius: qm.pressed ? 8 : 18
                    color: qm.containsMouse ? Qt.lighter(Theme.surfaceHi2, 1.2) : Theme.surfaceHi2
                    Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
                    Text { anchors.centerIn: parent; text: modelData.text; color: Theme.fg; font.pixelSize: 13; font.weight: Font.Medium }
                    MouseArea { id: qm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: cal.choose(modelData.iso()) }
                }
            }
        }
        FilledButton {
            visible: cal.forDue && cal.selectedIso !== ""
            width: parent.width
            text: qsTr("Remove due date")
            icon: "close"
            tonal: true
            onClicked: cal.choose("")
        }
        FilledButton {
            visible: !cal.forDue
            width: parent.width
            text: qsTr("Today's note")
            icon: "calendar"
            tonal: true
            onClicked: {
                const t = new Date()
                cal.choose(cal.iso(t.getFullYear(), t.getMonth(), t.getDate()))
            }
        }
    }
}
