import QtQuick

// A checkbox square for display only (whatever holds it handles the clicks).
// state: 0 empty, 1 some (dash), 2 ticked.
Rectangle {
    id: m
    property int state: 0
    property bool hovered: false

    implicitWidth: 18
    implicitHeight: 18
    radius: 5
    color: state > 0 ? (hovered ? Theme.accentHover : Theme.accent) : Theme.inputBg
    border.width: state > 0 ? 0 : 1
    border.color: hovered ? Theme.borderStrong : Theme.border

    Text {
        anchors.centerIn: parent
        visible: m.state === 2
        text: Theme.icons.check
        font.family: Theme.iconFont
        font.pixelSize: 11
        color: "white"
    }
    Rectangle {
        anchors.centerIn: parent
        visible: m.state === 1
        width: 8
        height: 2
        radius: 1
        color: "white"
    }
}
