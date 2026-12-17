import QtQuick

Rectangle {
    id: bar
    property alias text: label.text
    property string actionText: ""
    property var onAction: null

    // show(message) or show(message, "Undo", () => ...)
    function show(message, action, callback) {
        label.text = message
        actionText = action || ""
        onAction = callback || null
        hideTimer.interval = actionText !== "" ? 8000 : 3500
        hideTimer.restart()
        state = "shown"
    }

    anchors.horizontalCenter: parent.horizontalCenter
    width: Math.min(label.implicitWidth + 40 + (actionText !== "" ? actionLabel.implicitWidth + 24 : 0), parent.width - 48)
    height: 48
    radius: Theme.radiusL
    color: Theme.fg
    y: parent.height
    opacity: 0
    z: 100

    states: State {
        name: "shown"
        PropertyChanges { target: bar; y: bar.parent.height - bar.height - 24; opacity: 1 }
    }
    transitions: Transition {
        NumberAnimation { properties: "y,opacity"; duration: 320; easing.type: Easing.OutBack }
    }

    Text {
        id: label
        x: 20
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(implicitWidth, bar.width - 40 - (bar.actionText !== "" ? actionLabel.implicitWidth + 24 : 0))
        elide: Text.ElideRight
        color: Theme.bg
        font.pixelSize: 14
        font.weight: Font.Medium
    }

    Timer { id: hideTimer; interval: 3500; onTriggered: bar.state = "" }
    MouseArea { anchors.fill: parent; onClicked: bar.state = "" }

    Text {
        id: actionLabel
        visible: bar.actionText !== ""
        anchors.right: parent.right
        anchors.rightMargin: 20
        anchors.verticalCenter: parent.verticalCenter
        text: bar.actionText
        color: Qt.darker(Theme.blue, 1.8)
        font.pixelSize: 14
        font.weight: Font.Bold
        MouseArea {
            anchors.fill: parent
            anchors.margins: -10
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                bar.state = ""
                if (bar.onAction) bar.onAction()
            }
        }
    }
}
