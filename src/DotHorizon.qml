import QtQuick
import "DotPattern.js" as Pattern

// One field spans the complete strip, including the clear gaps between groups.
Canvas {
    id: edge
    objectName: "dotHorizon"
    required property int mode
    required property var colors
    required property var levels
    required property int pattern
    readonly property color ink: colors.lit
    readonly property color highlight: colors.sun || colors.bright
    anchors.left: parent.left
    anchors.right: parent.right
    anchors.bottom: parent.bottom
    anchors.bottomMargin: mode === 0 ? 1 : 0
    height: 14
    opacity: mode === 0 ? 0.80 : 0.74
    Accessible.ignored: true
    onWidthChanged: requestPaint()
    onInkChanged: requestPaint()
    onHighlightChanged: requestPaint()
    onPatternChanged: requestPaint()
    onLevelsChanged: requestPaint()
    onVisibleChanged: if (visible) requestPaint()
    onPaint: Pattern.draw(getContext("2d"), width, height, ink, highlight, levels, pattern)
}
