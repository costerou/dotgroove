// The shell owns the saved layout. Rearrange a copy for this bar only, so
// switching back or disabling Spaces immediately restores native workspaces.
function forBar(layout, useSpaces) {
    if (!useSpaces || !layout.left.some(item => item.id === "omarchy.menu"))
        return layout
    const plugin = "tornikegomareli.spaces"
    const sections = ["left", "centerBegin", "center", "centerEnd", "right"]
    let spaces
    for (const section of sections) {
        spaces = layout[section].find(item => item.id === plugin)
        if (spaces) break
    }
    if (!spaces) return layout

    const result = Object.assign({}, layout)
    for (const section of sections)
        result[section] = layout[section].filter(item => item.id !== plugin && item.id !== "omarchy.workspaces")
    const logo = result.left.findIndex(item => item.id === "omarchy.menu")
    result.left.splice(logo + 1, 0, spaces)
    return result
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
