import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Format.js" as F

Flickable {
    id: page
    readonly property var p: appearance.palette
    readonly property var m: backend.metrics
    readonly property int mode: appearance.layout
    readonly property int t: appearance.textSize
    readonly property bool tight: width < t * 48
    readonly property int gap: Math.round(t * 0.85)
    readonly property int inset: Math.max(12, t)
    readonly property int columns: width < 35 * t ? 1 : 2
    readonly property bool extras: height > 47 * t && !tight
    readonly property int cardHeight: Math.round(Math.max(8.3 * t, Math.min(16 * t, (height - (extras ? 25 : 21) * t) / 2)))
    readonly property int lineHeight: Math.round(t * 2.98)
    readonly property int diskLevel: m.diskLevel ?? 0
    signal showPage(int index)
    signal showResource(int metric)

    contentHeight: stack.implicitHeight
    contentWidth: width
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
    ColumnLayout {
        id: stack
        width: page.width - (page.contentHeight > page.height ? 12 : 0)
        spacing: page.gap
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: grid.implicitHeight + (page.mode === 0 ? 2 : 0)
            color: page.mode === 0 ? page.p.line : "transparent"
            GridLayout {
                id: grid
                x: page.mode === 0 ? 1 : 0
                y: x
                width: parent.width - 2 * x
                columns: page.columns
                uniformCellWidths: true
                rowSpacing: page.mode === 0 ? 1 : page.gap
                columnSpacing: rowSpacing
                Repeater {
                    model: 4
                    Readout {
                        required property int index
                        objectName: "card" + index
                        metric: index
                        compact: page.cardHeight < 8.6 * page.t
                        Layout.preferredHeight: page.cardHeight
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        onClicked: page.showResource(index)
                    }
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: temps.implicitHeight + 2
            radius: theme.radius
            color: page.mode === 1 ? page.p.surface : page.p.bg
            border.color: page.p.line
            border.width: page.mode === 1 ? 0 : 1
            ColumnLayout {
                id: temps
                x: 1
                y: 1
                width: parent.width - 2
                spacing: 0
                RowLayout {
                    Layout.leftMargin: page.inset
                    Layout.rightMargin: page.inset / 2
                    Layout.preferredHeight: page.lineHeight
                    spacing: 9
                    Pixel { kind: "temp"; Layout.preferredWidth: 18; Layout.preferredHeight: 18 }
                    Ink {
                        Layout.fillWidth: true
                        text: qsTr("Temperatures")
                        font.bold: true
                        color: page.p.bright
                    }
                    Press {
                        objectName: "showSensors"
                        text: qsTr("All sensors →")
                        ink: page.p.lit
                        onClicked: page.showPage(1)
                    }
                }
                Ink {
                    visible: backend.summary.length === 0
                    Layout.leftMargin: page.inset
                    Layout.fillWidth: true
                    Layout.preferredHeight: page.lineHeight
                    text: backend.ready ? qsTr("No readable temperature sensors") : qsTr("Reading sensors…")
                    color: page.p.soft
                }
                Repeater {
                    model: backend.summary.length
                    delegate: AbstractButton {
                        id: row
                        required property int index
                        readonly property var s: backend.summary[index] || ({label: "", value: 0, level: 0})
                        readonly property color stateColor: F.levelColor(page.p, s.level, s.max || s.crit ? page.p.mint : page.p.soft)
                        readonly property real limit: s.low || s.fault ? 0 : s.crit || s.max || 0
                        Layout.fillWidth: true
                        implicitHeight: page.lineHeight
                        leftPadding: page.inset
                        rightPadding: page.inset
                        focusPolicy: Qt.TabFocus
                        hoverEnabled: true
                        Accessible.name: F.sensorName(s) + " " + F.temperature(s.value) + " " + F.state(s)
                        onClicked: page.showPage(1)
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        background: Rectangle {
                            color: F.levelBackground(page.p, row.s.level, row.hovered || row.visualFocus ? page.p.selection : "transparent")
                            Rectangle { width: parent.width; height: 1; color: page.p.line }
                        }
                        contentItem: RowLayout {
                            spacing: page.inset
                            Ink {
                                Layout.preferredWidth: Math.min(row.width * .37, page.t * 24)
                                Layout.fillWidth: page.tight
                                text: F.sensorName(row.s) + (!page.tight && row.limit ? "   " +
                                      (row.s.crit ? qsTr("Limit %1") : qsTr("Warning %1")).arg(F.limit(row.limit)) : "")
                                color: row.s.level ? row.stateColor : page.p.fg
                            }
                            Pixel {
                                visible: !page.tight && row.limit > 0
                                Layout.fillWidth: true
                                Layout.preferredHeight: Math.max(12, page.t - 1)
                                kind: "meter"
                                ink: row.s.level ? row.stateColor : page.p.lit
                                value: 100 * (row.s.value ?? 0) / Math.max(1, row.limit)
                            }
                            Item { Layout.fillWidth: true; visible: !page.tight && row.limit <= 0 }
                            Ink {
                                Layout.preferredWidth: 5.8 * page.t
                                text: F.temperature(row.s.value)
                                font.bold: true
                                horizontalAlignment: Text.AlignRight
                                color: row.s.level ? row.stateColor : page.p.bright
                            }
                            Ink {
                                Layout.preferredWidth: 7.6 * page.t
                                text: F.statusText(row.s)
                                color: row.stateColor
                                font.bold: row.s.level > 0
                                horizontalAlignment: Text.AlignRight
                            }
                        }
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: storage.implicitHeight + 2 * page.inset
            radius: theme.radius
            color: F.levelBackground(page.p, page.diskLevel, page.mode === 1 ? page.p.surface : page.p.bg)
            border.color: page.p.line
            border.width: page.mode === 1 ? 0 : 1
            ColumnLayout {
                id: storage
                anchors.fill: parent
                anchors.margins: page.inset
                spacing: page.gap
                RowLayout {
                    spacing: 10
                    Pixel {
                        kind: page.diskLevel ? "warn" : "disk"
                        ink: F.levelColor(page.p, page.diskLevel, page.p.lit)
                        Layout.preferredWidth: 18
                        Layout.preferredHeight: 18
                    }
                    Ink {
                        text: qsTr("Storage") + "  /"
                        color: F.levelColor(page.p, page.diskLevel, page.p.bright)
                        font.bold: true
                        Layout.fillWidth: page.tight
                    }
                    Pixel {
                        visible: !page.tight
                        kind: "meter"
                        value: page.m.diskPercent ?? -1
                        ink: F.levelColor(page.p, page.diskLevel, page.p.lit)
                        Layout.preferredHeight: Math.max(12, page.t - 1)
                        Layout.fillWidth: true
                        Layout.leftMargin: page.inset
                        Layout.rightMargin: page.inset
                    }
                    Ink {
                        text: F.capacity(page.m.diskUsed, page.m.diskTotal) + "  " + F.percent(page.m.diskPercent)
                        color: F.levelColor(page.p, page.diskLevel, page.p.fg)
                    }
                }
                RowLayout {
                    spacing: 8
                    Ink {
                        Layout.fillWidth: true
                        text: qsTr("Read %1").arg(F.bytes(page.m.readRate, true))
                        color: page.p.soft
                    }
                    Ink {
                        Layout.fillWidth: true
                        text: qsTr("Write %1").arg(F.bytes(page.m.writeRate, true))
                        color: page.p.soft
                        horizontalAlignment: Text.AlignRight
                    }
                }
            }
        }
        RowLayout {
            visible: page.extras
            Layout.fillWidth: true
            spacing: page.gap
            Repeater {
                model: [qsTr("CPU load · 1 / 5 / 15 min"), qsTr("Swap"), qsTr("VRAM")]
                delegate: ColumnLayout {
                    required property int index
                    required property string modelData
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    spacing: 4
                    Ink {
                        text: modelData
                        color: page.p.soft
                        Layout.fillWidth: true
                    }
                    Ink {
                        text: [F.number(page.m.load1, 2) + " / " + F.number(page.m.load5, 2) + " / " + F.number(page.m.load15, 2),
                               F.capacity(page.m.swapUsed, page.m.swapTotal), F.capacity(page.m.gpuUsed, page.m.gpuTotal)][index]
                        color: F.levelColor(page.p, [0, page.m.swapLevel, page.m.vramLevel][index], page.p.bright)
                        Layout.fillWidth: true
                        font.bold: true
                    }
                }
            }
        }
    }
}
