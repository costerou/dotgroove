import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons as Commons
import qs.Ui

WidgetButton {
    id: activity
    objectName: "pixelCpuActivity"
    required property var pulse
    required property bool sampling
    readonly property var panel: activity.QsWindow.window
    // The host's sampling binding describes Vector's default slot. Explicit
    // selections can also use the same slot on Horizon and Orbit.
    readonly property string metric: {
        try {
            const choice = JSON.parse(preferences.text || "{}").metric
            if (["cpu", "memory", "gpu", "temperature", "off"].includes(choice)) return choice
        } catch (error) {}
        return pulse.mode === 2 ? "cpu" : "off"
    }
    Commons.WatchedFile {
        id: preferences
        path: (Quickshell.env("XDG_CONFIG_HOME") || activity.pulse.home + "/.config") + "/omapulse/telemetry.json"
    }
    hasVisualContent: metric !== "off" && (sampling || (pulse.mode !== 2 && parent && parent.width >= 1024
                      && bar && !bar.barHidden && !bar.sessionLocked && panel
                      && !panel.underFullscreen && !panel.centerBesideRight))
    readonly property bool reading: visible && !!panel && panel.visible
    readonly property bool thermal: metric === "temperature"
    property real previousTotal: -1
    property real previousIdle: -1
    property int loadPercent: -1
    readonly property int value: thermal ? temperature.value : metric === "gpu" ? gpu.value : loadPercent
    labelVisible: false
    fixedWidth: pulse.labelSize * 5 + 24
    tooltipText: metric === "off" ? "" : pulse.message(metric)
    function open() { pulse.openMonitor(panel && panel.screen ? panel.screen.name : "") }
    Accessible.role: Accessible.Button
    Accessible.name: tooltipText
    Accessible.onPressAction: open()
    onPressed: function(button) {
        if (button === Qt.LeftButton) open()
        else if (button === Qt.MiddleButton) bar.run("omarchy-shell shell toggle omarchy.menu '{\"menu\":\"root\"}'")
        else if (button === Qt.RightButton) bar.run("xdg-terminal-exec")
    }

    // Keep procfs reads in-process. Only hardware sensors need sysfs discovery.
    component Sensor: Process {
        id: sensor
        required property string kind
        property int value: -1
        command: [activity.pulse.program, "--bar-sensor", kind]
        running: activity.reading && activity.metric === kind
        stdout: SplitParser {
            onRead: function(data) {
                const n = Number(data)
                sensor.value = data.trim() && Number.isInteger(n) && n >= 0
                             && n <= (sensor.kind === "gpu" ? 100 : 150) ? n : -1
            }
        }
        onExited: value = -1
    }
    Sensor { id: gpu; kind: "gpu" }
    Sensor { id: temperature; kind: "temperature" }

    function resetSample() { previousTotal = previousIdle = loadPercent = -1 }
    FileView {
        id: stat
        path: !activity.reading ? "" : activity.metric === "cpu" ? "/proc/stat"
              : activity.metric === "memory" ? "/proc/meminfo" : ""
        printErrors: false
        preload: true
        onPathChanged: activity.resetSample()
        onLoadFailed: activity.resetSample()
        onLoaded: {
            if (!activity.reading) return
            if (activity.metric === "memory") {
                const info = text()
                const total = Number(/^MemTotal:\s+(\d+) kB/m.exec(info)?.[1])
                const available = Number(/^MemAvailable:\s+(\d+) kB/m.exec(info)?.[1])
                activity.loadPercent = total > 0 && available <= total
                                     ? Math.round(100 * (total - available) / total) : -1
                return
            }
            if (activity.metric !== "cpu") return
            const fields = text().split("\n", 1)[0].trim().split(/\s+/)
            if (fields[0] !== "cpu" || fields.length < 9) return activity.resetSample()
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
        interval: activity.metric === "cpu" ? 1500 : 3000
        repeat: true
        running: stat.path !== ""
        onTriggered: stat.reload()
    }
    Row {
        anchors.centerIn: parent
        spacing: 8
        Row {
            visible: activity.metric === "cpu"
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
            visible: activity.metric !== "cpu" && activity.metric !== "off"
            text: visible ? activity.pulse.message(activity.metric + "Short") : ""
            textFormat: Text.PlainText
            color: activity.pulse.colors.soft
            font.family: activity.fontFamily
            font.pixelSize: activity.pulse.labelSize
            renderType: Text.NativeRendering
        }
        Text {
            text: activity.value < 0 ? "––" : Commons.I18n.formatNumber(activity.value)
                  + (activity.thermal ? "°C" : "%")
            textFormat: Text.PlainText
            color: activity.pulse.colors.lit
            font.family: activity.fontFamily
            font.bold: true
            font.pixelSize: activity.pulse.labelSize
            renderType: Text.NativeRendering
        }
    }
}
