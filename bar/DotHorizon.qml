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
    // Per-screen horizontal bounds in canvas coordinates. Chooser previews
    // have no widgets and keep the full pattern.
    property var occupied: []
    readonly property color ink: colors.lit
    readonly property color highlight: colors.sun || colors.bright
    anchors.left: parent.left
    anchors.right: parent.right
    anchors.bottom: parent.bottom
    anchors.bottomMargin: mode === 0 ? 1 : 0
    height: 26
    opacity: mode === 0 ? 0.80 : 0.74
    Accessible.ignored: true

    // The host suspends each covered screen independently of the shared
    // spectrum process. Rebuild once on resume, even after context loss.
    property bool suspended: false
    readonly property bool active: available && visible && !suspended
    property var paintCache: null

    function invalidate() {
        paintCache = null
        if (active) requestPaint()
    }
    onActiveChanged: invalidate()
    onWidthChanged: invalidate()
    onHeightChanged: invalidate()
    onInkChanged: invalidate()
    onHighlightChanged: invalidate()
    onPatternChanged: invalidate()
    onOccupiedChanged: invalidate()
    onLevelsChanged: if (active) requestPaint()
    onPaint: {
        if (!active) return
        paintCache = Pattern.draw(getContext("2d"), width, height, ink, highlight, levels, pattern, paintCache, occupied)
    }
}
