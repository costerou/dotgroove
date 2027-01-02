import QtQuick
import QtTest
import Quickshell
import Quickshell.Io
import qs.Ui
import qs.Commons as Commons
import "services"
import "plugin" as Monitor
import "plugin/PulseLayout.js" as PulseLayout

// Load only the generated full bar and a stand-in for unrelated status
// widgets. TestEvent delivers real Qt mouse events inside this process.
ShellRoot {
    id: host
    TestEvent { id: mouse }
    TestResult { id: capture }
    readonly property string spacesId: "tornikegomareli.spaces"
    property string savedConfig
    property bool sessionLocked: false
    readonly property Component trayComponent: Qt.createComponent(Qt.resolvedUrl("widgets/Tray.qml"), Component.PreferSynchronous, host)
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
        shell: host
    }
    function mutateShellConfig(edit) {
        const copy = {bar: JSON.parse(savedConfig)}
        edit(copy)
        savedConfig = JSON.stringify(copy.bar)
        panel.barConfig = copy.bar
    }
    function configure(withSpaces) {
        const config = { position: "top", background: "opaque", layout: {
            left: [{id: "omarchy.menu"}, {id: "omarchy.workspaces"}],
            center: [{id: "omarchy.clock"}], right: [{id: "test.status", settings: {size: 32}}]
        }}
        if (withSpaces) {
            config.layout.center.push({id: spacesId, iconStyle: "theme", activeStyle: "accent", pillColors: "theme",
                                       holdSuperNumbers: true, persistentWorkspaces: 2})
            config.layout.centerBegin = [{id: "test.begin"}]
            config.layout.centerEnd = [{id: "test.end"}]
        }
        savedConfig = JSON.stringify(config)
        panel.barConfig = config
    }
    Component.onCompleted: {
        const menu = Qt.createComponent(Qt.resolvedUrl("NativeMenu.qml"), Component.PreferSynchronous, host)
        registry.register("omarchy.menu", menu, {firstParty: true})
        for (const id of ["omarchy.workspaces", "omarchy.clock", "test.status", "test.begin", "test.end"])
            registry.register(id, status, {firstParty: true})
        configure(false)
    }

    IpcHandler {
        target: "test"
        function standalone(): bool {
            const style = panel.monitorStyle
            return panel.drawn() && !!host.strip && !style.helperAvailable && !style.values
                && style.mode === 1 && style.metric === "off" && style.colors.fg === Commons.Color.bar.text
        }
        function spaces(enabled: bool): void {
            host.configure(enabled)
        }
        function exposed(lock: bool): bool {
            host.sessionLocked = lock
            return panel.barExposed && panel.monitorStyle.listening
        }
        function crowd(): string {
            if (host.trayComponent.status !== Component.Ready) return host.trayComponent.errorString()
            registry.register("omarchy.tray", host.trayComponent, {firstParty: true})
            registry.register("omarchy.monitor", status, {firstParty: true})
            host.widths = {"test.begin": 29, "test.end": 72, "test.status": 150, "omarchy.monitor": 240}
            host.mutateShellConfig(config => {
                config.bar.layout.right.unshift({id: "omarchy.tray"}, {id: "omarchy.monitor", saved: true})
            })
            return "ok"
        }
        function expand(open: bool): void {
            panel.moduleWidgets("omarchy.tray")[0].expanded = open
        }
        function density(mode: int): string {
            if (panel.monitorStyle.mode !== mode) return "loading mode"
            if (JSON.stringify(panel.barConfig) !== host.savedConfig) return "mutated settings"
            const slots = panel.moduleSlots.filter(slot => slot && slot.activeItem && slot.width > 0)
            const monitor = slots.find(slot => slot.moduleName === "omarchy.monitor")
            const tray = panel.moduleWidgets("omarchy.tray")[0]
            if (!monitor?.entry.saved || !tray) return "loading"
            const bounds = slot => slot.mapToItem(null, 0, 0, slot.width, slot.height)
            const group = slots.filter(slot => slot.region.startsWith("center")).map(bounds)
            const start = Math.min(...group.map(b => b.x))
            const end = Math.max(...group.map(b => b.x + b.width))
            if (Math.abs(start + end - host.strip.width) > 1) return "off center"
            for (const slot of slots) {
                const b = bounds(slot)
                if ((slot.region === "right" && b.x < end + 7)
                     || (slot.region === "left" && b.x + b.width > start - 7))
                    return "overlap " + slot.moduleName
            }
            // Use scene coordinates so a scaled, expanded drawer is covered
            // only as far as it actually reaches on this output.
            const right = slots.filter(s => s.region === "right").map(bounds)
            const edge = Math.min(...right.map(b => b.x))
            const zone = host.findItem(host.strip, "dotHorizon")?.paintCache?.occupied[2]
            if (!zone || Math.abs(zone.x + PulseLayout.platePadding(mode, false) - edge) > 1)
                return "stale drawer fade"
            if (monitor.region === "right") return "full"
            if (monitor.region !== "tray" || !tray.hasDrawer || tray.sectionExtent < 240) return "lost drawer"
            if (tray.revealProgress === 1 && tray.sectionShown?.width >= 240) {
                const b = bounds(monitor)
                const target = panel.moduleDropAtScene(Qt.point(b.x + b.width / 2, b.y + b.height / 2),
                                                      slots.find(s => s.moduleName === "test.status"))
                if (target?.slot !== monitor) return "bad drawer target"
                return "expanded"
            }
            return tray.revealProgress === 0 ? "compact" : "animating"
        }
        function handlers(): string {
            const widgets = panel.moduleWidgets(host.spacesId).filter(w => typeof w.setNumbersHeld === "function")
            const active = Commons.IpcRegistry.handlers.filter(h => h && h.target === host.spacesId && h.enabled)
            return [widgets.length, active.length, widgets.filter(w => w.superHeld).length].join(" ")
        }
        function withoutLogo(): bool {
            const shown = panel.debugBarGeometry().filter(s => s.itemVisible)
            const spaces = shown.filter(s => s.id === host.spacesId)
            return !shown.some(s => s.id === "omarchy.menu" || s.id === "omarchy.workspaces")
                && spaces.length === 1 && spaces[0].section === "left" && spaces[0].width > 0
                && panel.layoutConfig.left[0]?.id === host.spacesId
                && JSON.parse(host.savedConfig).layout.center[1]?.iconStyle === "theme"
        }
        function dragWidget(id: string, remove: bool): bool {
            const geometry = panel.debugBarGeometry()
            const from = geometry.find(s => s.id === id && s.itemVisible)
            const to = geometry.find(s => s.id === "test.status" && s.itemVisible)
            if (!from || !to) return false
            const y = host.strip.height / 2
            const x = to.x + 3
            const dropY = remove ? host.strip.height + panel.barDragRemoveDistance + 20 : y
            return mouse.mousePress(host.strip, from.x + 8, y, Qt.LeftButton, Qt.NoModifier, 10)
                && mouse.mouseMove(host.strip, x, dropY, 20, Qt.LeftButton, Qt.NoModifier)
                && mouse.mouseRelease(host.strip, x, dropY, Qt.LeftButton, Qt.NoModifier, 20)
        }
        function savedSpaces(): string {
            const saved = JSON.parse(host.savedConfig)
            if (saved.layout.right[0]?.id === host.spacesId && saved.omapulseSpacesPlaced
                    && saved.layout.right[0].iconStyle === "theme" && panel.layoutConfig.right[0]?.id === host.spacesId)
                return "right"
            if (!saved.omapulseSpacesPlaced && !Object.values(saved.layout).some(row => row.some(e => e.id === host.spacesId))
                    && panel.layoutConfig.left[1]?.id === "omarchy.workspaces")
                return "removed"
            return host.savedConfig
        }
        function moveSpaces(): bool {
            const sections = panel.layoutWidgets.sections
            panel.landBarDrag({key: sections.left[1], keys: JSON.stringify(sections),
                               from: {region: "left", index: 1, id: host.spacesId}, to: {region: "right", index: 0}})
            return panel.barConfig.layout.right[0]?.id === host.spacesId
                && panel.layoutConfig.right[0]?.id === host.spacesId
        }
        function removeSpaces(): bool {
            for (const widget of panel.moduleWidgets(host.spacesId)) widget.revision++
            const slot = panel.moduleSlots.find(s => s.moduleName === host.spacesId)
            panel.barRemoval = {key: slot.widgetKey, region: slot.region, id: host.spacesId}
            panel.commitBarRemoval()
            return panel.barConfig.layout.right.length === 1 && panel.barConfig.layout.center.length === 1
                && panel.layoutConfig.left[1]?.id === "omarchy.workspaces"
        }
        function appearance(): string {
            const style = panel.monitorStyle
            if (!style.values || !panel.drawn() || !host.strip) return "loading"
            if (panel.barSize !== style.textSize + 29 || host.strip.height !== panel.barSize
                    || style.labelSize !== style.textSize - 1 || style.iconSize !== style.labelSize)
                return "unexpected bar or content size"
            if (JSON.stringify(panel.barConfig) !== host.savedConfig) return "mutated input config"
            const geometry = panel.debugBarGeometry()
            const spaces = panel.barConfig.layout.center.some(entry => entry.id === host.spacesId)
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
            function countActivity(item) {
                if (item.objectName === "pixelCpuActivity") return 1
                return item.visibleChildren.reduce((n, child) => n + countActivity(child), 0)
            }
            if (countActivity(host.strip) !== (style.metric === "off" ? 0 : 1))
                return "unexpected activity count"
            const widgets = panel.layoutWidgets
            const entry = section => widgets.entries[widgets.sections[section].slice(-1)[0]]
            if (entry("right").settings?.size !== 32 || (spaces && entry("left").iconStyle !== "theme"))
                return "lost widget settings"
            if (spaces) {
                const widget = panel.moduleWidgets(host.spacesId)[0]
                if (!widget) return "waiting for Spaces"
                const accent = Commons.Color.accent
                if (!Qt.colorEqual(widget.activeFill(), accent) || !Qt.colorEqual(widget.iconAccent, accent))
                    return "Spaces fill " + widget.activeFill() + " and icon tint " + widget.iconAccent + ", expected " + accent
                if (!Qt.colorEqual(widget.activeText(), panel.background) || !Qt.colorEqual(widget.fg, panel.barForeground))
                    return "Spaces labels do not follow the bar"
                if (!Qt.colorEqual(widget.bar.urgent, Commons.Color.bar.active) || Qt.colorEqual(widget.bar.urgent, accent))
                    return "Spaces alert color must be distinct from the test accent"
            }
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
            // The real renderer has no Hyprland windows on headless Sway.
            // Vary its intrinsic size to exercise the layout at both parities.
            for (const widget of panel.moduleWidgets(host.spacesId))
                widget.implicitWidth = left
            host.widths = {"test.begin": begin, "test.end": end, "test.status": right, [host.spacesId]: left}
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
            const reserve = panel.monitorStyle.metric === "off" ? 0 : panel.monitorStyle.activityWidth
            if (limit !== left - gutter - reserve)
                return "Spaces limit " + limit + ", expected " + (left - gutter - reserve)
            // Check the painted layout after each resize, including when
            // either end of the clock row has just disappeared.
            const zones = host.findItem(host.strip, "dotHorizon")?.paintCache?.occupied
            if (zones?.length !== 3) return "waiting for dot geometry"
            const sidePadding = PulseLayout.platePadding(panel.monitorStyle.mode, false)
            const centerPadding = PulseLayout.platePadding(panel.monitorStyle.mode, true)
            const activity = host.findItem(host.strip, "pixelCpuActivity")
            const leftSlot = geometry.find(s => s.section === "left" && s.id !== "omarchy.menu")
            const rightSlot = geometry.find(s => s.section === "right")
            const afterSpaces = leftSlot.x + leftSlot.width
            if (activity.visible && activity.mapToItem(host.strip, 0, 0).x !== afterSpaces)
                return "activity not beside Spaces"
            if (zones[0].x + zones[0].width !== afterSpaces + (activity.visible ? activity.width : 0) + sidePadding
                    || zones[1].x !== left - centerPadding || zones[1].width !== right - left + 2 * centerPadding
                    || zones[2].x !== rightSlot.x - sidePadding)
                return "stale dot geometry " + JSON.stringify(zones)
            return "centered"
        }
        function scaledActivity(): bool {
            const item = host.findItem(host.strip, "pixelCpuActivity")
            const spaces = panel.moduleSlots.find(slot => slot.moduleName === host.spacesId)
            if (!item?.reading || !spaces?.visible) return false
            const bounds = item.mapToItem(host.strip, 0, 0, item.width, item.height)
            const edge = spaces.mapToItem(host.strip, spaces.width, 0).x
            return bounds.width > 0 && bounds.width < item.width && Math.abs(bounds.x - edge) < 1
        }
        function activity(): string {
            const item = host.findItem(host.strip, "pixelCpuActivity")
            if (!item) return "missing"
            return item.metric + " " + (item.reading ? item.value : "paused")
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
                    for (let y = image.height - 26; y < image.height; ++y)
                        hash = ((hash * 31) + Math.round(image.pixel(x, y).a * 255)) | 0
                return hash
            }
            return signature(310) + " " + signature(image.width - 470)
        }
        function click(which: string): bool {
            const item = which === "activity" ? host.findItem(host.strip, "pixelCpuActivity") : host.logo
            const buttons = {activity: Qt.LeftButton, left: Qt.LeftButton, middle: Qt.MiddleButton, right: Qt.RightButton}
            return mouse.mouseClick(item, item.width / 2, item.height / 2, buttons[which], Qt.NoModifier, 10)
        }
    }
    function findItem(item, name) {
        if (item.objectName === name) return item
        for (const child of item.children) {
            const match = findItem(child, name)
            if (match) return match
        }
        return null
    }
}
