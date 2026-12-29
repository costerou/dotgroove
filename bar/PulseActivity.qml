import QtQuick
import Quickshell.Io
import qs.Commons as Commons
import qs.Ui

// Vector's compact activity readout only needs the first /proc/stat line.
// No polling of the GUI, per-process tables, sensors or external commands.
WidgetButton {
    id: activity
    objectName: "pixelCpuActivity"
    required property var pulse
    required property bool sampling
    property real previousTotal: -1
    property real previousIdle: -1
    property int loadPercent: -1
    labelVisible: false
    hasVisualContent: sampling
    fixedWidth: pulse.labelSize * 5 + 24
    tooltipText: pulse.message("cpu")
    onPressed: function(button) { if (button === Qt.LeftButton) pulse.openMonitor() }
    onSamplingChanged: {
        previousTotal = previousIdle = loadPercent = -1
    }
    FileView {
        id: stat
        // Start an asynchronous baseline read on entry. With preload disabled,
        // reload() alone never requests text and onLoaded can't take a sample.
        path: activity.sampling ? "/proc/stat" : ""
        printErrors: false
        preload: true
        onLoadFailed: activity.loadPercent = -1
        onLoaded: {
            if (!activity.sampling) return
            const fields = text().split("\n", 1)[0].trim().split(/\s+/)
            if (fields[0] !== "cpu" || fields.length < 9) return
            const times = fields.slice(1, 9).map(Number)
            const total = times.reduce((sum, n) => sum + n, 0)
            const idle = times[3] + times[4]
            const delta = total - activity.previousTotal
            const busy = delta - (idle - activity.previousIdle)
            activity.loadPercent = activity.previousTotal >= 0 && delta > 0 && busy >= 0 && busy <= delta
                                 ? Math.round(100 * busy / delta) : -1
            activity.previousTotal = total
            activity.previousIdle = idle
        }
    }
    Timer {
        interval: 1500
        repeat: true
        running: activity.sampling
        onTriggered: stat.reload()
    }
    Row {
        anchors.centerIn: parent
        spacing: 8
        Row {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            Repeater {
                model: 5
                delegate: Rectangle {
                    required property int index
                    anchors.bottom: parent.bottom
                    width: 4
                    height: Math.round((4 + index * 3) * activity.pulse.iconSize / 16)
                    color: activity.loadPercent > index * 20 ? activity.pulse.colors.lit : activity.pulse.colors.line
                }
            }
        }
        Text {
            text: activity.loadPercent < 0 ? "––" : Commons.I18n.formatNumber(activity.loadPercent) + "%"
            textFormat: Text.PlainText
            color: activity.pulse.colors.lit
            font.family: activity.fontFamily
            font.bold: true
            font.pixelSize: activity.pulse.labelSize
            renderType: Text.NativeRendering
        }
    }
}
