// Use the same native index normalization and mutation code as the host.
const test = require("node:test")
const assert = require("node:assert/strict")
const pulse = require("../../bar/PulseLayout.js")
const model = require((process.env.OMARCHY_PATH || "/usr/share/omarchy") + "/shell/plugins/bar/BarModel.js")

const spaces = "tornikegomareli.spaces"
const logo = "omarchy.menu"
const workspaces = "omarchy.workspaces"
const weather = "omarchy.weather"
const tray = "omarchy.tray"
const normalize = item => typeof item === "string" ? {id: item} : item?.id ? {...item} : null
const ids = items => items.map(item => item.id)
const slot = (region, index, id) => ({region, index, id})

function fixture(overrides = {}) {
    const layout = {
        left: [logo, workspaces, "tail"],
        center: ["clock", null, {id: spaces, iconStyle: "theme"}, "music"],
        centerEnd: [weather],
        right: [tray, "omarchy.monitor", "power"],
        tray: ["pinned"],
        ...overrides
    }
    const config = {bar: {layout}}
    function view(collapsed = []) {
        const saved = {}
        for (const region of model.sections)
            saved[region] = (layout[region] || []).map(normalize).filter(Boolean)
        const shown = pulse.compact(pulse.forBar(saved, true, config.bar.omapulseSpacesPlaced), collapsed)
        return {saved, shown, edit: (from, to) => pulse.edit(model, config, saved, shown, from, to, normalize)}
    }
    return {config, layout, view}
}

test("Spaces move persists, including a destination after its hidden saved slot", () => {
    const {layout, view} = fixture()
    const {shown, edit} = view()
    assert.deepEqual(ids(shown.left), [logo, spaces, "tail"])
    assert.deepEqual(ids(shown.center), ["clock", "music"])
    assert.ok(edit(slot("left", 1, spaces), slot("center", 1)))
    assert.deepEqual(ids(view().shown.center), ["clock", spaces, "music"])
    assert.deepEqual(layout.center, ["clock", null, {id: spaces, iconStyle: "theme"}, "music"])
    assert.ok(view().edit(slot("center", 1, spaces), slot("right", 1)))
    assert.deepEqual(ids(view().shown.right), [tray, spaces, "omarchy.monitor", "power"])
    assert.equal(layout.right[1].iconStyle, "theme")
    assert.deepEqual(layout.left, [logo, workspaces, "tail"])
})

test("removal from the projected position restores workspaces and preserves raw entries", () => {
    const {layout, view} = fixture()
    assert.ok(view().edit(slot("left", 1, spaces)))
    assert.deepEqual(layout.center, ["clock", null, "music"])
    assert.deepEqual(ids(view().shown.left), [logo, workspaces, "tail"])
})

test("source and before-anchor positions survive hidden entries, identical ids and same-section shifts", () => {
    const one = {id: "test.clone", value: 1}
    const two = {id: "test.clone", value: 2}
    const {layout, view} = fixture({left: [logo, one, workspaces, two]})
    assert.ok(view().edit(slot("centerEnd", 0, weather), slot("center", 1)))
    assert.deepEqual(ids(view().saved.center), ["clock", spaces, weather, "music"])
    assert.ok(view().edit(slot("left", 3, two.id), slot("left", 2)))
    assert.deepEqual(layout.left, [logo, two, one, workspaces])
    assert.ok(view().edit(slot("left", 2, two.id), slot("left", -1)))
    assert.deepEqual(layout.left, [logo, one, workspaces, two])
    assert.ok(view().edit(slot("center", 2, "music"), slot("left", 3)))
    assert.deepEqual(layout.left, [logo, one, workspaces, "music", two])
    assert.ok(view().edit(slot("left", 4, two.id)))
    assert.deepEqual(layout.left, [logo, one, workspaces, "music"])
})

test("a widget dropped between logo and Spaces stays there on reload", () => {
    const {layout, view} = fixture()
    assert.ok(view().edit(slot("centerEnd", 0, weather), slot("left", 1)))
    assert.deepEqual(ids(view().shown.left), [logo, weather, spaces, "tail"])
    assert.deepEqual(layout.center, ["clock", null, "music"])
    assert.ok(view().edit(slot("left", 2, spaces), slot("tray", -1)))
    assert.deepEqual(ids(view().shown.tray), ["pinned", spaces])
    assert.ok(ids(view().shown.left).includes(workspaces))
})

