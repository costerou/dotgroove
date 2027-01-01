const spacesId = "tornikegomareli.spaces"
const menuId = "omarchy.menu"
const regions = ["left", "centerBegin", "center", "centerEnd", "right", "tray"]

// Keep the normalized entry objects themselves. Their identity maps even two
// identically configured widgets back to different slots in the saved layout.
function forBar(layout, useSpaces, placed) {
    if (!useSpaces) return layout
    const surfaces = regions.slice(0, -1)
    const region = surfaces.find(r => layout[r].some(item => item.id === spacesId))
    if (!region) return layout
    const spaces = layout[region].find(item => item.id === spacesId)
    const result = Object.assign({}, layout)
    for (const r of surfaces)
        result[r] = layout[r].filter(item => item.id !== "omarchy.workspaces"
                                    && (item.id !== spacesId || (placed && item === spaces)))
    if (!placed) {
        // Without the menu, findIndex returns -1 and Spaces leads the row.
        // Its saved slot beside the clock belongs to the stock bar.
        const logo = result.left.findIndex(item => item.id === menuId)
        result.left.splice(logo + 1, 0, spaces)
    }
    return result
}

function location(layout, item) {
    if (!item) return null
    for (const region of regions) {
        const index = (layout[region] || []).indexOf(item)
        if (index >= 0) return { region, index, id: item.id }
    }
    return null
}

// Omarchy takes a normalized index BEFORE removal. Let its model handle raw
// strings, invalid entries and same-section shifts. Never count a projected
// drawer item as a saved tray entry.
function destination(saved, shown, to) {
    const list = shown[to.region]
    if (!list || !Number.isInteger(to.index) || to.index < -1 || to.index > list.length) return null
    if (to.index >= 0) {
        for (const item of list.slice(to.index)) {
            const index = saved[to.region].indexOf(item)
            if (index >= 0) return { region: to.region, index }
        }
    }
    return { region: to.region, index: -1 }
}

function edit(model, config, saved, shown, from, to, normalize) {
    const item = shown[from.region]?.[from.index]
    const source = location(saved, item)
    if (!source || source.id !== from.id) return false
    if (!to) {
        if (!model.removeEntry(config, source, normalize)) return false
        if (source.id === spacesId) delete config.bar.omapulseSpacesPlaced
        return true
    }
    let target = destination(saved, shown, to)
    if (!target) return false
    // A configuration update can race the landing animation. In particular,
    // never materialize a pair if the dragged entry is no longer at source.
    const raw = config.bar?.layout?.[source.region]
    if (!Array.isArray(raw) || raw.map(normalize).filter(Boolean)[source.index]?.id !== source.id) return false

    // If a drop splits the default pair, first put Spaces next to the logo
    // in both the raw config and our temporary index. A virtual anchor can't
    // otherwise stay after the newly inserted widget on the next projection.
    const anchor = shown[to.region][to.index]
    const splitsPair = item.id === menuId || (to.region === "left" && anchor?.id === spacesId)
    if (splitsPair && shown.left !== saved.left && !config.bar.omapulseSpacesPlaced) {
        const logo = saved.left.findIndex(e => e.id === menuId)
        const spaces = shown.left.find(e => e.id === spacesId)
        const place = {from: location(saved, spaces), to: {region: "left", index: logo + 1}}
        const copy = {}
        for (const r of regions) copy[r] = saved[r].slice()
        if (model.moveEntry({bar: {layout: copy}}, place) && !model.moveEntry(config, place, normalize))
            return false
        saved = copy
        target = destination(saved, shown, to)
        config.bar.omapulseSpacesPlaced = true
    }

    const move = {from: location(saved, item), to: target}
    const moved = model.moveEntry(config, move, normalize)
    if (item.id !== spacesId) return moved
    // Even dropping back onto the original saved slot is an explicit
    // placement. Keep that choice through reloads and inline settings.
    config.bar.omapulseSpacesPlaced = true
    return true
}

// Align the entire row, including both sets of widgets beside the clock.
// A null span keeps the native, edge-aligned layout beside a display cutout.
function centerRow(span, before, middle, after) {
    const width = before + middle + after
    const offset = span === null ? 0 : (span - width) / 2
    const start = Math.floor(offset)
    // If the row and screen have opposite parity, put the spare pixel at
    // an internal boundary. The outer margins match and text stays crisp.
    const hasBoundary = width > Math.max(before, middle, after)
    const gap = hasBoundary ? Math.ceil(offset) - start : 0
    return {
        start,
        center: start + before + (after ? 0 : gap),
        end: start + before + middle + gap,
        width: width + gap
    }
}

function platePadding(mode, center) {
    return mode === 0 ? 0 : center && mode === 2 ? 24 : 12
}

function margin(mode) { return 8 + platePadding(mode, false) }
function gutter(mode) { return 8 + platePadding(mode, false) + platePadding(mode, true) }

// Measure with the drawer closed and the original sections intact. Moving a
// widget to the drawer must not make the next measurement undo that move.
const secondary = ["omarchy.monitor", "omarchy.keyboard-layout", "omarchy.agents",
                   "omarchy.bluetooth", "omarchy.mv7plus", "omarchy.camera",
                   "omarchy.elsewhen", "omarchy.weather", "cody.peripheral-battery",
                   "omarchy.system-update"]

function overflow(layout, widths, span, mode) {
    const measure = item => Math.ceil(widths.get(item) || 0)
    const sum = items => items.reduce((total, item) => total + measure(item), 0)
    const center = layout.centerBegin.concat(layout.center, layout.centerEnd)
    let excess = sum(layout.right) + margin(mode) + gutter(mode) - Math.floor((span - sum(center)) / 2)
    const result = []
    for (const id of secondary) {
        if (excess <= 0) break
        const right = layout.right.filter(item => item.id === id)
        const end = layout.centerEnd.filter(item => item.id === id)
        const saving = sum(right) + sum(end) / 2
        if (saving > 0) {
            result.push(id)
            excess -= saving
        }
    }
    return result
}

function compact(layout, ids) {
    if (!ids.length || !layout.right.some(item => item.id === "omarchy.tray")) return layout
    const moved = item => ids.includes(item.id)
    return Object.assign({}, layout, {
        right: layout.right.filter(item => !moved(item)),
        centerEnd: layout.centerEnd.filter(item => !moved(item)),
        tray: layout.tray.concat(layout.centerEnd.filter(moved), layout.right.filter(moved))
    })
}

function fit(width, room) {
    return width > 0 ? Math.min(1, Math.max(0, room) / width) : 1
}

if (typeof module !== "undefined")
    module.exports = {forBar, edit, compact, overflow, centerRow, fit, margin, gutter}
