// Pure Canvas 2D drawing shared by the actual bar and the pattern chooser.
// Four-pixel column pitch, two-pixel square ink and a stable phase keep every
// crest on the grid. No time-based animation or random samples.
function draw(ctx, width, height, ink, light, levels, pattern) {
    ctx.clearRect(0, 0, width, height)
    if (width <= 0 || height <= 0) return
    const bands = levels && levels.length === 16 ? Array.from(levels) : []
    const peak = bands.length ? Math.max.apply(null, bands) : 0
    const n = Math.max(1, Math.floor((width + 2) / 4))
    const start = Math.max(0, Math.floor((width - (n - 1) * 4 - 2) / 2))
    const period = [32, 18, 16, 12, 24][pattern] || 32
    const rows = Math.min(5, Math.floor((height + 1) / 3))
    const cols = []
    for (let i = 0; i < n; ++i) {
        const c = Math.abs(i - Math.floor(n / 2))
        const p = c % period
        const fraction = p / period
        const pos = Math.min(15, c * 30 / n)
        const bin = Math.floor(pos)
        let u = pos - bin
        u = u * u * (3 - 2 * u)
        // A broad pulse reaches both ends, while bass and treble lift
        // different parts of the field. Interpolate to avoid hard seams.
        const local = bands.length ? bands[bin] * (1 - u) + bands[Math.min(15, bin + 1)] * u : 0
        const lift = Math.min(1, (peak * 0.55 + local * 0.65) * 1.3)
        let shape, skip = false
        if (pattern === 1) {
            const d = Math.min(p, period - p) / (period * 0.43)
            shape = Math.sqrt(Math.max(0, 1 - d * d))
        } else if (pattern === 2) {
            shape = Math.max(0, 1 - Math.min(p, period - p) / 7)
        } else if (pattern === 3) {
            shape = Math.abs(1 - 2 * fraction)
        } else if (pattern === 4) {
            const group = Math.floor(p / 3)
            shape = [1, 0.55, 0.78, 0.34, 0.68, 0.34, 0.78, 0.55][group]
            skip = p % 3 === 2
        } else {
            shape = 0.5 + 0.5 * Math.cos(2 * Math.PI * fraction)
        }
        const top = Math.min(rows - 1, Math.round(shape * (1.35 + 3.25 * lift)))
        cols.push({top: top, skip: skip, lift: lift})
    }
    for (let row = 0; row < rows; ++row) {
        ctx.fillStyle = row >= 3 ? light : ink
        for (let i = 0; i < n; ++i) {
            const cell = cols[i]
            const top = cell.top
            let opacity = 0
            if (pattern === 0) {
                // A fine contour above a continuous, softly shaded horizon.
                if (row === top) opacity = 0.90
                else if (row === 0) opacity = 0.45
                else if (row < top && (i + row) % 2 === 0) opacity = 0.29
            } else if (pattern === 3) {
                // Mirrored outlines form a chain of interlocking diamonds.
                const apex = Math.min(rows - 1, Math.round(1.35 + 3.25 * cell.lift))
                if (row === top || row === apex - top) opacity = 0.88
                else if (row === 0) opacity = 0.23
            } else if (!cell.skip && row <= top) {
                opacity = row === top ? 0.94 : 0.47 + 0.07 * row
                if (pattern === 1 && (i + row) % 2 && row > 0 && row < top) opacity = 0.18
                if (pattern === 2 && row < top && (i + row) % 2) opacity *= 0.46
            }
            if (!opacity) continue
            ctx.globalAlpha = opacity * (0.72 + 0.28 * cell.lift)
            ctx.fillRect(start + i * 4, height - 2 - row * 3, 2, 2)
        }
    }
    ctx.globalAlpha = 1
}
