const widgetFadeWidth = 32 // logical pixels outside each group

// Smoothstep from the nearer edge of the 2px dot. In a narrow gap the
// closest group wins, so the two ramps never brighten each other.
function columnFade(x, occupied) {
    if (!occupied) return 1
    let distance = widgetFadeWidth
    for (const group of occupied) {
        if (group.width <= 0) continue
        const gap = Math.max(group.x - (x + 2), x - (group.x + group.width))
        if (gap <= 0) return 0
        distance = Math.min(distance, gap)
    }
    const t = distance / widgetFadeWidth
    return t * t * (3 - 2 * t)
}

// Mirrored dots share the spectrum calculation and alpha cache. Only their
// distance from the widgets differs, and it stays fixed between layouts.
function geometry(width, height, pattern, occupied) {
    // An odd pixel width has no centered 2px dot. Use pairs there and
    // absorb the spare pixel in the center gap, keeping edges pixel-aligned.
    let n = Math.max(1, Math.floor((width + 2) / 4))
    if (width % 2 && n % 2 && n > 1) --n
    const start = Math.max(0, Math.floor((width - (n - 1) * 4 - 2) / 2))
    const center = Math.floor((n - 1) / 2)
    const period = [32, 18, 16, 12, 24][pattern] || 32
    const groups = [1, 0.55, 0.78, 0.34, 0.68, 0.34, 0.78, 0.55]
    const rows = Math.min(9, Math.floor((height + 1) / 3))
    const columns = []
    for (let c = 0; c <= center; ++c) {
        const p = c % period
        if (pattern === 4 && p % 3 === 2) continue
        const i = center - c
        const left = start + i * 4
        const right = c === 0 && n % 2 ? -1 : width - left - 2
        const leftFade = columnFade(left, occupied)
        const rightFade = right < 0 ? 0 : columnFade(right, occupied)
        if (!leftFade && !rightFade) continue
        const fraction = p / period
        const pos = Math.min(15, c * 30 / n)
        const bin = Math.floor(pos)
        const u = pos - bin
        let shape
        if (pattern === 1) {
            const d = Math.min(p, period - p) / (period * 0.43)
            shape = Math.sqrt(Math.max(0, 1 - d * d))
        } else if (pattern === 2) {
            shape = Math.max(0, 1 - Math.min(p, period - p) / 7)
        } else if (pattern === 3) {
            shape = Math.abs(1 - 2 * fraction)
        } else if (pattern === 4) {
            shape = groups[Math.floor(p / 3)]
        } else {
            shape = 0.5 + 0.5 * Math.cos(2 * Math.PI * fraction)
        }
        columns.push({
            left, right, leftFade, rightFade,
            parity: i % 2, shape, bin, next: Math.min(15, bin + 1),
            weight: u * u * (3 - 2 * u),
            top: -1, apex: -1, brightness: -1, alpha: new Uint8Array(rows)
        })
    }
    return { columns, rows, dirty: new Array(columns.length), bands: new Float64Array(16) }
}

function opacity(pattern, col, row) {
    const top = col.top
    const odd = (col.parity + row) % 2
    if (pattern === 0) {
        if (row === top) return 0.90
        if (row === 0) return 0.45
        return row < top && !odd ? 0.29 : 0
    }
    if (pattern === 3) {
        if (row === top || row === col.apex - top) return 0.88
        return row === 0 ? 0.23 : 0
    }
    if (row > top) return 0
    if (row === top) return 0.94
    if (pattern === 1 && odd && row > 0) return 0.18
    return (0.47 + 0.07 * row) * (pattern === 2 && odd ? 0.46 : 1)
}

function draw(ctx, width, height, ink, light, levels, pattern, cache, occupied) {
    if (width <= 0 || height <= 0) return null
    if (!cache || cache.width !== width || cache.height !== height || cache.pattern !== pattern
            || cache.occupied !== occupied) {
        cache = geometry(width, height, pattern, occupied)
        cache.occupied = occupied
        cache.width = width
        cache.height = height
        cache.pattern = pattern
        ctx.clearRect(0, 0, width, height)
    }
    if (!cache.columns.length) return cache

    const valid = levels && levels.length === 16
    const bands = cache.bands
    let peak = 0, changed = false
    for (let i = 0; i < 16; ++i) {
        const value = valid ? levels[i] : 0
        if (value !== bands[i]) changed = true
        bands[i] = value
        peak = Math.max(peak, value)
    }
    if (!changed && cache.columns[0].top >= 0) return cache

    let count = 0
    const dirty = cache.dirty
    for (let i = 0; i < cache.columns.length; ++i) {
        const col = cache.columns[i]
        const local = bands[col.bin] * (1 - col.weight) + bands[col.next] * col.weight
        // Keep some shared beat while letting individual bands move.
        // Ease up mid-level signals without clipping loud passages flat.
        const drive = 0.4 * peak + 0.6 * local
        const lift = drive * (1.7 - 0.7 * drive)
        const amplitude = 1.35 + (cache.rows - 1.75) * lift
        const top = Math.min(cache.rows - 1, Math.round(col.shape * amplitude))
        const apex = pattern === 3 ? Math.min(cache.rows - 1, Math.round(amplitude)) : 0
        // Keep crest positions exact. Round only the subtle brightness pulse
        // so tiny level changes don't dirty the entire strip.
        const brightness = Math.round(lift * 32)
        if (col.top === top && col.apex === apex && col.brightness === brightness) continue
        col.top = top
        col.apex = apex
        col.brightness = brightness
        dirty[count++] = col
    }
    if (!count) return cache

    for (let row = 0; row < cache.rows; ++row) {
        const y = height - 2 - row * 3
        ctx.fillStyle = row >= 3 ? light : ink
        for (let i = 0; i < count; ++i) {
            const col = dirty[i]
            const alpha = Math.round(255 * opacity(pattern, col, row) * (0.72 + 0.28 * col.brightness / 32))
            if (alpha === col.alpha[row]) continue
            if (col.alpha[row]) {
                if (col.leftFade) ctx.clearRect(col.left, y, 2, 2)
                if (col.rightFade) ctx.clearRect(col.right, y, 2, 2)
            }
            col.alpha[row] = alpha
            if (!alpha) continue
            if (col.leftFade) {
                ctx.globalAlpha = alpha / 255 * col.leftFade
                ctx.fillRect(col.left, y, 2, 2)
            }
            if (col.rightFade) {
                if (col.rightFade !== col.leftFade) ctx.globalAlpha = alpha / 255 * col.rightFade
                ctx.fillRect(col.right, y, 2, 2)
            }
        }
    }
    ctx.globalAlpha = 1
    return cache
}
