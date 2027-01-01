const assert = require('node:assert/strict')
const fs = require('node:fs')
const path = require('node:path')
const test = require('node:test')
const vm = require('node:vm')

const pattern = vm.createContext({})
vm.runInContext(fs.readFileSync(path.join(__dirname, '../../src/DotPattern.js'), 'utf8'), pattern)

function canvas() {
    return {
        dots: new Map(), writes: 0,
        clearRect(x, y, w, h) {
            ++this.writes
            if (h > 2) this.dots.clear()
            else assert.ok(this.dots.delete(x + ',' + y))
        },
        fillRect(x, y, w, h) {
            ++this.writes
            assert.equal(w, 2)
            assert.equal(h, 2)
            assert.equal(this.fillStyle, y <= 3 ? 'highlight' : 'ink')
            const key = x + ',' + y
            assert.ok(!this.dots.has(key), 'clear before repainting translucent ink')
            this.dots.set(key, this.globalAlpha)
        }
    }
}

function paint(ctx, levels, style, cache, width = 5120) {
    return pattern.draw(ctx, width, 14, 'ink', 'highlight', levels, style, cache)
}

test('equalizer mirrors three-column groups, including even and odd edges', () => {
    for (const width of [2, 126, 129, 5120]) {
        const ctx = canvas()
        paint(ctx, Array(16).fill(1), 4, null, width)
        const count = Math.floor((width + 2) / 4)
        const start = Math.floor((width - 4 * count + 2) / 2)
        const heights = [5, 4, 5, 3, 4, 3, 5, 4]
        for (let i = 0; i < count; ++i) {
            const phase = Math.abs(i - Math.floor(count / 2)) % 24
            const rows = phase % 3 === 2 ? 0 : heights[Math.floor(phase / 3)]
            for (let row = 0; row < 5; ++row)
                assert.equal(ctx.dots.has((start + 4 * i) + ',' + (12 - row * 3)), row < rows)
        }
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
