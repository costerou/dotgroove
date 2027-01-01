import QtQuick
import qs.Commons
import "PulseLayout.js" as PulseLayout

// A plate is purely visual. Native slots sitting above it remain responsible
// for hit testing, drag/drop, keyboard navigation and popout positioning.
BarPlate {
    id: band
    required property var pulse
    required property var host
    required property real extent
    readonly property int padding: PulseLayout.platePadding(mode, center)
    mode: pulse.mode
    colors: pulse.colors
    // Horizon has a single background, but still uses the unpadded group
    // bounds for the visualizer. Empty groups reserve no space in any mode.
    visible: !host.vertical && mode !== 0 && extent > 0
    fillAlpha: host.transparent ? 0.55 : host.glassy ? 0.84 : 1
    width: extent > 0 ? extent + 2 * padding : 0
    height: Math.max(0, parent.height - (stepped ? Style.spacing.xs : 2 * Style.spacing.sm))
    y: stepped ? 0 : Style.spacing.sm
}
