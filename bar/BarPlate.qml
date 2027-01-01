import QtQuick
import qs.Commons

// Keep Horizon flat. Its single hairline leaves the dot pattern and the
// selected workspace as the only accents on the strip.
Item {
    id: plate
    required property int mode
    required property var colors
    property bool center: false
    property real fillAlpha: 1
    readonly property bool stepped: center && mode === 2
    readonly property int rounding: mode === 1 ? Math.floor(height / 2)
                                  : mode === 2 ? Math.min(Style.cornerRadius, Style.spacing.xs) : 0
    readonly property color fill: stepped && fillAlpha === 1 ? colors.selection : colors.plate
    readonly property color paint: Util.alpha(fill, fillAlpha)
    // The layout reserves 24px per side for the steps and their inner gap.
    readonly property int step: Math.min(Style.spacing.sm, 5)
    Accessible.ignored: true

    Rectangle {
        visible: !plate.stepped
        anchors.fill: parent
        color: plate.paint
        radius: plate.rounding
        border.width: plate.mode === 0 ? 0 : 1
        border.color: Util.alpha(plate.colors.lit, 0.18)
    }
    Repeater {
        model: plate.stepped ? 5 : 0
        delegate: Rectangle {
            required property int index
            color: plate.paint
            x: index * plate.step
            y: Math.floor(index * plate.height / 5)
            height: Math.floor((index + 1) * plate.height / 5) - y
            width: Math.max(0, plate.width - x * 2)
        }
    }
    Rectangle {
        visible: plate.mode === 0 || plate.stepped
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        width: Math.max(0, plate.width - (plate.stepped ? 8 * plate.step : 0))
        height: plate.stepped ? Style.spacing.xxs : 1
        color: plate.colors.lit
        opacity: plate.stepped ? 0.7 : 0.15
    }
}
