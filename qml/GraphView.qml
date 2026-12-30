import QtQuick
import QtQuick.Controls
import Muistio

// Force-directed graph of notes and links (global, or local around one note)
Item {
    id: gv
    property bool local: false
    property string centerPath: ""      // local graph centre / highlighted note
    // kept between runs; the local graph has its own set
    readonly property string prefix: local ? "localGraph" : "graph"
    property int depth: NoteStore.setting("graphDepth", 1)
    property bool showUnresolved: NoteStore.setting(prefix + "Uncreated", false)
    property bool showUnlinked: NoteStore.setting("graphUnlinked", true)
    property string groupBy: NoteStore.setting(prefix + "GroupBy", "")     // "" | "folder" | "tag"
    property var hiddenGroups: ({})     // index -> true: clicked away in the legend
    property var legend: []             // [{group, name, count}]
    property int hotGroup: -2           // pointed at in the legend; -2 = none
    property bool compact: false        // smaller controls (right panel)

    signal openNote(string path, bool newTab)
    signal createNote(string name)

    property var nodes: []
    property var edges: []
    property var adj: []
    property var px: []
    property var py: []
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
        const d = NoteStore.graphData({ unresolved: showUnresolved, unlinked: showUnlinked, groupBy: groupBy,
                                        center: local ? centerPath : "", depth: depth,
                                        query: local ? "" : filter.text })
        let ns = d.nodes, es = d.edges
        updateLegend(ns, d.groups)
        if (Object.keys(hiddenGroups).length > 0) {
            const at = [], kept = []
            for (const n of ns) {
                const show = n.unresolved || !hiddenGroups[n.group] || (local && n.path === centerPath)
                at.push(show ? kept.length : -1)
                if (show) kept.push(n)
            }
            ns = kept
            es = es.filter(e => at[e[0]] >= 0 && at[e[1]] >= 0).map(e => [at[e[0]], at[e[1]]])
        }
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
        // saving a note reloads the graph, but usually nothing in it has changed
        const same = ns.length === nodes.length && es.length === edges.length
                     && ns.every((n, i) => key(n) === key(nodes[i])) && es.every((e, i) => e[0] === edges[i][0] && e[1] === edges[i][1])
        const known = ns.filter(n => cache[key(n)]).length
        nodes = ns; edges = es; adj = ax
        hovered = -1
        if (same) { canvas.requestPaint(); return }
        px = x; py = y
        layout.start(x, y, es)
        alpha = known > ns.length * 0.8 ? 0.4 : 1       // a few new ones only need a nudge
        sim.start()
    }

    readonly property var groupColors: [Theme.blue, Theme.green, Theme.purple, Theme.yellow, Theme.cyan, Theme.red, Theme.orange]
    function groupColor(g) { return g < 0 ? Theme.muted : g < groupColors.length ? groupColors[g] : Theme.textMuted }

    function updateLegend(ns, names) {
        hotGroup = -2
        if (groupBy === "") { legend = []; return }
        const counts = {}
        for (const n of ns) if (!n.unresolved) counts[n.group] = (counts[n.group] || 0) + 1
        const out = []
        const add = (g, name) => { if (counts[g]) out.push({ group: g, name: name, count: counts[g] }) }
        for (let g = 0; g < names.length; ++g)
            add(g, groupBy === "tag" ? "#" + names[g] : names[g] !== "" ? names[g] : qsTr("Notes"))
        add(names.length, qsTr("Other"))
        add(-1, qsTr("No tag"))
        legend = out
    }
    function toggleGroup(g) {
        const h = Object.assign({}, hiddenGroups)
        if (h[g]) delete h[g]; else h[g] = true
        hiddenGroups = h
        reload()
    }
    function nextGrouping() { groupBy = groupBy === "" ? "folder" : groupBy === "folder" ? "tag" : "" }

    GraphLayout { id: layout }
    function readLayout() {
        px = new Float64Array(layout.xs())
        py = new Float64Array(layout.ys())
    }
    function tick() {
        const n = nodes.length
        if (n === 0) { sim.stop(); return }
        alpha = layout.step(alpha, dragging, n > 1500 ? 140 : 24)     // fewer, bigger steps when each frame is slow to draw
        readLayout()
        if (alpha === 0) {
            sim.stop()
            if (!userMoved) fit()
            for (let i = 0; i < n; ++i) cache[key(nodes[i])] = { x: px[i], y: py[i] }
        }
        if (fitPending && !userMoved && (alpha < 0.3 || alpha === 0)) { fitPending = false; fit() }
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

    Component.onCompleted: if (visible) reloadTimer.restart()
    onVisibleChanged: if (visible) { fitPending = true; userMoved = false; reloadTimer.restart() }
    onCenterPathChanged: if (local) { fitPending = true; userMoved = false; reloadTimer.restart() } else canvas.requestPaint()
    onDepthChanged: { NoteStore.setSetting("graphDepth", depth); userMoved = false; fitPending = true; reloadTimer.restart() }
    onShowUnresolvedChanged: { NoteStore.setSetting(prefix + "Uncreated", showUnresolved); reloadTimer.restart() }
    onShowUnlinkedChanged: { NoteStore.setSetting("graphUnlinked", showUnlinked); reloadTimer.restart() }
    onGroupByChanged: { NoteStore.setSetting(prefix + "GroupBy", groupBy); hiddenGroups = ({}); hotGroup = -2; reloadTimer.restart() }
    onHotGroupChanged: canvas.requestPaint()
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
            const shown = []            // the ones on screen
            for (let i = 0; i < n; ++i) {
                const x = gv.sx(i), y = gv.sy(i)
                xs.push(x); ys.push(y)
                if (x > -80 && y > -40 && x < width + 80 && y < height + 40) shown.push(i)
            }

            // edges
            ctx.lineWidth = 1
            // all in one go, then the ones of the note under the pointer. Thousands of
            // links take long to draw, so then only once the notes have stopped moving.
            const drawLinks = gv.edges.length < 4000 || !sim.running
            for (const hot of !drawLinks ? [] : h >= 0 ? [false, true] : [false]) {
                ctx.strokeStyle = hot ? Theme.purple : (h >= 0 ? Theme.surface : Theme.outline)
                ctx.lineWidth = hot ? 1.6 : 1
                ctx.beginPath()
                for (const e of gv.edges) {
                    if ((h >= 0 && (e[0] === h || e[1] === h)) !== hot) continue
                    const x0 = xs[e[0]], y0 = ys[e[0]], x1 = xs[e[1]], y1 = ys[e[1]]
                    if ((x0 < 0 && x1 < 0) || (y0 < 0 && y1 < 0) || (x0 > width && x1 > width) || (y0 > height && y1 > height)) continue
                    ctx.moveTo(x0, y0)
                    ctx.lineTo(x1, y1)
                }
                ctx.stroke()
            }

            // nodes: the ones that look the same together
            const grouped = gv.groupBy !== ""
            const looks = {}
            let current = -1
            for (const i of shown) {
                const node = gv.nodes[i]
                const isCurrent = node.path !== "" && node.path === gv.centerPath
                let c = node.unresolved ? Theme.muted : grouped ? gv.groupColor(node.group) : Theme.blue
                let a = 1
                if (isCurrent) { current = i; if (!grouped) c = Theme.orange }
                if (gv.hotGroup > -2 && (node.unresolved || node.group !== gv.hotGroup)) a = 0.2
                if (h >= 0) {
                    if (i === h) c = grouped ? Theme.fg : Theme.purple
                    else if (!isNeighbour(i) && !isCurrent) a = 0.25
                }
                const look = c + a
                if (!looks[look]) looks[look] = { color: c, alpha: a, nodes: [] }
                looks[look].nodes.push(i)
            }
            for (const k in looks) {
                ctx.globalAlpha = looks[k].alpha
                ctx.fillStyle = looks[k].color
                ctx.beginPath()
                for (const i of looks[k].nodes) {
                    const rad = gv.radius(i)
                    ctx.moveTo(xs[i] + rad, ys[i])
                    ctx.arc(xs[i], ys[i], rad, 0, Math.PI * 2)
                }
                ctx.fill()
            }
            if (current >= 0) {
                ctx.globalAlpha = 1
                ctx.strokeStyle = grouped ? Theme.fg : Theme.orange
                ctx.lineWidth = 2
                ctx.beginPath()
                ctx.arc(xs[current], ys[current], gv.radius(current) + 4, 0, Math.PI * 2)
                ctx.stroke()
            }

            // labels
            ctx.font = "12px sans-serif"
            ctx.textAlign = "center"
            ctx.textBaseline = "top"
            // with hundreds on screen names would only cover each other: the most linked ones get theirs
            const crowded = shown.length > 200
            const enough = crowded ? shown.map(i => gv.nodes[i].degree).sort((a, b) => b - a)[60] : 0
            for (const i of shown) {
                const node = gv.nodes[i]
                const current = node.path !== "" && node.path === gv.centerPath
                const faded = gv.hotGroup > -2 && (node.unresolved || node.group !== gv.hotGroup)
                const show = i === h || isNeighbour(i) || current
                             || (crowded ? node.degree > enough : gv.zoom > 1.05 || n <= 30 || node.degree >= 4)
                if (!show) continue
                ctx.globalAlpha = faded || h >= 0 && i !== h && !isNeighbour(i) && !current ? 0.25 : 1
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
                    layout.place(gv.dragging, (m.x - gv.width / 2 - gv.panX) / gv.zoom, (m.y - gv.height / 2 - gv.panY) / gv.zoom)
                    gv.readLayout()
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
    // the whole graph: a filter with the same syntax as the search panel
    Rectangle {
        id: filterBox
        visible: !gv.local
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.margins: 12
        width: Math.min(300, gv.width - controls.width - 36)
        height: 36
        radius: filter.activeFocus ? 12 : 18
        color: Theme.surface
        border.width: filter.activeFocus ? 1.5 : 0
        border.color: Theme.blue
        Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Theme.springType } }
        Icon { x: 12; anchors.verticalCenter: parent.verticalCenter; name: "search"; size: 15; color: Theme.muted }
        TextField {
            id: filter
            anchors.fill: parent
            leftPadding: 36
            rightPadding: text === "" ? 12 : 34
            placeholderText: qsTr("Filter notes (tag: path: file: work too)")
            placeholderTextColor: Theme.muted
            color: Theme.fg
            selectionColor: Theme.selectionStrong
            selectedTextColor: Theme.fg
            font.pixelSize: 13
            background: null
            onTextChanged: { gv.userMoved = false; gv.fitPending = true; filterTimer.restart() }
            Keys.onEscapePressed: { if (text !== "") text = ""; else gv.forceActiveFocus() }
            Timer { id: filterTimer; interval: 180; onTriggered: gv.reload() }
            TextMenuArea {}
        }
        IconButton {
            anchors.right: parent.right
            anchors.rightMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            visible: filter.text !== ""
            size: 28
            iconSize: 12
            icon: "close"
            tooltip: qsTr("Clear the filter")
            onClicked: filter.text = ""
        }
    }

    // around one note: how many links away to go
    Rectangle {
        visible: gv.local
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: controls.left
        anchors.margins: gv.compact ? 4 : 12
        anchors.rightMargin: 6
        height: 32
        radius: 16
        color: Theme.surface
        Slider {
            id: depthSlider
            anchors.left: parent.left
            anchors.right: depthLabel.left
            anchors.leftMargin: 8
            anchors.rightMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            height: 28
            from: 1; to: 5; stepSize: 1
            snapMode: Slider.SnapAlways
            value: gv.depth
            onMoved: gv.depth = Math.round(value)
            background: Rectangle {
                x: depthSlider.leftPadding
                anchors.verticalCenter: parent.verticalCenter
                width: depthSlider.availableWidth
                height: 8
                radius: 4
                color: Theme.surfaceHi2
                Rectangle {
                    width: depthSlider.visualPosition * (parent.width - 4) + 4
                    height: parent.height
                    radius: 4
                    color: Theme.blue
                }
            }
            // a bar that narrows when pressed, like the Material 3 slider
            handle: Rectangle {
                x: depthSlider.leftPadding + depthSlider.visualPosition * (depthSlider.availableWidth - width)
                anchors.verticalCenter: parent.verticalCenter
                width: depthSlider.pressed ? 4 : 6
                height: 22
                radius: width / 2
                color: Theme.fg
                border.width: 0
            }
            Tip { visible: depthSlider.hovered && !depthSlider.pressed; text: gv.depth === 1 ? qsTr("Notes 1 link away") : qsTr("Notes up to %1 links away").arg(gv.depth) }
        }
        Text {
            id: depthLabel
            anchors.right: parent.right
            anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            text: gv.depth
            color: Theme.fg
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }
    }

    Row {
        id: controls
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: gv.compact ? 4 : 12
        spacing: 6

        GraphChip {
            icon: gv.groupBy === "folder" ? "folder" : gv.groupBy === "tag" ? "tag" : "palette"
            text: gv.compact ? "" : gv.groupBy === "folder" ? qsTr("By folder") : gv.groupBy === "tag" ? qsTr("By tag") : qsTr("Colours")
            on: gv.groupBy !== ""
            tooltip: gv.groupBy === "" ? qsTr("Colour notes by folder") : gv.groupBy === "folder" ? qsTr("Coloured by folder. Click for tags") : qsTr("Coloured by tag. Click to turn off")
            onClicked: gv.nextGrouping()
        }
        GraphChip {
            visible: !gv.local
            icon: "graph"
            text: gv.compact ? "" : qsTr("Unlinked")
            on: gv.showUnlinked
            tooltip: qsTr("Show notes without any links")
            onClicked: gv.showUnlinked = !gv.showUnlinked
        }
        GraphChip {
            icon: "noteAdd"
            text: gv.compact ? "" : qsTr("Uncreated")
            on: gv.showUnresolved
            tooltip: qsTr("Show links to notes that don't exist yet")
            onClicked: gv.showUnresolved = !gv.showUnresolved
        }
        GraphChip {
            icon: "fit"
            tooltip: qsTr("Fit to view")
            onClicked: { gv.userMoved = false; gv.fit() }
        }
    }

    // what the colours mean; point at one to highlight it, click to hide it
    Column {
        anchors.left: parent.left
        anchors.bottom: countText.top
        anchors.leftMargin: gv.compact ? 2 : 10
        anchors.bottomMargin: 6
        visible: gv.height > 260
        Repeater {
            model: gv.legend
            delegate: Rectangle {
                id: item
                required property var modelData
                readonly property bool off: gv.hiddenGroups[modelData.group] === true
                width: legendRow.implicitWidth + 16
                height: gv.compact ? 22 : 26
                radius: height / 2
                color: legendMouse.containsMouse ? Theme.surfaceHi : "transparent"
                opacity: off ? 0.5 : 1
                Row {
                    id: legendRow
                    x: 6
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 10; height: 10; radius: 5
                        color: item.off ? "transparent" : gv.groupColor(item.modelData.group)
                        border.width: 2
                        border.color: gv.groupColor(item.modelData.group)
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(implicitWidth, gv.compact ? 110 : 180)
                        text: item.modelData.name
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: Theme.fgDim
                        font.pixelSize: gv.compact ? 11 : 12
                        font.strikeout: item.off
                    }
                    Text { anchors.verticalCenter: parent.verticalCenter; text: item.modelData.count; color: Theme.muted; font.pixelSize: 11 }
                }
                MouseArea {
                    id: legendMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: gv.toggleGroup(item.modelData.group)
                    onContainsMouseChanged: gv.hotGroup = containsMouse && !item.off ? item.modelData.group : -2
                }
            }
        }
    }

    Text {
        id: countText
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
                                               : filter.text !== "" ? qsTr("No notes match the filter.") : qsTr("No notes to show yet.")
        color: Theme.muted
        font.pixelSize: 13
    }
}
