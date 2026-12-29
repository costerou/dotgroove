pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Format.js" as F

Flickable {
    id: page
    objectName: "resourcePage"
    readonly property var p: appearance.palette
    readonly property var m: backend.metrics
    readonly property var history: backend.history
    readonly property var cores: m.cores || []
    readonly property var capacityKeys: ["memory", "swap", "vram", "disk"]
    readonly property int t: appearance.textSize
    readonly property int mode: appearance.layout
    readonly property int gap: Math.round(t * 0.85)
    readonly property int pad: Math.round(t * 0.9)
    readonly property int bar: Math.max(12, t - 1)
    readonly property bool wide: width >= 55 * t
    readonly property int chart: wide ? Math.round(Math.max(3 * t, Math.min(8 * t, (height - 33 * t) / 2))) : 3 * t
    readonly property color cpuInk: [p.accent, p.gold, p.mint][mode]
    readonly property color gpuInk: [p.gold, p.mint, p.accent][mode]
    contentWidth: width
    contentHeight: stack.implicitHeight
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

    function jumpTo(index) {
        const target = index === 3 ? transfers.itemAt(1) :
                       index === 4 ? capacities.itemAt(3) :
                       index === 2 ? capacities.itemAt(0) : processors.itemAt(index)
        reveal(target)
    }

    function jumpToAlert() {
        for (let index = 0; index < capacities.count; ++index) {
            const panel = capacities.itemAt(index)
            if (panel && page.m[capacityKeys[index] + "Level"] === backend.highestLevel) {
                reveal(panel)
                return
            }
        }
    }

    function reveal(target) {
        if (target) {
            cancelFlick()
            stack.ensurePolished()
            const y = target.mapToItem(stack, 0, 0).y
            contentY = Math.max(0, Math.min(y, contentHeight - height))
        }
    }

    component ReadingsPanel: Rectangle {
        default property alias readings: body.data
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        implicitHeight: body.implicitHeight + 2 * page.pad
        color: page.mode === 1 ? page.p.surface : page.p.bg
        radius: theme.radius
        border.color: page.p.line
        border.width: page.mode === 1 ? 0 : 1

        ColumnLayout {
            id: body
            anchors.fill: parent
            anchors.margins: page.pad
            spacing: Math.round(page.t * 0.45)
        }
    }

    // Keep the same column order as the two transfer plots. Devices may
    // disappear at any time, including when a USB adapter is unplugged.
    component DeviceTable: ReadingsPanel {
        id: devices
        required property bool disk
        readonly property var rows: (disk ? page.m.drives : page.m.interfaces) || []
        readonly property var labels: disk ? [qsTr("Read"), qsTr("Write"), qsTr("Total read"), qsTr("Total written")]
                                           : [qsTr("↓ Download"), qsTr("↑ Upload"), qsTr("Received"), qsTr("Sent")]
        readonly property var fields: disk ? ["readRate", "writeRate", "readBytes", "writeBytes"]
                                          : ["rxRate", "txRate", "rxBytes", "txBytes"]
        visible: rows.length > 0
        objectName: disk ? "driveTable" : "interfaceTable"
        Repeater {
            model: devices.rows.length + 1
            delegate: RowLayout {
                id: deviceRow
                required property int index
                readonly property bool heading: index === 0
                readonly property var info: devices.rows[index - 1] || ({})
                Layout.fillWidth: true
                spacing: page.gap
                Ink {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    text: deviceRow.heading ? (devices.disk ? qsTr("Drive") : qsTr("Interface")) : (deviceRow.info.name || "—")
                    color: deviceRow.heading ? page.p.bright : deviceRow.info.state === "down" ? page.p.soft : page.p.fg
                    font.bold: deviceRow.heading
                    wrapMode: Text.WrapAnywhere
                    maximumLineCount: 2
                }
                Repeater {
                    model: page.wide ? 4 : 2
                    delegate: Ink {
                        required property int index
                        Layout.preferredWidth: Math.round(page.t * (page.wide ? 10.1 : 7.8))
                        text: deviceRow.heading ? devices.labels[index] : F.bytes(deviceRow.info[devices.fields[index]], index < 2)
                        horizontalAlignment: Text.AlignRight
                        font.bold: deviceRow.heading
                        color: index > 1 ? page.p.soft : index === 0 ? page.p.gold : page.p.mint
                    }
                }
            }
        }
    }

    ColumnLayout {
        id: stack
        width: page.width - (page.contentHeight > page.height ? 12 : 0)
        spacing: page.gap

        GridLayout {
            Layout.fillWidth: true
            columns: page.wide ? 2 : 1
            uniformCellWidths: true
            columnSpacing: page.gap
            rowSpacing: page.gap
            Repeater {
                id: processors
                model: 2
                delegate: ReadingsPanel {
                    id: chip
                    required property int index
                    readonly property bool cpu: index === 0
                    readonly property string key: cpu ? "cpu" : "gpu"
                    readonly property color accent: cpu ? page.cpuInk : page.gpuInk
                    Layout.fillHeight: true
                    RowLayout {
                        spacing: 8
                        Pixel {
                            kind: chip.key
                            ink: chip.accent
                            Layout.preferredWidth: page.t + 4
                            Layout.preferredHeight: page.t + 4
                        }
                        Ink {
                            text: chip.cpu ? qsTr("CPU") : qsTr("GPU")
                            color: chip.accent
                            font.bold: true
                        }
                        Ink {
                            Layout.fillWidth: true
                            Layout.leftMargin: 4
                            text: chip.cpu
                                  ? qsTr("Avg. clock %1").arg(F.valid(page.m.cpuMHz) ? F.number(page.m.cpuMHz / 1000, 2) + " GHz" : "—")
                                  : qsTr("Power %1").arg(F.valid(page.m.gpuPower) ? F.number(page.m.gpuPower, 1) + " W" : "—")
                            color: page.p.soft
                        }
                        Ink {
                            text: F.percent(page.m[chip.key])
                            color: page.p.bright
                            font.bold: true
                            font.pixelSize: Math.round(page.t * 1.35)
                        }
                    }
                    Ink {
                        objectName: chip.key + "Model"
                        Layout.fillWidth: true
                        text: page.m[chip.key + "Name"] || qsTr("Unavailable")
                        maximumLineCount: 4
                        wrapMode: Text.Wrap
                    }
                    Pixel {
                        kind: "plot"
                        ink: chip.accent
                        samples: page.history[chip.key] || []
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredHeight: page.chart
                        dotSize: width > 540 ? 3 : 2
                    }
                }
            }
        }

        ReadingsPanel {
            GridLayout {
                Layout.fillWidth: true
                columns: page.width >= page.t * 48 ? 2 : 1
                rowSpacing: 5
                Ink {
                    Layout.fillWidth: true
                    text: qsTr("Logical CPUs")
                    font.bold: true
                    color: page.p.bright
                }
                Ink {
                    Layout.fillWidth: true
                    text: qsTr("CPU load · 1 / 5 / 15 min") + "   " + F.number(page.m.load1, 2)
                          + " / " + F.number(page.m.load5, 2) + " / " + F.number(page.m.load15, 2)
                    horizontalAlignment: page.width >= page.t * 48 ? Text.AlignRight : Text.AlignLeft
                    maximumLineCount: 3
                    wrapMode: Text.Wrap
                    color: page.p.soft
                }
            }
            GridLayout {
                Layout.fillWidth: true
                columns: Math.min(page.cores.length || 1,
                                  page.width >= 104 * page.t ? 8 : page.width >= 52 * page.t ? 4 : 2)
                uniformCellWidths: true
                columnSpacing: Math.round(page.t * 1.5)
                rowSpacing: Math.round(page.t * 0.36)
                Repeater {
                    model: page.cores.length
                    delegate: RowLayout {
                        id: core
                        required property int index
                        readonly property real load: page.cores[index] ?? -1
                        Layout.fillWidth: true
                        spacing: Math.round(page.t * 0.45)
                        Ink {
                            text: F.number(core.index)
                            color: page.p.soft
                            Layout.preferredWidth: page.t * (page.cores.length > 100 ? 2.2 : 1.55)
                        }
                        Pixel {
                            objectName: "logicalCpu" + core.index
                            kind: "meter"
                            value: core.load
                            ink: page.cpuInk
                            Layout.fillWidth: true
                            Layout.preferredHeight: page.bar
                        }
                        Ink {
                            text: F.percent(core.load)
                            horizontalAlignment: Text.AlignRight
                            Layout.preferredWidth: 3 * page.t
                        }
                    }
                }
            }
            Ink {
                visible: page.cores.length === 0
                text: qsTr("Unavailable")
                color: page.p.soft
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: page.width >= 62 * page.t ? 4 : page.width >= 31 * page.t ? 2 : 1
            uniformCellWidths: true
            columnSpacing: page.gap
            rowSpacing: page.gap
            Repeater {
                id: capacities
                model: 4
                delegate: ReadingsPanel {
                    id: capacity
                    required property int index
                    readonly property string key: page.capacityKeys[index]
                    readonly property string sourceKey: index === 2 ? "gpu" : key
                    readonly property int level: page.m[key + "Level"] ?? 0
                    readonly property real percent: page.m[key + "Percent"] ?? -1
                    readonly property color accent: F.levelColor(page.p, level,
                        [page.p.accent, page.p.mint, page.gpuInk, page.p.lit][index])
                    readonly property bool noSwap: key === "swap" && page.m.swapTotal === 0
                    Layout.fillHeight: true
                    objectName: key + "Capacity"
                    color: F.levelBackground(page.p, level, page.mode === 1 ? page.p.surface : page.p.bg)
                    RowLayout {
                        spacing: 6
                        Pixel {
                            kind: capacity.level ? "warn" : ["ram", "ram", "gpu", "disk"][capacity.index]
                            ink: capacity.accent
                            Layout.preferredWidth: page.t + 2
                            Layout.preferredHeight: page.t + 2
                        }
                        Ink {
                            Layout.fillWidth: true
                            text: [qsTr("Memory"), qsTr("Swap"), qsTr("VRAM"), qsTr("Storage") + "  /"][capacity.index]
                            color: capacity.level ? capacity.accent : page.p.bright
                            font.bold: true
                        }
                        Ink {
                            text: capacity.noSwap ? "" : F.percent(capacity.percent)
                            color: capacity.level ? capacity.accent : page.p.bright
                            font.bold: true
                        }
                    }
                    Pixel {
                        Layout.fillWidth: true
                        Layout.preferredHeight: page.bar
                        kind: "meter"
                        ink: capacity.accent
                        value: capacity.percent
                    }
                    Ink {
                        Layout.fillWidth: true
                        text: capacity.noSwap ? qsTr("Disabled") :
                              F.capacity(page.m[capacity.sourceKey + "Used"], page.m[capacity.sourceKey + "Total"])
                        color: capacity.level ? capacity.accent : page.p.fg
                    }
                    Ink {
                        Layout.fillWidth: true
                        visible: capacity.level > 0
                        text: capacity.level >= 2 ? qsTr("Critical") : qsTr("High")
                        color: capacity.accent
                        font.bold: true
                    }
                }
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: page.wide ? 2 : 1
            uniformCellWidths: true
            columnSpacing: page.gap
            rowSpacing: page.gap
            Repeater {
                id: transfers
                model: 2
                delegate: ReadingsPanel {
                    id: transfer
                    required property int index
                    readonly property bool disk: index === 0
                    readonly property string incoming: disk ? "readRate" : "rxRate"
                    readonly property string outgoing: disk ? "writeRate" : "txRate"
                    // Use the same vertical scale for a pair so their heights are comparable.
                    readonly property real peak: Math.max(-1, ...(page.history[incoming] || []),
                                                          ...(page.history[outgoing] || []))
                    Layout.fillHeight: true
                    RowLayout {
                        spacing: 8
                        Pixel {
                            kind: transfer.disk ? "disk" : "net"
                            Layout.preferredWidth: page.t + 4
                            Layout.preferredHeight: page.t + 4
                        }
                        Ink {
                            Layout.fillWidth: true
                            text: transfer.disk ? qsTr("Physical disks") : qsTr("Network")
                            font.bold: true
                            color: page.p.bright
                        }
                        Ink {
                            color: page.p.soft
                            text: qsTr("%1 s peak %2").arg((page.history[transfer.incoming] || []).length).arg(F.bytes(transfer.peak, true))
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: page.gap
                        Repeater {
                            model: 2
                            delegate: ColumnLayout {
                                id: direction
                                required property int index
                                readonly property string key: index ? transfer.outgoing : transfer.incoming
                                readonly property color accent: index ? page.p.mint : page.p.gold
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                spacing: 3
                                Ink {
                                    Layout.fillWidth: true
                                    text: transfer.disk ? (direction.index ? qsTr("Write") : qsTr("Read"))
                                                        : (direction.index ? qsTr("↑ Upload") : qsTr("↓ Download"))
                                    color: direction.accent
                                }
                                Ink {
                                    Layout.fillWidth: true
                                    text: F.bytes(page.m[direction.key], true)
                                    font.bold: true
                                    color: page.p.bright
                                }
                                Pixel {
                                    objectName: direction.key + "Plot"
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: page.chart
                                    kind: "plot"
                                    ink: direction.accent
                                    samples: page.history[direction.key] || []
                                    scaleMax: transfer.peak
                                }
                            }
                        }
                    }
                }
            }
        }
        DeviceTable { disk: true }
        DeviceTable { disk: false }
    }
}
