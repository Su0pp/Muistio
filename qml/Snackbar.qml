import QtQuick

Rectangle {
    id: bar
    property alias text: label.text

    function show(message) {
        label.text = message
        hideTimer.restart()
        state = "shown"
    }

    anchors.horizontalCenter: parent.horizontalCenter
    width: Math.min(label.implicitWidth + 40, parent.width - 48)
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
        anchors.centerIn: parent
        width: Math.min(implicitWidth, bar.width - 40)
        elide: Text.ElideRight
        color: Theme.bg
        font.pixelSize: 14
        font.weight: Font.Medium
    }

    Timer { id: hideTimer; interval: 3500; onTriggered: bar.state = "" }
    MouseArea { anchors.fill: parent; onClicked: bar.state = "" }
}
