import QtQuick
import qs.Commons
import "PulseLayout.js" as PulseLayout

// Native drag keys, tray contents and panel navigation share one layout
// across outputs. Use the union of the overflow on the live bar surfaces.
Timer {
    id: density
    required property var host
    required property var windows
    required property var layout
    required property int mode
    property var collapsed: []
    interval: 80
    onLayoutChanged: restart()
    onWindowsChanged: restart()
    onModeChanged: restart()
    Component.onCompleted: restart()

    function measure(win) {
        const widths = new Map()
        let tray = false
        for (const slot of host.moduleSlots) {
            if (!slot || slot.window !== win) continue
            const index = host.layoutWidgets.sections[slot.region].indexOf(slot.widgetKey)
            const item = host.layoutConfig[slot.region][index]
            if (!item) continue
            if (slot.hostsTraySection && slot.region === "right" && item.id === "omarchy.tray") {
                tray = true
                // The chevron appears even for an initially empty tray.
                widths.set(item, Math.max(Style.bar.iconSlot, slot.widgetWidth - (slot.activeItem.revealExtent || 0)))
            } else {
                widths.set(item, slot.widgetWidth)
            }
        }
        return tray ? PulseLayout.overflow(layout, widths, win.width, mode) : []
    }

    onTriggered: {
        if (host.barDragSource || host.barRemoval || host.trayDrawerOut()) return
        const next = []
        if (!host.vertical) {
            for (const win of windows) {
                if (!win || !win.width || win.centerBesideRight) continue
                for (const id of measure(win))
                    if (!next.includes(id)) next.push(id)
            }
        }
        if (next.join() !== collapsed.join()) collapsed = next
    }
}
