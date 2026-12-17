import QtQuick
import QtQuick.Controls
import Muistio

// Force-directed graph of notes and links (global, or local around one note)
Item {
    id: gv
    property bool local: false
    property string centerPath: ""      // local graph centre / highlighted note
    property int depth: 1
    property bool showUnresolved: false
    property bool compact: false        // smaller controls (right panel)

    signal openNote(string path, bool newTab)
    signal createNote(string name)

    property var nodes: []
    property var edges: []
    property var adj: []
    property var px: []
    property var py: []
    property var vx: []
    property var vy: []
    property var cache: ({})            // key -> {x, y}: keeps the layout stable across reloads
    property real zoom: 1
    property real panX: 0
    property real panY: 0
    property real alpha: 0
    property int hovered: -1
    property int dragging: -1
    property bool fitPending: true
    property bool userMoved: false      // panned/zoomed by hand: don't auto-fit

    function key(n) { return n.path !== "" ? n.path : "?" + n.name.toLowerCase() }

    function reload() {
        if (!visible) return
        if (local && centerPath === "") { nodes = []; edges = []; canvas.requestPaint(); return }
        const d = NoteStore.graphData(showUnresolved, local ? centerPath : "", depth)
        const ns = d.nodes, es = d.edges
        const x = [], y = [], ax = []
        const idx = {}
        for (let i = 0; i < ns.length; ++i) {
            idx[key(ns[i])] = i
            ax.push([])
        }
        for (const e of es) { ax[e[0]].push(e[1]); ax[e[1]].push(e[0]) }
        for (let i = 0; i < ns.length; ++i) {
            const c = cache[key(ns[i])]
            if (c) { x.push(c.x); y.push(c.y); continue }
            // new node: near an already-placed neighbour, else on a spiral
            let placed = false
            for (const j of ax[i]) {
                if (j < i) { x.push(x[j] + (Math.random() - 0.5) * 40); y.push(y[j] + (Math.random() - 0.5) * 40); placed = true; break }
            }
            if (!placed) {
                const a = i * 2.39996, r = 18 * Math.sqrt(i + 1)
                x.push(Math.cos(a) * r); y.push(Math.sin(a) * r)
            }
        }
        nodes = ns; edges = es; adj = ax
        px = x; py = y
        vx = new Array(ns.length).fill(0); vy = new Array(ns.length).fill(0)
        hovered = -1
        alpha = 1
        sim.start()
    }

    function tick() {
        const n = nodes.length
        if (n === 0) return
        const x = px, y = py, ux = vx, uy = vy, a = alpha
        // repulsion
        for (let i = 0; i < n; ++i) {
            for (let j = i + 1; j < n; ++j) {
                let dx = x[i] - x[j], dy = y[i] - y[j]
                let d2 = dx * dx + dy * dy
                if (d2 > 160000) continue
                if (d2 < 0.01) { dx = Math.random() - 0.5; dy = Math.random() - 0.5; d2 = 0.5 }
                const f = 1400 * a / d2
                ux[i] += dx * f; uy[i] += dy * f
                ux[j] -= dx * f; uy[j] -= dy * f
            }
        }
        // springs
        for (const e of edges) {
            const i = e[0], j = e[1]
            const dx = x[j] - x[i], dy = y[j] - y[i]
            const d = Math.sqrt(dx * dx + dy * dy) || 0.01
            const f = (d - 70) * 0.05 * a / d
            ux[i] += dx * f; uy[i] += dy * f
            ux[j] -= dx * f; uy[j] -= dy * f
        }
        // gravity, damping, integrate
        for (let i = 0; i < n; ++i) {
            ux[i] -= x[i] * 0.012 * a
            uy[i] -= y[i] * 0.012 * a
            ux[i] *= 0.55; uy[i] *= 0.55
            if (i === dragging) { ux[i] = 0; uy[i] = 0; continue }
            const sp = Math.sqrt(ux[i] * ux[i] + uy[i] * uy[i])
            if (sp > 30) { ux[i] *= 30 / sp; uy[i] *= 30 / sp }
            x[i] += ux[i]; y[i] += uy[i]
        }
        alpha = dragging >= 0 ? Math.max(alpha, 0.15) : alpha * 0.982
        if (alpha < 0.008) {
            alpha = 0
            sim.stop()
            if (!userMoved) fit()
            for (let i = 0; i < n; ++i) cache[key(nodes[i])] = { x: x[i], y: y[i] }
        }
        if (fitPending && (alpha < 0.3 || alpha === 0)) { fitPending = false; fit() }
    }

    function fit() {
        const n = nodes.length
        if (n === 0) return
        let x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9
        for (let i = 0; i < n; ++i) {
            x0 = Math.min(x0, px[i]); x1 = Math.max(x1, px[i])
            y0 = Math.min(y0, py[i]); y1 = Math.max(y1, py[i])
        }
        const w = Math.max(60, x1 - x0), h = Math.max(60, y1 - y0)
        // leave room for the controls at the top and the count at the bottom
        zoom = Math.max(0.25, Math.min(2, Math.min((width - 100) / w, (height - 150) / h)))
        panX = -(x0 + x1) / 2 * zoom
        panY = -(y0 + y1) / 2 * zoom + 15
        canvas.requestPaint()
    }

    function radius(i) { return (3.5 + Math.sqrt(nodes[i].degree) * 1.7) * Math.max(0.6, Math.min(zoom, 1.6)) }
    function sx(i) { return px[i] * zoom + panX + width / 2 }
    function sy(i) { return py[i] * zoom + panY + height / 2 }
    function nodeAt(mx, my) {
        let best = -1, bd = 1e9
        for (let i = 0; i < nodes.length; ++i) {
            const dx = sx(i) - mx, dy = sy(i) - my
            const d = dx * dx + dy * dy
            const r = radius(i) + 6
            if (d < r * r && d < bd) { bd = d; best = i }
        }
        return best
    }

    onVisibleChanged: if (visible) { fitPending = true; userMoved = false; reloadTimer.restart() }
    onCenterPathChanged: if (local) { fitPending = true; userMoved = false; reloadTimer.restart() } else canvas.requestPaint()
    onDepthChanged: { fitPending = true; reloadTimer.restart() }
    onShowUnresolvedChanged: reloadTimer.restart()
    onWidthChanged: canvas.requestPaint()
    onHeightChanged: canvas.requestPaint()
    Timer { id: reloadTimer; interval: 80; onTriggered: gv.reload() }
    Connections {
        target: NoteStore
        function onIndexChanged() { if (gv.visible) reloadTimer.restart() }
    }

    Timer {
        id: sim
        interval: 16
        repeat: true
        onTriggered: { gv.tick(); canvas.requestPaint() }
    }

    Canvas {
        id: canvas
        anchors.fill: parent
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const n = gv.nodes.length
            if (n === 0) return
            const h = gv.hovered
            const isNeighbour = i => h >= 0 && gv.adj[h].indexOf(i) >= 0
            const xs = [], ys = []
            for (let i = 0; i < n; ++i) { xs.push(gv.sx(i)); ys.push(gv.sy(i)) }

            // edges
            ctx.lineWidth = 1
            for (const e of gv.edges) {
                const hot = h >= 0 && (e[0] === h || e[1] === h)
                ctx.strokeStyle = hot ? Theme.purple : (h >= 0 ? Theme.surface : Theme.outline)
                ctx.lineWidth = hot ? 1.6 : 1
                ctx.beginPath()
                ctx.moveTo(xs[e[0]], ys[e[0]])
                ctx.lineTo(xs[e[1]], ys[e[1]])
                ctx.stroke()
            }

            // nodes
            for (let i = 0; i < n; ++i) {
                const node = gv.nodes[i]
                const current = node.path !== "" && node.path === gv.centerPath
                let c = node.unresolved ? Theme.muted : Theme.blue
                let a = 1
                if (current) c = Theme.orange
                if (h >= 0) {
                    if (i === h) c = Theme.purple
                    else if (!isNeighbour(i) && !current) a = 0.25
                }
                ctx.globalAlpha = a
                ctx.fillStyle = c
                ctx.beginPath()
                ctx.arc(xs[i], ys[i], gv.radius(i), 0, Math.PI * 2)
                ctx.fill()
                if (current) {
                    ctx.strokeStyle = Theme.orange
                    ctx.lineWidth = 2
                    ctx.beginPath()
                    ctx.arc(xs[i], ys[i], gv.radius(i) + 4, 0, Math.PI * 2)
                    ctx.stroke()
                }
            }

            // labels
            ctx.font = "12px sans-serif"
            ctx.textAlign = "center"
            ctx.textBaseline = "top"
            for (let i = 0; i < n; ++i) {
                const node = gv.nodes[i]
                const current = node.path !== "" && node.path === gv.centerPath
                const show = gv.zoom > 1.05 || n <= 30 || i === h || isNeighbour(i) || current || node.degree >= 4
                if (!show) continue
                ctx.globalAlpha = h >= 0 && i !== h && !isNeighbour(i) && !current ? 0.25 : 1
                ctx.fillStyle = i === h ? Theme.fg : (node.unresolved ? Theme.muted : Theme.fgDim)
                ctx.fillText(node.name, xs[i], ys[i] + gv.radius(i) + 4)
            }
            ctx.globalAlpha = 1
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton
        property real lastX
        property real lastY
        property real pressX
        property real pressY
        property int pressedNode: -1
        cursorShape: gv.dragging >= 0 || pressed ? Qt.ClosedHandCursor : gv.hovered >= 0 ? Qt.PointingHandCursor : Qt.OpenHandCursor

        onPressed: (m) => {
            pressX = lastX = m.x
            pressY = lastY = m.y
            pressedNode = gv.nodeAt(m.x, m.y)
            if (pressedNode >= 0 && m.button === Qt.LeftButton) gv.dragging = pressedNode
        }
        onPositionChanged: (m) => {
            if (!pressed) {
                const h = gv.nodeAt(m.x, m.y)
                if (h !== gv.hovered) { gv.hovered = h; canvas.requestPaint() }
                return
            }
            if (gv.dragging >= 0) {
                if (Math.abs(m.x - pressX) + Math.abs(m.y - pressY) > 3) {
                    gv.px[gv.dragging] = (m.x - gv.width / 2 - gv.panX) / gv.zoom
                    gv.py[gv.dragging] = (m.y - gv.height / 2 - gv.panY) / gv.zoom
                    gv.alpha = Math.max(gv.alpha, 0.25)
                    sim.start()
                }
            } else {
                gv.userMoved = true
                gv.panX += m.x - lastX
                gv.panY += m.y - lastY
                canvas.requestPaint()
            }
            lastX = m.x
            lastY = m.y
        }
        onReleased: (m) => {
            const moved = Math.abs(m.x - pressX) + Math.abs(m.y - pressY)
            gv.dragging = -1
            if (moved < 5 && pressedNode >= 0) {
                const node = gv.nodes[pressedNode]
                const newTab = m.button === Qt.MiddleButton || (m.modifiers & Qt.ControlModifier)
                if (node.unresolved) gv.createNote(node.name)
                else gv.openNote(node.path, newTab)
            }
            pressedNode = -1
        }
        onExited: if (gv.hovered >= 0) { gv.hovered = -1; canvas.requestPaint() }
    }

    WheelHandler {
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: (e) => {
            const dy = e.angleDelta.y !== 0 ? e.angleDelta.y : e.pixelDelta.y * 4
            const f = Math.pow(1.0015, dy)
            const nz = Math.max(0.2, Math.min(4, gv.zoom * f))
            const k = nz / gv.zoom
            const mx = e.x - gv.width / 2, my = e.y - gv.height / 2
            gv.panX = mx - (mx - gv.panX) * k
            gv.panY = my - (my - gv.panY) * k
            gv.zoom = nz
            gv.userMoved = true
            canvas.requestPaint()
        }
    }

    // ------------------------------------------------------------ controls
    Row {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: gv.compact ? 4 : 12
        spacing: 6

        Repeater {
            model: gv.local ? [1, 2, 3] : []
            delegate: Rectangle {
                required property int modelData
                readonly property bool on: gv.depth === modelData
                width: 30; height: 30
                radius: on ? 15 : 9
                color: on ? Theme.blue : (dm.containsMouse ? Theme.surfaceHi2 : Theme.surface)
                Behavior on radius { NumberAnimation { duration: 200; easing.type: Easing.OutBack } }
                Text { anchors.centerIn: parent; text: modelData; color: parent.on ? Theme.onAccent : Theme.fgDim; font.pixelSize: 12; font.weight: Font.DemiBold }
                MouseArea { id: dm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: gv.depth = modelData }
                Tip { visible: dm.containsMouse; text: qsTr("Show notes up to %1 link(s) away").arg(modelData) }
            }
        }

        Rectangle {
            height: 30
            width: unresRow.implicitWidth + 20
            radius: gv.showUnresolved ? 15 : 9
            color: gv.showUnresolved ? Theme.selection : (um.containsMouse ? Theme.surfaceHi2 : Theme.surface)
            Behavior on radius { NumberAnimation { duration: 200; easing.type: Easing.OutBack } }
            Row {
                id: unresRow
                anchors.centerIn: parent
                spacing: 6
                Icon { anchors.verticalCenter: parent.verticalCenter; name: "noteAdd"; size: 14; color: gv.showUnresolved ? Theme.blue : Theme.muted }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !gv.compact
                    text: qsTr("Uncreated")
                    color: gv.showUnresolved ? Theme.fg : Theme.fgDim
                    font.pixelSize: 12
                }
            }
            MouseArea { id: um; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: gv.showUnresolved = !gv.showUnresolved }
            Tip { visible: um.containsMouse; text: qsTr("Show links to notes that don't exist yet") }
        }

        IconButton {
            size: 30
            iconSize: 16
            icon: "fit"
            restColor: Theme.surface
            tooltip: qsTr("Fit to view")
            onClicked: { gv.userMoved = false; gv.fit() }
        }
    }

    Text {
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: gv.compact ? 6 : 16
        text: gv.nodes.length === 0 ? "" : qsTr("%1 notes · %2 links").arg(gv.nodes.length).arg(gv.edges.length)
        color: Theme.muted
        font.pixelSize: 11
    }

    Text {
        anchors.centerIn: parent
        width: parent.width - 40
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        visible: gv.nodes.length === 0
        text: gv.local && gv.centerPath === "" ? qsTr("Open a note to see its neighbourhood.")
                                               : qsTr("No notes to show yet.")
        color: Theme.muted
        font.pixelSize: 13
    }
}
