import QtQuick
import QtQuick.Controls

Text {
    id: label
    property bool hintWhenClipped: true
    font.family: "monospace"
    font.pixelSize: appearance.textSize
    renderType: Text.NativeRendering
    font.hintingPreference: Font.PreferFullHinting
    color: appearance.palette.fg
    verticalAlignment: Text.AlignVCenter
    elide: Text.ElideRight
    textFormat: Text.PlainText
    maximumLineCount: 1
    HoverHandler {
        id: hover
        enabled: label.hintWhenClipped && label.truncated
    }
    ToolTip.visible: hover.hovered && hintWhenClipped && truncated
    ToolTip.text: text
    ToolTip.delay: 350
}
