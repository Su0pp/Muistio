import QtQuick
import QtQuick.Controls

// Menu action with an icon key and an optional destructive tint
Action {
    property string iconName
    property bool danger: false
    property bool hidden: false
    property string iconColor        // a colour's name in Theme
}