test("removing the menu keeps Spaces on the left across reloads and restoring the menu", () => {
    const {layout, view} = fixture()
    const original = structuredClone(layout)
    assert.ok(view().edit(slot("left", 0, logo)))
    assert.deepEqual(ids(view().shown.left), [spaces, "tail"])
    assert.deepEqual(ids(view().shown.center), ["clock", "music"])
    assert.deepEqual(layout.center, original.center)
    layout.left.unshift(logo)
    assert.deepEqual(ids(view().shown.left), [logo, spaces, "tail"])
    assert.deepEqual(layout, original)
})

test("Spaces can be moved and removed when the menu is absent", () => {
    const {layout, view} = fixture({left: [workspaces]})
    assert.ok(view().edit(slot("left", 0, spaces), slot("right", 1)))
    assert.deepEqual(ids(view().shown.left), [])
    assert.equal(layout.right[1].iconStyle, "theme")
    assert.ok(view().edit(slot("right", 1, spaces)))
    assert.deepEqual(ids(view().shown.left), [workspaces])
})

test("moving the launcher leaves Spaces where it was shown", () => {
    const {view} = fixture()
    assert.ok(view().edit(slot("left", 0, logo), slot("right", -1)))
    assert.deepEqual(ids(view().shown.left), [spaces, "tail"])
    assert.deepEqual(ids(view().saved.left), [spaces, workspaces, "tail"])
})

test("compact tray edits map into the original sections and never overwrite the saved drawer", () => {
    const {layout, view} = fixture()
    const collapse = ["omarchy.monitor", weather]
    const {shown, edit} = view(collapse)
    assert.deepEqual(ids(shown.tray), ["pinned", weather, "omarchy.monitor"])
    assert.ok(edit(slot("tray", 1, weather), slot("right", 1)))
    assert.deepEqual(layout.right, [tray, "omarchy.monitor", weather, "power"])
    assert.ok(view(collapse).edit(slot("right", 1, "power"), slot("tray", 1)))
    assert.deepEqual(layout.tray, ["pinned", "power"])
    assert.ok(view(collapse).edit(slot("tray", 2, "omarchy.monitor")))
    assert.deepEqual(layout.right, [tray, weather])
})

test("no projection when disabled, no edits for stale or invalid positions", () => {
    const {layout, view} = fixture()
    const {saved, edit} = view()
    assert.equal(pulse.forBar(saved, false), saved)
    const before = JSON.stringify(layout)
    assert.equal(edit(slot("left", 1, workspaces)), false)
    assert.equal(edit(slot("left", 1, spaces), slot("center", 10)), false)
    assert.equal(JSON.stringify(layout), before)
    layout.centerEnd = ["replacement"]
    assert.equal(edit(slot("centerEnd", 0, weather), slot("left", 1)), false)
    assert.deepEqual(layout.left, [logo, workspaces, "tail"])
})

test("density considers the complete right region, plates and center, with no saved changes", () => {
    const {shown} = fixture().view()
    const widths = new Map()
    for (const item of shown.right) widths.set(item, 110)
    for (const item of shown.center) widths.set(item, 100)
    widths.set(shown.centerEnd[0], 80)
    assert.deepEqual(pulse.overflow(shown, widths, 1000, 0), [])
    assert.deepEqual(pulse.overflow(shown, widths, 1000, 2), ["omarchy.monitor"])
    const collapsed = pulse.overflow(shown, widths, 760, 2)
    assert.deepEqual(collapsed, ["omarchy.monitor", weather])
    const compact = pulse.compact(shown, collapsed)
    assert.deepEqual(ids(compact.right), [tray, "power"])
    assert.deepEqual(ids(shown.right), [tray, "omarchy.monitor", "power"])
    const noTray = {...shown, right: shown.right.slice(1)}
    assert.equal(pulse.compact(noTray, collapsed), noTray)
    assert.deepEqual(pulse.centerRow(999, 39, 210, 127), {start: 311, center: 350, end: 561, width: 377})
    assert.equal(pulse.fit(600, 300), .5)
})
