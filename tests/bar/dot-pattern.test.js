const assert = require('node:assert/strict')
const fs = require('node:fs')
const path = require('node:path')
const test = require('node:test')
const vm = require('node:vm')

const pattern = vm.createContext({})
vm.runInContext(fs.readFileSync(path.join(__dirname, '../../bar/DotPattern.js'), 'utf8'), pattern)

function canvas(height = 26) {
    return {
        height, dots: new Map(), writes: 0,
        clearRect(x, y, w, h) {
            ++this.writes
            if (h > 2) this.dots.clear()
            else assert.ok(this.dots.delete(x + ',' + y))
        },
        fillRect(x, y, w, h) {
            ++this.writes
            assert.equal(w, 2)
            assert.equal(h, 2)
            assert.equal(this.fillStyle, height - y >= 11 ? 'highlight' : 'ink')
            const key = x + ',' + y
            assert.ok(!this.dots.has(key), 'clear before repainting translucent ink')
            this.dots.set(key, this.globalAlpha)
        }
    }
}

function paint(ctx, levels, style, cache, width = 5120, occupied) {
    return pattern.draw(ctx, width, ctx.height, 'ink', 'highlight', levels, style, cache, occupied)
}

test('widget edges fade independently on mirrored columns and across narrow gaps', () => {
    const plain = canvas(), masked = canvas()
    const levels = Array(16).fill(1)
    paint(plain, levels, 1, null, 254)
    paint(masked, levels, 1, null, 254, [{x: 66, width: 30}, {x: 130, width: 14}])
    const ratio = x => (masked.dots.get(x + ',24') || 0) / plain.dots.get(x + ',24')
    // Bottom dots are 2px wide and spaced every 4px starting at zero.
    assert.equal(ratio(32), 1)
    assert.equal(ratio(48), 0.5)
    for (let x = 36; x <= 64; x += 4) assert.ok(ratio(x) < ratio(x - 4))
    for (let x = 64; x <= 96; x += 4) assert.equal(ratio(x), 0)
    assert.equal(ratio(112), 0.5)
    assert.ok(ratio(108) < ratio(112) && ratio(116) < ratio(112))
    assert.equal(ratio(160), 0.5)
    assert.equal(ratio(176), 1)
    assert.equal(ratio(192), 1) // mirror of hidden x=64
})

test('changing coverage repaints idle dots and reuses the mask through playback', () => {
    const ctx = canvas()
    let cache
    for (const occupied of [[{x: 0, width: 254}], [{x: 168.5, width: 72}],
                            [{x: 30, width: 72}], [{x: 30, width: 0}], []]) {
        for (const levels of [[], Array(16).fill(1), []]) {
            cache = paint(ctx, levels, 0, cache, 254, occupied)
            const fresh = canvas()
            paint(fresh, levels, 0, null, 254, occupied)
            assert.deepEqual(ctx.dots, fresh.dots)
            ctx.writes = 0
            assert.equal(paint(ctx, levels, 0, cache, 254, occupied), cache)
            assert.equal(ctx.writes, 0)
        }
    }
    const plain = canvas()
    paint(plain, [], 0, null, 254)
    assert.deepEqual(ctx.dots, plain.dots)
})

test('all five patterns mirror every dot at odd and even widths', () => {
    for (let style = 0; style < 5; ++style) {
        for (const width of [2, 126, 127, 128, 129, 351, 1920, 5120]) {
            const ctx = canvas()
            const levels = Array.from({length: 16}, (_, i) => (i % 5) / 4)
            paint(ctx, levels, style, null, width)
            assert.ok(ctx.dots.size)
            for (const [key, alpha] of ctx.dots) {
                const [x, y] = key.split(',').map(Number)
                assert.equal(ctx.dots.get((width - 2 - x) + ',' + y), alpha)
            }
        }
    }
})

test('equalizer leaves a gap after each pair of columns', () => {
    const ctx = canvas()
    paint(ctx, Array(16).fill(1), 4, null, 190)
    const heights = [9, 6, 8, 4, 7, 4, 8, 6]
    for (let i = 0; i < 24; ++i) {
        const rows = i % 3 === 2 ? 0 : heights[Math.floor(i / 3)]
        for (let row = 0; row < 9; ++row)
            assert.equal(ctx.dots.has((96 + 4 * i) + ',' + (24 - row * 3)), row < rows)
    }
})

test('midrange audio raises the average while loud frames retain headroom', () => {
    for (let style = 0; style < 5; ++style) {
        const means = [0, .35, .7, 1].map(level => {
            const {columns} = paint(canvas(), Array(16).fill(level), style)
            return columns.reduce((sum, col) => sum + col.top, 0) / columns.length
        })
        assert.ok(means[1] > means[0] + 1)
        assert.ok(means[2] > means[1] && means[3] > means[2])
        const preview = canvas(14)
        const {columns} = paint(preview, Array(16).fill(1), style, null, 254)
        assert.equal(Math.max(...columns.map(c => c.top)), 4)
    }
})

test('incremental frames match fresh renders through playback, idle, resize and pattern changes', () => {
    const ctx = canvas()
    let cache
    for (let style = 0; style < 5; ++style) {
        for (const width of [5120, 351]) {
            for (const levels of [[], Array(16).fill(1), Array.from({length: 16}, (_, i) => i / 16), []]) {
                cache = paint(ctx, levels, style, cache, width)
                const fresh = canvas()
                paint(fresh, levels, style, null, width)
                assert.deepEqual(ctx.dots, fresh.dots)
                ctx.writes = 0
                assert.equal(paint(ctx, levels.slice(), style, cache, width), cache)
                assert.equal(ctx.writes, 0)
            }
        }
    }
})

test('small changes only touch affected bands', () => {
    const ctx = canvas()
    const levels = Array(16).fill(0)
    levels[0] = 0.5
    const cache = paint(ctx, levels, 4)
    ctx.writes = 0
    levels[8] = 0.001
    paint(ctx, levels, 4, cache)
    assert.equal(ctx.writes, 0)
    levels[8] = 0.5
    paint(ctx, levels, 4, cache)
    assert.ok(ctx.writes > 0 && ctx.writes < ctx.dots.size / 2)
})
