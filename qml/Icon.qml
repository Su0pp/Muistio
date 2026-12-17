import QtQuick
import QtQuick.Shapes

// Stroke icons on a 24×24 grid
Item {
    id: root
    property string name: "note"
    property color color: Theme.fg
    property real size: 20
    property real strokeWidth: 1.8

    implicitWidth: size
    implicitHeight: size

    readonly property var paths: ({
        note: "M6 3h8l5 5v13H6z M14 3v5h5 M9 13h7 M9 17h5",
        noteAdd: "M6 3h8l5 5v13H6z M14 3v5h5 M12.5 11v7 M9 14.5h7",
        folder: "M3 6.5h6l2 2h10v10.5H3z",
        folderOpen: "M3 19V5.5h6l2 2h8V11 M3 19l3.2-8H22l-3.2 8z",
        folderAdd: "M3 6.5h6l2 2h10v10.5H3z M12 11v6 M9 14h6",
        plus: "M12 5v14 M5 12h14",
        search: "M4 10.5a6.5 6.5 0 1 0 13 0a6.5 6.5 0 1 0 -13 0 M15.5 15.5L20 20",
        chevron: "M9.5 6l6 6-6 6",
        trash: "M4 7h16 M9 7V4h6v3 M6.5 7l1 13h9l1-13 M10 11v6 M14 11v6",
        pencil: "M4 20h4L19 9l-4-4L4 16z M13 7l4 4",
        sidebar: "M4 5h16v14H4z M9.5 5v14",
        more: "M12 5.5v0.05 M12 12v0.05 M12 18.5v0.05",
        close: "M6.5 6.5l11 11 M17.5 6.5l-11 11",
        external: "M14 4h6v6 M20 4l-9 9 M18 14v6H4V6h6",
        check: "M5 12.5l4.5 4.5L19 7.5"
    })

    Shape {
        width: 24
        height: 24
        scale: root.size / 24
        transformOrigin: Item.TopLeft
        ShapePath {
            strokeColor: root.color
            strokeWidth: root.name === "more" ? 2.8 : root.strokeWidth
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: root.paths[root.name] || "" }
        }
    }
}
