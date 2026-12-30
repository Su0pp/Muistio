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
        check: "M5 12.5l4.5 4.5L19 7.5",
        book: "M3.5 5.5C6 4.4 9.3 4.6 12 6.5c2.7-1.9 6-2.1 8.5-1V19c-2.5-1.1-5.8-.9-8.5 1-2.7-1.9-6-2.1-8.5-1z M12 6.5V20",
        split: "M4 5h16v14H4z M12 5v14",
        folderMove: "M3 7a2 2 0 012-2h4l2 2h8a2 2 0 012 2v8a2 2 0 01-2 2H5a2 2 0 01-2-2z M9 13h6 M12.5 10.5L15 13l-2.5 2.5",
        spell: "M4 15l3.5-9 3.5 9 M5.3 12h4.4 M13 15.5l2.5 2.5L21 12.5",
        blank: "",
        export: "M12 15V4 M8 8l4-4 4 4 M5 13v5a2 2 0 002 2h10a2 2 0 002-2v-5",
        history: "M3.5 12a8.5 8.5 0 102.6-6.1 M3.5 4.5v4h4 M12 8v4.2l2.8 1.8",
        home: "M4 11l8-6.5 8 6.5 M6 9.5V19h4.5v-5h3v5H18V9.5",
        palette: "M12 4a8 8 0 1 0 0 16c1.6 0 2.2-1 1.8-2.2-.5-1.5.4-2.8 2-2.8h1.7c1.5 0 2.5-1.2 2.5-3C20 7.5 16.4 4 12 4z M8 11.5h.01 M11 8h.01 M15 8.5h.01",
        template: "M4 4h16v5H4z M4 13h7v7H4z M15 13h5 M15 16.5h5 M15 20h5",
        file: "M6 3h8l4 4v14H6z M14 3v4h4",
        arrowUp: "M6 11l6-6 6 6 M12 5v14",
        arrowDown: "M6 13l6 6 6-6 M12 19V5",
        hideDone: "M4 6l2 2 3-4 M12 6h8 M4 13h.01 M12 13h8 M4 20h.01 M12 20h8",
        keyboard: "M3 7h18v11H3z M7 11h.01 M11 11h.01 M15 11h.01 M17.5 11h.01 M8 14.5h8",
        info: "M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18z M12 11v5 M12 8h.01",
        bulb: "M9 18h6 M10 21h4 M12 3a6 6 0 0 0-3.6 10.8c.7.6 1.1 1.3 1.1 2.2h5c0-.9.4-1.6 1.1-2.2A6 6 0 0 0 12 3z",
        important: "M4 5h16v11h-7l-4 4v-4H4z M12 8v3 M12 13.5h.01",
        warning: "M12 4L2.8 20h18.4z M12 10v4.5 M12 17.2h.01",
        zap: "M13 3L5 13.5h6L10 21l8-10.5h-6z",
        bug: "M8 9a4 4 0 0 1 8 0v6a4 4 0 0 1-8 0z M9 6L7 3.5 M15 6l2-2.5 M8 12H3.5 M16 12h4.5 M8 9L4.5 7 M16 9l3.5-2 M8 15.5l-3 2.5 M16 15.5l3 2.5",
        list: "M9 6h11 M9 12h11 M9 18h11 M4.5 6h.01 M4.5 12h.01 M4.5 18h.01",
        quote: "M10 7H5v6h5z M10 13c0 2.5-1.5 4-4 4 M19 7h-5v6h5z M19 13c0 2.5-1.5 4-4 4",
        table: "M4 5h16v14H4z M4 10h16 M4 14.5h16 M12 5v14",
        alignLeft: "M4 6h16 M4 12h10 M4 18h13",
        alignCenter: "M4 6h16 M7 12h10 M5.5 18h13",
        alignRight: "M4 6h16 M10 12h10 M7 18h13",
        replace: "M4 8h13 M14 5l3 3-3 3 M20 16H7 M10 13l-3 3 3 3",
        undo: "M9 14L4 9l5-5 M4 9h10.5a5.5 5.5 0 0 1 0 11H11",
        redo: "M15 14l5-5-5-5 M20 9H9.5a5.5 5.5 0 0 0 0 11H13",
        cut: "M4 6a2.5 2.5 0 1 0 5 0a2.5 2.5 0 1 0 -5 0 M4 18a2.5 2.5 0 1 0 5 0a2.5 2.5 0 1 0 -5 0 M8.6 7.6L20 18 M8.6 16.4L20 6",
        copy: "M8.5 8.5h11v11.5h-11z M5 15.5V4h11",
        paste: "M8 4.5H5.5V21h13V4.5H16 M9 3h6v3.5H9z",
        selectAll: "M4 4h16v16H4z M8.5 8.5h7v7h-7z",
        bold: "M7 4.5h5.5a3.75 3.75 0 0 1 0 7.5H7z M7 12h6.5a3.75 3.75 0 0 1 0 7.5H7z",
        italic: "M10 4.5h8 M6 19.5h8 M14 4.5l-4 15",
        link: "M10 14a4 4 0 0 0 5.7 0l3-3a4 4 0 0 0-5.7-5.7l-1 1 M14 10a4 4 0 0 0-5.7 0l-3 3a4 4 0 0 0 5.7 5.7l1-1",
        task: "M4 5h6v6H4z M5.5 8l1.5 1.5 2.5-3 M13.5 8H20 M4 14h6v6H4z M13.5 17H20",
        panelRight: "M4 5h16v14H4z M14.5 5v14",
        chevronUp: "M6 14.5l6-6 6 6",
        chevronDown: "M6 9.5l6 6 6-6",
        backlink: "M10 14a4 4 0 0 0 5.7 0l3-3a4 4 0 0 0-5.7-5.7l-1 1 M14 10a4 4 0 0 0-5.7 0l-3 3a4 4 0 0 0 5.7 5.7l1-1",
        arrowOut: "M7 17L17 7 M9 7h8v8",
        tag: "M5 9h15 M4 15h15 M10.5 4L8.5 20 M15.5 4l-2 16",
        pin: "M9 3.5h6l-.8 6.5 3.3 3.5h-11l3.3-3.5z M12 13.5V21",
        calendar: "M4 5.5h16v15H4z M4 10h16 M8.5 3v4 M15.5 3v4",
        outline: "M4 6h16 M8 12h12 M12 18h8",
        command: "M9 9V6.5A2.5 2.5 0 1 0 6.5 9H17.5A2.5 2.5 0 1 0 15 6.5V17.5A2.5 2.5 0 1 0 17.5 15H6.5A2.5 2.5 0 1 0 9 17.5z",
        chevronLeft: "M14.5 6l-6 6 6 6",
        files: "M6 3h8l5 5v13H6z M14 3v5h5",
        graph: "M6 6.5a2.5 2.5 0 1 0 0.01 0z M18 5a2.5 2.5 0 1 0 0.01 0z M12 16.5a2.5 2.5 0 1 0 0.01 0z M8 8l3 6.5 M16.2 7.2L13.2 14.6 M8.5 5.4L15.5 4.9",
        minus: "M5 12h14",
        gear: "M12 15a3 3 0 1 0 0-6a3 3 0 1 0 0 6z M19.4 13.5l1.6 1.2-2 3.4-1.9-.7a7.5 7.5 0 0 1-2.2 1.3l-.3 2h-4l-.3-2a7.5 7.5 0 0 1-2.2-1.3l-1.9.7-2-3.4 1.6-1.2a7.6 7.6 0 0 1 0-3l-1.6-1.2 2-3.4 1.9.7a7.5 7.5 0 0 1 2.2-1.3l.3-2h4l.3 2a7.5 7.5 0 0 1 2.2 1.3l1.9-.7 2 3.4-1.6 1.2a7.6 7.6 0 0 1 0 3z",
        code: "M8.5 7l-5 5 5 5 M15.5 7l5 5-5 5",
        fit: "M4 9V4h5 M15 4h5v5 M20 15v5h-5 M9 20H4v-5",
        help: "M12 21a9 9 0 1 0 0-18a9 9 0 1 0 0 18z M9.5 9.3a2.6 2.6 0 0 1 5 .9c0 1.8-2.5 2.3-2.5 3.9 M12 17.3v.05",
        foldAll: "M7 8l5 5 5-5 M7 14l5 5 5-5",
        mention: "M16 12a4 4 0 1 1-8 0a4 4 0 1 1 8 0 M16 12v1.5a2.5 2.5 0 0 0 5 0V12a9 9 0 1 0-3.5 7.1"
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
