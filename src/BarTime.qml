import QtQuick

Row {
    id: clock
    required property int mode
    required property int textSize
    required property var colors
    required property string day
    required property string time
    property string family: "monospace"
    spacing: 10
    component Label: Text {
        anchors.verticalCenter: parent.verticalCenter
        font.family: clock.family
        font.bold: true
        font.hintingPreference: Font.PreferFullHinting
        renderType: Text.NativeRendering
        textFormat: Text.PlainText
    }
    // A small sunrise, ringed sphere or pair of slashes uses the same
    // two-pixel grid as the edge. Keep the text on native font rendering.
    Canvas {
        visible: clock.day.length > 0
        anchors.verticalCenter: parent.verticalCenter
        width: 22
        height: 18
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
                    if (lit) ctx.fillRect(i * 2, j * 2, 2, 2)
                }
            }
        }
    }
    Label {
        visible: text.length > 0
        text: clock.day
        font.pixelSize: clock.textSize
        font.capitalization: clock.mode === 0 ? Font.MixedCase : Font.AllUppercase
        color: clock.colors.fg
    }
    Label {
        text: clock.time
        font.pixelSize: clock.textSize + 3
        font.letterSpacing: clock.mode === 2 ? 1.5 : 0
        color: clock.colors.lit
    }
}
