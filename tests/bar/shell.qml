import QtQuick
import QtTest
import Quickshell
import Quickshell.Io
import qs.Ui
import "services"
import "plugin" as Monitor

// Load only the generated full bar and a stand-in for unrelated status
// widgets. TestEvent delivers real Qt mouse events inside this process.
ShellRoot {
    id: host
    TestEvent { id: mouse }
    TestResult { id: capture }
    readonly property string spacesId: "tornikegomareli.spaces"
    property string savedConfig
    property var widths: ({"test.begin": 0, "test.end": 0})
    readonly property var logo: panel.moduleWidgets("omarchy.menu")[0]
    readonly property var strip: logo && logo.QsWindow.window ? logo.QsWindow.window.contentItem : null
    BarWidgetRegistry { id: registry }
    Component {
        id: status
        BarWidget {
            objectName: "testRegistryWidget"
            readonly property int extent: host.widths[moduleName] ?? 32
            // A hidden widget still has an intrinsic width. It shouldn't
            // reserve any space in the rendered bar.
            visible: extent > 0
            implicitWidth: extent || 71
            implicitHeight: barSize
        }
    }
    Monitor.Bar {
        id: panel
        barWidgetRegistry: registry
    }
    function configure(withSpaces) {
        const config = { position: "top", background: "opaque", layout: {
            left: [{id: "omarchy.menu"}, {id: "omarchy.workspaces"}],
            center: [{id: "omarchy.clock"}], right: [{id: "test.status", settings: {size: 32}}]
        }}
        if (withSpaces) {
            config.layout.center.push({id: spacesId, settings: {iconStyle: "theme"}})
            config.layout.centerBegin = [{id: "test.begin"}]
            config.layout.centerEnd = [{id: "test.end"}]
        }
        savedConfig = JSON.stringify(config)
        panel.barConfig = config
    }
    Component.onCompleted: {
        for (const id of ["omarchy.menu", "omarchy.workspaces", "omarchy.clock", "test.status", "test.begin", "test.end"])
            registry.register(id, status, {firstParty: true})
        configure(false)
    }

    IpcHandler {
        target: "test"
        function spaces(enabled: bool): void {
            if (enabled) {
                host.configure(true)
                registry.register(host.spacesId, status, {})
            } else {
                // Leave the saved entry in the center, as on a plugin unload.
                registry.unregister(host.spacesId)
            }
        }
        function appearance(): string {
            const style = panel.monitorStyle
            if (!style.values || !panel.drawn() || !host.strip) return "loading"
            if (panel.barSize !== style.textSize + 29 || host.strip.height !== panel.barSize
                    || style.labelSize !== style.textSize - 1 || style.iconSize !== style.labelSize)
                return "unexpected bar or content size"
            if (JSON.stringify(panel.barConfig) !== host.savedConfig) return "mutated input config"
            const geometry = panel.debugBarGeometry()
            const spaces = registry.has(host.spacesId)
            const chosen = spaces ? host.spacesId : "omarchy.workspaces"
            const hidden = spaces ? "omarchy.workspaces" : host.spacesId
            // Omarchy keeps a zero-size, invisible placeholder for a
            // configured plugin that isn't available in the registry.
            if (geometry.some(s => s.id === hidden && (s.visible || s.itemVisible || s.width || s.height))
                    || panel.moduleWidgets(hidden).some(w => w.visible || w.objectName === "testRegistryWidget"))
                return "unexpected " + hidden
            const regions = ["left", "left", "center", "right"]
            for (const [i, id] of ["omarchy.menu", chosen, "omarchy.clock", "test.status"].entries()) {
                const slot = geometry.find(s => s.id === id)
                if (!slot || !slot.visible || !slot.itemVisible || slot.width <= 0 || slot.height <= 0)
                    return "missing " + id
                if (slot.section !== regions[i] || geometry.filter(s => s.id === id).length !== 1)
                    return "misplaced or duplicated " + id
                if (id === "omarchy.clock" && Math.abs(slot.x + slot.width / 2 - host.strip.width / 2) > .5)
                    return "clock off center"
            }
            const logo = geometry.find(s => s.id === "omarchy.menu")
            if (Math.abs(geometry.find(s => s.id === chosen).x - logo.x - logo.width) > 1)
                return "gap or overlap beside logo"
            const widgets = panel.layoutWidgets
            const entry = section => widgets.entries[widgets.sections[section].slice(-1)[0]]
            if (entry("right").settings?.size !== 32 || (spaces && entry("left").settings?.iconStyle !== "theme"))
                return "lost widget settings"
            // Horizon fills the strip. Orbit leaves a gap above the clock,
            // while Vector's stepped clock reaches the edge of the screen.
            const image = capture.grabImage(host.strip)
            const gapFilled = image.pixel(350, 12).a > 0.9
            const clockTouchesTop = image.pixel(image.width / 2, 1).a > 0.9
            const light = image.pixel(logo.x + 1, Math.floor(image.height / 2)).r > 0.5
            if (gapFilled !== (style.mode === 0) || clockTouchesTop !== (style.mode !== 1)
                    || light !== style.colors.light) return "waiting for layout and palette"
            return [style.mode, style.colors.bg, style.textSize, chosen].join(" ")
        }
        function resizeWidgets(begin: int, end: int, left: int, right: int): bool {
            host.widths = {"test.begin": begin, "test.end": end, "test.status": right,
                           "tornikegomareli.spaces": left}
            return true
        }
        function centerGroup(): string {
            const screenWidth = host.logo.QsWindow.window.screen.width
            if (host.strip.width !== screenWidth) return "bar does not span the display"
            const geometry = panel.debugBarGeometry()
            const group = []
            for (const [id, section] of [["test.begin", "centerBegin"], ["omarchy.clock", "center"],
                                          ["test.end", "centerEnd"], [host.spacesId, "left"], ["test.status", "right"]]) {
                const slots = geometry.filter(s => s.id === id)
                const s = slots[0]
                if (slots.length !== 1 || s.section !== section) return "missing or misplaced " + id
                if (id !== "omarchy.clock" && s.width !== host.widths[id])
                    return id + " width " + s.width + ", expected " + host.widths[id]
                if (s.width === 0 && id !== "omarchy.clock" && !s.visible && !s.itemVisible) continue
                if (!s.visible || !s.itemVisible || !s.width) return "not visible " + id
                if (section.startsWith("center")) group.push(s)
            }
            const left = group[0].x
            const last = group[group.length - 1]
            const right = last.x + last.width
            const width = group.reduce((sum, s) => sum + s.width, 0)
            const bounds = group.map(s => s.id + " [" + s.x + "," + (s.x + s.width) + ")").join(" ")
            // One spare pixel can go into an internal seam. A lone odd
            // clock on an even screen must round to the nearest pixel.
            const slack = group.length === 1 ? 1 : 0
            if (Math.abs(left + right - screenWidth) > slack)
                return "midpoint " + (left + right) / 2 + ", expected " + screenWidth / 2 + ": " + bounds
            if (right - left - width > 1 || group.some((s, i) => i && s.x < group[i - 1].x + group[i - 1].width))
                return "gap or overlap: " + bounds
            // The real Spaces widget receives a per-screen right edge.
            // Allow for both plates and a gutter, including Vector's fins.
            const api = panel.moduleWidgets(host.spacesId)[0]?.bar
            const limit = api?.spaceBeforeCenter(host.logo.QsWindow.window)
            const gutter = [8, 32, 44][panel.monitorStyle.mode]
            if (limit !== left - gutter)
                return "Spaces limit " + limit + ", expected " + (left - gutter)
            return "centered"
        }
        function cpu(): int {
            function sample(item) {
                if (item.objectName === "pixelCpuActivity") return item.visible ? item.loadPercent : -1
                for (const child of item.children) {
                    const value = sample(child)
                    if (value >= 0) return value
                }
                return -1
            }
            return sample(host.strip)
        }
        function pattern(): int { return panel.monitorStyle.values.pattern }
        // Simulated levels avoid any connection to a real audio source.
        function play(active: bool): void {
            panel.monitorStyle.bands = active ? Array.from({length: 16}, (_, i) => i % 2 ? 1 : .55) : []
        }
        function dots(): string {
            const image = capture.grabImage(host.strip)
            // Hash the opacity of every rendered pixel in the transparent
            // space between Vector's groups, on both sides of the clock.
            function signature(start) {
                let hash = 0
                for (let x = start; x < start + 160; ++x)
                    for (let y = image.height - 14; y < image.height; ++y)
                        hash = ((hash * 31) + Math.round(image.pixel(x, y).a * 255)) | 0
                return hash
            }
            return signature(310) + " " + signature(image.width - 470)
        }
        function click(which: string): bool {
            const item = host.logo
            const buttons = {left: Qt.LeftButton, middle: Qt.MiddleButton, right: Qt.RightButton}
            return mouse.mouseClick(item, item.width / 2, item.height / 2, buttons[which], Qt.NoModifier, 10)
        }
    }
}
