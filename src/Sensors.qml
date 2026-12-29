import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Format.js" as F

Flickable {
    id: page
    readonly property var p: appearance.palette
    readonly property int t: appearance.textSize
    readonly property bool narrow: width < 60 * t
    readonly property bool tiny: width < 40 * t
    readonly property int pad: Math.round(t * 0.9)
    readonly property int column: Math.round(t * 10)
    readonly property int valueColumn: Math.round(t * 6)
    contentWidth: width
    contentHeight: table.implicitHeight
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

    function jumpToAlert() {
        cancelFlick()
        // A sensor can appear in the same frame that the user clicks Alerts.
        table.ensurePolished()
        const index = backend.fans.findIndex(fan => fan.alarm)
        const fan = index >= 0 ? fanRows.itemAt(index) : null
        contentY = !backend.sensors[0]?.level && fan ?
              Math.max(0, Math.min(contentHeight - height, fan.y - page.pad * 4)) : 0
    }

    ColumnLayout {
        id: table
        width: page.width - (page.contentHeight > page.height ? 12 : 0)
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: page.pad
            Layout.rightMargin: page.pad
            Layout.preferredHeight: page.t * 2.7
            spacing: 8
            Ink { Layout.fillWidth: true; font.bold: true; text: qsTr("Component") }
            Ink { Layout.preferredWidth: page.valueColumn; text: qsTr("Current"); horizontalAlignment: Text.AlignRight }
            Ink { visible: !page.narrow; Layout.preferredWidth: page.column; text: qsTr("Warning"); horizontalAlignment: Text.AlignRight }
            Ink { visible: !page.narrow; Layout.preferredWidth: page.column; text: qsTr("Limit"); horizontalAlignment: Text.AlignRight }
            Ink { Layout.preferredWidth: page.column * .75; text: qsTr("Status"); horizontalAlignment: Text.AlignRight }
        }
        Ink {
            visible: backend.sensors.length === 0
            Layout.fillWidth: true
            Layout.margins: page.pad
            text: backend.ready ? qsTr("No readable temperature sensors") : qsTr("Reading sensors…")
            color: page.p.soft
        }
        Repeater {
            model: backend.sensors.length
            delegate: Rectangle {
                id: row
                required property int index
                readonly property var s: backend.sensors[index] || ({label: "", value: 0, level: 0})
                readonly property color statusColor: F.levelColor(page.p, s.level, s.crit || s.max ? page.p.mint : page.p.soft)
                Layout.fillWidth: true
                implicitHeight: details.implicitHeight + page.pad * 1.4
                color: F.levelBackground(page.p, s.level, index % 2 ? page.p.bg : page.p.surface)
                ColumnLayout {
                    id: details
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: page.pad
                    spacing: 5
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            Layout.preferredWidth: 1
                            spacing: 3
                            Ink {
                                Layout.fillWidth: true
                                font.bold: true
                                color: row.s.level ? row.statusColor : page.p.bright
                                text: F.sensorName(row.s)
                            }
                            Ink {
                                Layout.fillWidth: true
                                color: page.p.soft
                                font.pixelSize: Math.max(13, page.t - 1)
                                text: (row.s.device || "") + (row.s.label !== F.sensorName(row.s) ? " · " + row.s.label : "")
                                maximumLineCount: page.tiny ? 3 : 2
                                wrapMode: Text.Wrap
                            }
                        }
                        Ink {
                            objectName: "temperature" + row.index
                            Layout.preferredWidth: page.valueColumn
                            text: F.temperature(row.s.value)
                            font.bold: true
                            horizontalAlignment: Text.AlignRight
                            color: row.s.level ? row.statusColor : page.p.bright
                        }
                        Repeater {
                            model: 2
                            delegate: ColumnLayout {
                                required property int index
                                readonly property bool critical: index === 1
                                visible: !page.narrow
                                Layout.fillWidth: false
                                Layout.minimumWidth: page.column
                                Layout.maximumWidth: page.column
                                Layout.preferredWidth: page.column
                                spacing: 3
                                Ink {
                                    Layout.fillWidth: true
                                    text: F.limit(critical ? row.s.crit : row.s.max)
                                    horizontalAlignment: Text.AlignRight
                                }
                                Ink {
                                    Layout.fillWidth: true
                                    text: F.source(critical ? row.s.critSource : row.s.maxSource)
                                    color: page.p.soft
                                    horizontalAlignment: Text.AlignRight
                                    font.pixelSize: Math.max(13, page.t - 1)
                                }
                            }
                        }
                        Ink {
                            objectName: "sensorStatus" + row.index
                            Layout.preferredWidth: page.column * .75
                            text: F.statusText(row.s)
                            font.bold: row.s.level > 0
                            horizontalAlignment: Text.AlignRight
                            color: row.statusColor
                        }
                    }
                    Ink {
                        visible: page.narrow
                        Layout.fillWidth: true
                        text: qsTr("Warning %1 (%2) · Limit %3 (%4)").arg(F.limit(row.s.max)).arg(F.source(row.s.maxSource))
                              .arg(F.limit(row.s.crit)).arg(F.source(row.s.critSource))
                        font.pixelSize: Math.max(13, page.t - 1)
                        color: page.p.soft
                        maximumLineCount: 3
                        wrapMode: Text.Wrap
                    }
                    Ink {
                        visible: row.s.lowWarn !== undefined || row.s.lowCrit !== undefined
                        Layout.fillWidth: true
                        text: qsTr("Driver minimum") + "  " + [
                            row.s.lowWarn !== undefined ? qsTr("Warning %1").arg(F.threshold(row.s.lowWarn)) : "",
                            row.s.lowCrit !== undefined ? qsTr("Limit %1").arg(F.threshold(row.s.lowCrit)) : ""
                        ].filter(Boolean).join(" · ")
                        font.pixelSize: Math.max(13, page.t - 1)
                        color: row.s.low ? row.statusColor : page.p.soft
                        maximumLineCount: 3
                        wrapMode: Text.Wrap
                    }
                }
            }
        }
        Ink {
            visible: backend.fans.length > 0
            Layout.margins: page.pad
            font.bold: true
            text: qsTr("Fans")
        }
        Repeater {
            id: fanRows
            model: backend.fans.length
            delegate: Rectangle {
                required property int index
                readonly property var fan: backend.fans[index] || ({})
                Layout.fillWidth: true
                implicitHeight: page.t * 3.2
                color: fan.alarm ? page.p.warningBg : page.p.surface
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: page.pad
                    anchors.rightMargin: page.pad
                    spacing: 2 * page.pad
                    Ink { Layout.fillWidth: true; text: (fan.device || "") + " · " + (fan.label || "") }
                    Ink {
                        text: fan.rpm >= 0 ? F.number(fan.rpm) + " RPM" : qsTr("Unavailable")
                        color: fan.alarm ? page.p.warning : page.p.bright
                    }
                    Ink {
                        visible: fan.alarm || (fan.max > 0 && !page.narrow)
                        text: fan.fault ? qsTr("Fault") : fan.alarm ? qsTr("Alarm") : qsTr("Max %1 RPM").arg(F.number(fan.max))
                        color: fan.alarm ? page.p.warning : page.p.soft
                    }
                }
            }
        }
        Ink {
            Layout.fillWidth: true
            Layout.margins: page.pad
            wrapMode: Text.Wrap
            maximumLineCount: 8
            text: qsTr("Warnings use driver thresholds when available. Estimates are early warnings. A missing limit means the sensor reports no reliable upper bound.")
            color: page.p.soft
            font.pixelSize: Math.max(13, page.t - 1)
        }
    }
}
