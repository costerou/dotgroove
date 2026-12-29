import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Format.js" as F

AbstractButton {
    id: tile
    required property int metric
    property bool compact: false
    readonly property var p: appearance.palette
    readonly property var m: backend.metrics
    readonly property int t: appearance.textSize
    readonly property int mode: appearance.layout
    readonly property bool orbit: mode === 1
    readonly property bool wide: width > 28 * t
    readonly property bool slim: width < 20 * t
    readonly property string heading: [qsTr("CPU"), qsTr("GPU"), qsTr("Memory"), qsTr("Network")][metric]
    readonly property string keyName: ["cpu", "gpu", "memoryPercent", "rxRate"][metric]
    readonly property var dataPoints: backend.history[keyName] || []
    readonly property real fill: metric === 3 ? (F.valid(m.rxRate) ? 100 * m.rxRate / Math.max(1, F.peak(dataPoints)) : -1)
                                             : (m[keyName] ?? -1)
    readonly property real scaleMax: metric === 3 ? F.peak(dataPoints) : 100
    readonly property int level: metric === 2 ? (m.memoryLevel ?? 0) : metric === 1 ? (m.vramLevel ?? 0) : 0
    readonly property color accent: F.levelColor(p, level, [
        [p.accent, p.gold, p.sun, p.mint],
        [p.gold, p.mint, p.accent, p.green],
        [p.mint, p.accent, p.green, p.gold]][mode][metric])
    readonly property string value: [F.percent(m.cpu), F.percent(m.gpu), F.bytes(m.memoryUsed), F.bytes(m.rxRate, true)][metric]
    readonly property string sub: [
        F.cpuName(m.cpuName),
        level ? qsTr("VRAM %1").arg(F.percent(m.vramPercent)) : F.gpuName(m.gpuName),
        F.valid(m.memoryTotal) ? qsTr("%1 total").arg(F.bytes(m.memoryTotal)) : qsTr("Unavailable"),
        qsTr("↑ %1").arg(F.bytes(m.txRate, true))
    ][metric]
    readonly property string note: [
        F.valid(m.cpuMHz) ? F.number(m.cpuMHz / 1000, 2) + " GHz" : "",
        F.valid(m.gpuPower) ? F.number(m.gpuPower) + " W" : "",
        F.percent(m.memoryPercent),
        qsTr("↓ Peak %1").arg(F.bytes(F.peak(dataPoints), true))
    ][metric]
    readonly property int inset: Math.round(Math.max(10, Math.min(t * 1.4, width * 0.04)))
    readonly property int dial: Math.round(Math.min(height - 2 * inset, width * 0.24, 8 * t))

    Accessible.name: heading + " " + value + " " + sub
    focusPolicy: Qt.TabFocus
    hoverEnabled: true
    ToolTip.visible: hovered && !description.truncated
    ToolTip.delay: 650
    ToolTip.text: metric === 3 ? qsTr("Download rate relative to its recent peak") : qsTr("View resource details")
    HoverHandler { cursorShape: Qt.PointingHandCursor }

    background: Rectangle {
        color: tile.hovered || tile.visualFocus ? tile.p.selection
                 : F.levelBackground(tile.p, tile.level, tile.mode === 0 ? tile.p.bg : tile.p.surface)
        radius: tile.orbit ? theme.radius : 0
        border.width: tile.visualFocus ? 1 : 0
        border.color: tile.accent
        Rectangle {
            visible: tile.mode === 2
            width: 3
            height: parent.height
            color: tile.accent
        }
        Rectangle {
            visible: tile.mode === 2
            anchors.right: parent.right
            width: 10
            height: 5
            color: tile.p.bg
            Rectangle {
                anchors.right: parent.right
                y: 5
                width: 5
                height: 5
                color: tile.p.bg
            }
        }
    }

    contentItem: Item {
        RowLayout {
            anchors.fill: parent
            anchors.margins: tile.inset
            spacing: tile.inset
            Pixel {
                visible: tile.orbit
                kind: "gauge"
                value: tile.fill
                ink: tile.accent
                Layout.preferredWidth: tile.dial
                Layout.preferredHeight: tile.dial
            }
            ColumnLayout {
                id: reading
                Layout.fillHeight: true
                Layout.fillWidth: tile.orbit && !tile.wide
                Layout.preferredWidth: tile.orbit && !tile.wide ? -1 : Math.min(tile.width * 0.49, (tile.orbit ? 11.5 : 14) * tile.t)
                Layout.minimumWidth: Math.min(9.6 * tile.t, tile.width * 0.61)
                spacing: 2
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Pixel {
                        kind: ["cpu", "gpu", "ram", "net"][tile.metric]
                        ink: tile.accent
                        Layout.preferredWidth: tile.t + 4
                        Layout.preferredHeight: tile.t + 4
                    }
                    Ink {
                        text: tile.heading
                        font.bold: true
                        color: tile.accent
                        Layout.fillWidth: true
                    }
                    Pixel {
                        visible: tile.level > 0
                        kind: "warn"
                        ink: tile.accent
                        Layout.preferredWidth: tile.t
                        Layout.preferredHeight: tile.t
                    }
                }
                Ink {
                    objectName: tile.keyName + "Value"
                    Layout.fillWidth: true
                    text: tile.value
                    font.bold: true
                    font.pixelSize: Math.round(tile.t * (tile.value.length > 8 ? 1.55 : tile.value.length > 5 ? 1.82 : 2.15))
                    minimumPixelSize: tile.t
                    fontSizeMode: Text.HorizontalFit
                    color: tile.level ? tile.accent : tile.p.bright
                }
                Ink {
                    id: description
                    Layout.fillWidth: true
                    text: tile.sub
                    color: tile.level ? tile.accent : tile.p.soft
                    font.pixelSize: Math.max(13, tile.t - 1)
                }
            }
            ColumnLayout {
                visible: !tile.orbit || tile.wide
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 0
                spacing: 4
                Ink {
                    Layout.fillWidth: true
                    visible: !tile.slim && !tile.compact && tile.note !== ""
                    text: tile.note
                    font.pixelSize: Math.max(13, tile.t - 1)
                    horizontalAlignment: Text.AlignRight
                    color: tile.p.soft
                }
                Pixel {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumWidth: 0
                    Layout.minimumHeight: 20
                    kind: "plot"
                    ink: tile.accent
                    samples: tile.dataPoints
                    scaleMax: tile.scaleMax
                    dotSize: width > 340 ? 3 : 2
                }
            }
        }
    }
}
