pragma Singleton
import QtQuick
import Muistio

// Tokyo Night palette + Material 3 Expressive shape scale
QtObject {
    // Colours come from ColorScheme: Tokyo Night, or turned towards the wallpaper
    // (the same engine as Kansio and Kuva, so the apps always match).
    readonly property var c: ColorScheme.colors
    readonly property color bg0: c.bgDark
    readonly property color bg: c.bg
    readonly property color surface: c.surface
    readonly property color surfaceHi: c.surfaceHigh
    readonly property color surfaceHi2: c.surfaceHighest
    readonly property color outline: c.outline
    readonly property color outlineDim: c.outlineDim
    readonly property color selection: Qt.darker(c.primaryContainer, 1.18)
    readonly property color selectionStrong: c.primaryContainer

    readonly property color fg: c.text
    readonly property color fgDim: c.textDim
    readonly property color textMuted: c.textMuted
    readonly property color muted: c.textFaint
    readonly property color onAccent: c.primaryText

    readonly property color blue: c.blue
    readonly property color cyan: c.cyan
    readonly property color purple: c.purple
    readonly property color green: c.green
    readonly property color orange: c.orange
    readonly property color yellow: c.yellow
    readonly property color red: c.red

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
