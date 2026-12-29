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
