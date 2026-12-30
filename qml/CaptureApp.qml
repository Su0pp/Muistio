import QtQuick
import Muistio

// Quick capture when Muistio isn't running: only the small window
CaptureWindow {
    id: capture
    visible: true
    onFinished: Qt.quit()
    Binding { target: ColorScheme; property: "screenName"; value: capture.screen ? capture.screen.name : "" }
    Binding { target: ColorScheme; property: "mode"; value: Prefs.colors }
    Component.onCompleted: { ColorScheme.refresh(); start() }
}
