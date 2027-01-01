import QtQuick
import qs.Commons

Row {
    id: clock
    required property int mode
    required property int textSize
    required property var colors
    required property string day
    required property string time
    required property string family
    required property color foreground
    required property int iconHeight
    spacing: Style.spacing.lg
    component Label: Text {
        id: label
        anchors.verticalCenter: parent.verticalCenter
        // Match WidgetButton's figure centering, including custom fonts.
        anchors.verticalCenterOffset: (metrics.descent - metrics.ascent + metrics.tightBoundingRect("0").height) / 2
        FontMetrics { id: metrics; font: label.font }
        font.family: clock.family
        font.hintingPreference: Font.PreferFullHinting
        renderType: Text.NativeRendering
        textFormat: Text.PlainText
    }
    // Snap the pixel art to whole cells at each size. Avoid stretching a
    // rendered layer, which would blur the clock along with the icon.
    Canvas {
        visible: clock.day.length > 0
        anchors.verticalCenter: parent.verticalCenter
        height: clock.iconHeight
        width: Math.round(height * 11 / 9)
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        property int shape: clock.mode
        property color ink: clock.colors.lit
        onInkChanged: requestPaint()
        onShapeChanged: requestPaint()
        onVisibleChanged: if (visible) requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            ctx.fillStyle = ink
            for (let j = 0; j < 9; ++j) {
                for (let i = 0; i < 11; ++i) {
                    const x = i - 5, y = j - (shape === 0 ? 6 : 4)
                    const r = x * x + y * y
                    const orb = r <= (shape === 0 ? 18 : 12) && (x + y < 0 || (i + j) % 2 === 0)
                    const ring = Math.abs(y + x * 0.4) < 0.55 && Math.abs(x) >= 3
                    const stripe = i + Math.floor(j / 2)
                    const lit = shape === 0 ? (y < 0 && orb) || y === 0 || (y === 2 && Math.abs(x) <= 3)
                              : shape === 1 ? orb || ring
                              : j > 0 && j < 8 && [4, 5, 8, 9].includes(stripe)
                    if (lit) {
                        const left = Math.round(i * width / 11), top = Math.round(j * height / 9)
                        ctx.fillRect(left, top, Math.round((i + 1) * width / 11) - left,
                                     Math.round((j + 1) * height / 9) - top)
                    }
                }
            }
        }
    }
    Label {
        visible: text.length > 0
        text: clock.day
        font.pixelSize: clock.textSize
        font.capitalization: clock.mode === 0 ? Font.MixedCase : Font.AllUppercase
        color: clock.foreground
    }
    Label {
        text: clock.time
        font.pixelSize: clock.textSize + Math.max(0, Style.font.title - Style.font.body)
        font.bold: true
        font.letterSpacing: clock.mode === 2 ? Style.spaceReal(1.5) : 0
        color: clock.colors.lit
    }
}
