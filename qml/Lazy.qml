import QtQuick

// Something made the first time it's needed, like a dialog: get() returns it
QtObject {
    id: lazy
    default property Component what
    property Item host              // where it's shown
    property var made: null
    function get() {
        if (!made) made = what.createObject(host)
        return made
    }
}
