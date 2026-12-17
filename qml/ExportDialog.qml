import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Muistio

// Export the current note as PDF or HTML
Popup {
    id: dlg
    property string path
    property string format: NoteStore.setting("exportFormat", "pdf")
    property bool light: NoteStore.setting("exportLight", false)
    property string pageSize: NoteStore.setting("exportPageSize", "a4")
    property bool includeTitle: NoteStore.setting("exportTitle", true)
    readonly property string noteName: path.substring(path.lastIndexOf("/") + 1).replace(/\.md$/i, "")

    signal exported(string file)
    signal failed(string message)

    onFormatChanged: NoteStore.setSetting("exportFormat", format)
    onLightChanged: NoteStore.setSetting("exportLight", light)
    onPageSizeChanged: NoteStore.setSetting("exportPageSize", pageSize)
    onIncludeTitleChanged: NoteStore.setSetting("exportTitle", includeTitle)

    function openFor(p) { path = p; open() }

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(500, parent.width - 48)
    modal: true
    focus: true
    padding: 24
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    Overlay.modal: Rectangle { color: "#80000000" }
    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 140 }
            NumberAnimation { property: "scale"; from: 0.94; to: 1; duration: 280; easing.type: Easing.OutBack }
        }
    }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }
    background: Rectangle { color: Theme.surfaceHi; radius: Theme.radiusXL; border.color: Theme.outline; border.width: 1 }

    component Option: RowLayout {
        property string label
        property string hint
        default property alias control: slot.data
        Layout.fillWidth: true
        spacing: 16
        Column {
            Layout.fillWidth: true
            spacing: 2
            Text { text: parent.parent.label; color: Theme.fg; font.pixelSize: 14; font.weight: Font.Medium }
            Text { visible: text !== ""; width: parent.width; text: parent.parent.hint; color: Theme.textMuted; font.pixelSize: 12; wrapMode: Text.Wrap }
        }
        Item { id: slot; implicitWidth: childrenRect.width; implicitHeight: childrenRect.height }
    }

    contentItem: ColumnLayout {
        spacing: 18
        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            Icon { name: "export"; size: 22; color: Theme.blue }
            Column {
                Layout.fillWidth: true
                Text { text: qsTr("Export"); color: Theme.fg; font.pixelSize: 20; font.weight: Font.DemiBold }
                Text { width: parent.width; text: dlg.noteName; color: Theme.muted; font.pixelSize: 13; elide: Text.ElideRight }
            }
        }
        Option {
            label: qsTr("Format")
            hint: dlg.format === "pdf" ? qsTr("Pages, ready to print or share") : qsTr("One file with its pictures inside")
            Segmented {
                options: [ { value: "pdf", label: "PDF" }, { value: "html", label: "HTML" } ]
                value: dlg.format
                onPicked: (v) => dlg.format = v
            }
        }
        Option {
            label: qsTr("Colours")
            hint: dlg.light ? qsTr("Dark text on white, best for printing") : qsTr("As Muistio looks now")
            Segmented {
                options: [ { value: false, label: qsTr("Muistio") }, { value: true, label: qsTr("Light") } ]
                value: dlg.light
                onPicked: (v) => dlg.light = v
            }
        }
        Option {
            visible: dlg.format === "pdf"
            label: qsTr("Page size")
            Segmented {
                options: [ { value: "a4", label: "A4" }, { value: "letter", label: "Letter" } ]
                value: dlg.pageSize
                onPicked: (v) => dlg.pageSize = v
            }
        }
        Option {
            label: qsTr("Title at the top")
            hint: qsTr("The note's name as a heading")
            MSwitch { checked: dlg.includeTitle; onToggled: dlg.includeTitle = !dlg.includeTitle }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 4
            spacing: 8
            Item { Layout.fillWidth: true }
            FilledButton { text: qsTr("Cancel"); tonal: true; onClicked: dlg.close() }
            FilledButton {
                text: qsTr("Export…")
                icon: "export"
                onClicked: {
                    saveDialog.selectedFile = "file://" + Exporter.suggestedPath(dlg.path, dlg.format)
                    saveDialog.currentFolder = saveDialog.selectedFile.toString().substring(0, saveDialog.selectedFile.toString().lastIndexOf("/"))
                    saveDialog.open()
                }
            }
        }
    }

    FileDialog {
        id: saveDialog
        title: qsTr("Export “%1”").arg(dlg.noteName)
        fileMode: FileDialog.SaveFile
        nameFilters: dlg.format === "pdf" ? [qsTr("PDF files (*.pdf)")] : [qsTr("Web pages (*.html *.htm)")]
        defaultSuffix: dlg.format
        onAccepted: {
            let file = Exporter.urlToPath(selectedFile)
            if (!/\.(pdf|html?)$/i.test(file)) file += "." + dlg.format
            const err = Exporter.exportNote(dlg.path, file, {
                format: dlg.format, light: dlg.light, pageSize: dlg.pageSize,
                includeTitle: dlg.includeTitle, fontSize: Prefs.fontSize
            })
            dlg.close()
            if (err === "") dlg.exported(file); else dlg.failed(err)
        }
    }
}
