import QtQuick
import qs.Commons

// Stock widgets, tray entries and plugin BarIconButtons all read the same
// optical metric. Keep these overrides in memory for this bar's lifetime.
Item {
    id: icons
    required property int size
    required property bool horizontal
    readonly property real unit: Style.barScaleWithFont ? Style.fontScale : 1
    property var original: null
    property var applied: null
    property bool ready: false

    function apply() {
        if (!ready) return
        if (Style.barOverrides !== applied) original = Style.barOverrides
        if (!horizontal) {
            restore()
            return
        }
        // barToken scales these metrics again. Convert our logical pixels to
        // theme units first so font and monitor scaling are each applied once.
        applied = Object.assign({}, original, {
            "icon-size": size / unit,
            "icon-canvas": (size + 4) / unit,
            "icon-slot": (size + 14) / unit,
            "status-slot": (size + 14) / unit,
            "icon-font": size / unit
        })
        Style.barOverrides = applied
    }
    function restore() {
        if (applied && Style.barOverrides === applied) Style.barOverrides = original
        applied = null
    }
    Connections {
        target: Style
        function onBarOverridesChanged() {
            // An Omarchy theme reload can replace every token while mounted.
            if (icons.ready && Style.barOverrides !== icons.applied) icons.apply()
        }
    }
    onSizeChanged: apply()
    onUnitChanged: apply()
    onHorizontalChanged: apply()
    Component.onCompleted: { ready = true; apply() }
    Component.onDestruction: { ready = false; restore() }
}
