import QtQuick
import QtQuick.Controls

Popup {
    id: dlg
    property string title
    property string message
    property string confirmText: qsTr("Confirm")
    property string confirmIcon: ""
    property bool danger: false
    signal confirmed()

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(420, parent.width - 48)
    modal: true
    focus: true
    padding: 24
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Overlay.modal: Rectangle { color: "#99000000" }

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 160 }
            NumberAnimation { property: "scale"; from: 0.9; to: 1; duration: 300; easing.type: Easing.OutBack }
        }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 120 }
    }

    background: Rectangle {
        color: Theme.surfaceHi
        radius: Theme.radiusXL
    }

    contentItem: Column {
        spacing: 16
        Text {
            width: dlg.availableWidth
            text: dlg.title
            color: Theme.fg
            font.pixelSize: 22
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
        }
        Text {
            width: dlg.availableWidth
            text: dlg.message
            color: Theme.fgDim
            font.pixelSize: 14
            wrapMode: Text.Wrap
            lineHeight: 1.25
        }
        Item { width: 1; height: 4 }
        Row {
            anchors.right: parent.right
            spacing: 8
            FilledButton { text: qsTr("Cancel"); tonal: true; onClicked: dlg.close() }
            FilledButton {
                text: dlg.confirmText
                icon: dlg.confirmIcon
                danger: dlg.danger
                onClicked: { dlg.close(); dlg.confirmed() }
            }
        }
    }

}
