pragma Singleton
import QtQuick

// Dates as people say them
QtObject {
    id: when_
    // today's date, kept right while the app stays open: checked just after
    // midnight, and when the window is used again (the computer may have slept)
    property string today: iso(new Date())
    property Timer midnight: Timer {
        running: true
        interval: when_.untilMidnight()
        onTriggered: when_.check()
    }
    property Connections active: Connections {
        target: Qt.application
        function onStateChanged() { if (Qt.application.state === Qt.ApplicationActive) when_.check() }
    }
    function untilMidnight() {
        const n = new Date()
        return new Date(n.getFullYear(), n.getMonth(), n.getDate() + 1).getTime() - n.getTime() + 1000
    }
    function check() {
        today = iso(new Date())
        midnight.interval = untilMidnight()
        midnight.restart()
    }
    function iso(d) {
        const pad = n => n < 10 ? "0" + n : "" + n
        return d.getFullYear() + "-" + pad(d.getMonth() + 1) + "-" + pad(d.getDate())
    }
    function dueState(iso, done) { return done ? "done" : iso < today ? "overdue" : iso === today ? "today" : "later" }

    function when(ms) {
        const d = new Date(ms)
        const now = new Date()
        const day = 24 * 3600 * 1000
        const startToday = new Date(now.getFullYear(), now.getMonth(), now.getDate()).getTime()
        const time = d.toLocaleTimeString(Qt.locale(), "HH:mm")
        if (ms >= startToday) return qsTr("Today %1").arg(time)
        if (ms >= startToday - day) return qsTr("Yesterday %1").arg(time)
        if (d.getFullYear() === now.getFullYear()) return d.toLocaleDateString(Qt.locale(), "d MMM") + " " + time
        return d.toLocaleDateString(Qt.locale(), "d MMM yyyy") + " " + time
    }
    function ago(ms) {
        const s = Math.max(0, (Date.now() - ms) / 1000)
        if (s < 60) return qsTr("just now")
        if (s < 3600) return qsTr("%1 min ago").arg(Math.floor(s / 60))
        if (s < 86400) return Math.floor(s / 3600) === 1 ? qsTr("1 hour ago") : qsTr("%1 hours ago").arg(Math.floor(s / 3600))
        const days = Math.floor(s / 86400)
        return days === 1 ? qsTr("1 day ago") : qsTr("%1 days ago").arg(days)
    }
}
