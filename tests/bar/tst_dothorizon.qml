import QtQuick
import QtTest
import "../../bar" as Monitor

Item {
    width: 352
    height: 24
    SystemPalette { id: palette }
    Monitor.DotHorizon {
        id: dots
        mode: 0
        colors: ({lit: palette.text, bright: palette.highlight})
        pattern: 4
        levels: []
    }

    TestCase {
        name: "DotHorizon"
        when: windowShown
        function test_suspendAndResume() {
            tryVerify(() => dots.paintCache !== null)
            dots.suspended = true
            dots.levels = Array(16).fill(1)
            dots.requestPaint()
            waitForRendering(dots, 100)
            compare(dots.paintCache, null)
            dots.suspended = false
            tryVerify(() => dots.paintCache !== null)
            compare(dots.paintCache.columns[0].top, 4)
            const geometry = dots.paintCache
            dots.levels = []
            tryCompare(geometry.columns[0], "top", 1)
            verify(dots.paintCache === geometry)
        }
    }
}
