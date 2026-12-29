import QtQuick

// Blend from the desktop's actual base color and tint only the raised edges.
Item {
    id: plate
    required property int mode
    required property var colors
    property bool center: false
    property real fillAlpha: 1
    property int corner: 3
    readonly property bool stepped: center && mode === 2
    readonly property int rounding: mode === 1 ? Math.floor(height / 2) : (mode === 2 ? corner : 0)
    readonly property color fill: stepped ? colors.selection : colors.bg
    readonly property color paint: Qt.rgba(fill.r, fill.g, fill.b, fillAlpha)
    readonly property int inset: stepped ? 16 : (mode === 0 ? 0 : rounding)
    readonly property color rim: colors.lit
    readonly property color wash: Qt.tint(paint, Qt.rgba(rim.r, rim.g, rim.b, mode === 0 ? 0.018 : 0.048))
    Accessible.ignored: true

    Rectangle {
        visible: !plate.stepped
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: plate.wash }
            GradientStop { position: 0.6; color: plate.paint }
            GradientStop { position: 1; color: plate.paint }
        }
        radius: plate.rounding
        border.width: plate.mode === 0 ? 0 : 1
        border.color: Qt.tint(plate.colors.line, Qt.rgba(plate.rim.r, plate.rim.g, plate.rim.b, 0.13))
    }
    Repeater {
        model: plate.stepped ? 5 : 0
        delegate: Rectangle {
            required property int index
            color: plate.paint
            x: index * 4
            y: Math.floor(index * plate.height / 5)
            height: Math.floor((index + 1) * plate.height / 5) - y
            width: Math.max(0, plate.width - x * 2)
        }
    }
    Rectangle {
        visible: plate.mode === 0 || plate.stepped
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        width: Math.max(0, plate.width - 2 * plate.inset)
        height: plate.stepped ? 2 : 1
        color: plate.stepped ? plate.colors.lit : plate.colors.accent
        opacity: plate.stepped ? 0.85 : 0.32
    }
}
