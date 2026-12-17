pragma Singleton
import QtQuick

// Tokyo Night palette + Material 3 Expressive shape scale
QtObject {
    readonly property color bg0: "#16161e"
    readonly property color bg: "#1a1b26"
    readonly property color surface: "#1f2335"
    readonly property color surfaceHi: "#24283b"
    readonly property color surfaceHi2: "#292e42"
    readonly property color outline: "#3b4261"
    readonly property color selection: "#283457"
    readonly property color selectionStrong: "#33467c"

    readonly property color fg: "#c0caf5"
    readonly property color fgDim: "#a9b1d6"
    readonly property color muted: "#565f89"
    readonly property color onAccent: "#1a1b26"

    readonly property color blue: "#7aa2f7"
    readonly property color cyan: "#7dcfff"
    readonly property color purple: "#bb9af7"
    readonly property color green: "#9ece6a"
    readonly property color orange: "#ff9e64"
    readonly property color yellow: "#e0af68"
    readonly property color red: "#f7768e"

    // shape scale
    readonly property real radiusS: 8
    readonly property real radiusM: 12
    readonly property real radiusL: 16
    readonly property real radiusXL: 28
    readonly property real radiusPressed: 10

    // motion
    readonly property int fast: 140
    readonly property int medium: 260
    readonly property int springType: Easing.OutBack
}
