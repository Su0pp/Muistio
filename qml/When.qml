pragma Singleton
import QtQuick

// Dates as people say them
QtObject {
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
