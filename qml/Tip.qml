import QtQuick
import QtQuick.Controls

ToolTip {
    id: tip
    delay: 600
    padding: 8
    leftPadding: 12
    rightPadding: 12
    contentItem: Text {
        text: tip.text
        color: Theme.bg
        font.pixelSize: 12
        font.weight: Font.Medium
    }
    background: Rectangle {
        color: Theme.fg
        radius: Theme.radiusS
    }
}
