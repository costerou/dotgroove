import QtQuick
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
    visible: !host.vertical && extent > 0
    fillAlpha: host.transparent ? 0.55 : host.glassy ? 0.84 : 1
    width: extent + 2 * padding
    height: parent.height - (stepped ? 3 : 8)
    y: stepped ? 0 : 4
}
