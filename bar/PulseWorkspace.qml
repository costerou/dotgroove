import QtQuick
import qs.Commons as Commons
import qs.Ui

WidgetButton {
    id: key
    required property var pulse
    required property int number
    required property bool selected
    required property bool occupied
    readonly property bool round: pulse.mode === 1
    readonly property color normal: occupied ? pulse.colors.fg : pulse.colors.soft
    fixedWidth: vertical ? barSize : pulse.labelSize + 17
    fixedHeight: vertical ? 26 : barSize
    text: (pulse.mode === 2 && !vertical && number < 10 ? Commons.I18n.formatNumber(0) : "")
        + Commons.I18n.formatNumber(number)
    fontSize: vertical ? 13 : pulse.labelSize
    foreground: selected ? (round ? pulse.colors.bg : pulse.colors.lit) : normal
    Rectangle {
        anchors.centerIn: parent
        z: -1
        width: parent.width - 2
        height: Math.min(parent.height - 4, key.pulse.labelSize + 11)
        radius: key.round ? height / 2 : 0
        color: key.selected && key.round ? key.pulse.colors.lit
             : key.selected || key.tooltipHovered ? key.pulse.colors.selection : "transparent"
        Rectangle {
            visible: key.selected && !key.round
            anchors.bottom: parent.bottom
            width: parent.width
            height: 2
            color: key.pulse.colors.lit
        }
        Rectangle {
            visible: key.occupied && !key.selected
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            width: 4
            height: 2
            color: key.pulse.colors.lit
        }
    }
}
