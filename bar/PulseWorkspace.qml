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
    readonly property color highlight: pulse.colors.active
    readonly property color normal: occupied || selected ? pulse.ink : pulse.colors.soft
    fixedWidth: vertical ? barSize : pulse.labelSize + Commons.Style.space(17)
    fixedHeight: vertical ? Commons.Style.bar.iconSlot : barSize
    text: (pulse.mode === 2 && !vertical && number < 10 ? Commons.I18n.formatNumber(0) : "")
        + Commons.I18n.formatNumber(number)
    fontSize: vertical ? Commons.Style.font.subtitle : pulse.labelSize
    foreground: normal
    Rectangle {
        anchors.centerIn: parent
        z: -1
        width: Math.max(0, parent.width - Commons.Style.spacing.xxs)
        height: Math.max(0, Math.min(parent.height - Commons.Style.spacing.sm, key.fontSize + Commons.Style.space(11)))
        radius: key.round ? height / 2 : 0
        color: key.selected ? Commons.Util.alpha(key.highlight, key.round ? 0.22 : 0.10)
             : key.tooltipHovered ? Commons.Style.hoverFillFor(key.normal, key.pulse.colors.accent, key.highlight)
             : "transparent"
        border.width: key.round && key.selected ? 1 : 0
        border.color: key.highlight
        Rectangle {
            visible: key.selected && !key.round
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.max(0, parent.width - Commons.Style.spacing.lg)
            height: key.pulse.mode === 0 ? 1 : Commons.Style.spacing.xxs
            color: key.highlight
        }
        Rectangle {
            visible: key.occupied && !key.selected
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            width: Commons.Style.spacing.sm
            height: 1
            color: key.normal
            opacity: 0.55
        }
    }
}
