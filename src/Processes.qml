pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Format.js" as F

Item {
    id: page
    readonly property bool typing: visible && search.activeFocus
    readonly property var table: backend.processes
    readonly property var p: appearance.palette
    readonly property int t: appearance.textSize
    readonly property int pad: Math.round(t * .8)
    readonly property int gap: Math.round(t * .85)
    readonly property int rowHeight: Math.round(t * 2.25)
    readonly property bool shortPage: height < 14 * t
    readonly property bool withUser: width >= 54 * t
    readonly property bool withMeter: width >= 39 * t
    readonly property int meterWidth: Math.round(Math.min(width * .22, t * 22))
    readonly property int userWidth: Math.round(t * 8.5)
    readonly property int pidWidth: Math.round(t * 4.6)
    readonly property int cpuWidth: Math.round(t * 5.3)
    readonly property int memoryWidth: Math.round(t * 6.1)
    property var selected: null

    function focusSearch() {
        search.forceActiveFocus(Qt.ShortcutFocusReason)
        search.selectAll()
    }

    function clearSearchFocus() {
        if (search.activeFocus)
            list.forceActiveFocus(Qt.OtherFocusReason)
    }

    // Linux can reuse the PID after exit, even for a command of the same name.
    function isSelected(row) {
        return !!selected && selected.pid === row.pid && selected.startTime === row.startTime
    }

    function toggleDetails(row) {
        selected = isSelected(row) ? null : row
    }

    // A refresh can reorder the list. Keep details tied to the process,
    // even when the selected row is no longer in the visible part of it.
    function refreshDetails() {
        if (!selected)
            return
        for (let i = 0; i < table.count; ++i) {
            const row = table.data(table.index(i, 0), Qt.UserRole)
            if (isSelected(row)) {
                selected = row
                return
            }
        }
        selected = null
    }

    function cpuText(n) {
        return F.valid(n) ? F.number(n, 1) + "%" : "—"
    }

    function stateText(state) {
        switch (state) {
        case "R": return qsTr("Running")
        case "S": return qsTr("Sleeping")
        case "D": return qsTr("Waiting for I/O")
        case "I": return qsTr("Idle")
        case "T": return qsTr("Stopped")
        case "t": return qsTr("Tracing stop")
        case "Z": return qsTr("Zombie")
        case "X": return qsTr("Dead")
        default: return state || "—"
        }
    }

    onVisibleChanged: {
        if (visible)
            refreshDetails()
        else
            search.focus = false
    }
    Connections {
        target: backend
        enabled: page.visible && !!page.selected
        function onUpdated() { page.refreshDetails() }
    }

    component Heading: AbstractButton {
        id: heading
        required property string field
        property bool numeric: true
        readonly property bool sorted: page.table.sortKey === field
        objectName: "sort_" + field
        focusPolicy: Qt.TabFocus
        hoverEnabled: true
        Layout.fillHeight: true
        Accessible.name: qsTr("Sort by %1").arg(text)
        onClicked: {
            page.clearSearchFocus()
            page.table.orderBy(field)
            list.positionViewAtBeginning()
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        background: Rectangle {
            color: heading.hovered || heading.visualFocus ? page.p.selection : "transparent"
            radius: theme.radius
        }
        contentItem: Ink {
            text: heading.text + (heading.sorted ? (page.table.descending ? " ↓" : " ↑") : "")
            horizontalAlignment: heading.numeric ? Text.AlignRight : Text.AlignLeft
            color: heading.sorted ? page.p.lit : page.p.fg
            font.bold: true
        }
    }

    // Process names are arbitrary text, including strings that look like
    // markup. Even the hover text must render them literally.
    component DetailText: Ink {
        id: raw
        Layout.fillWidth: true
        hintWhenClipped: false
        HoverHandler { id: hover; enabled: raw.truncated }
        ToolTip {
            visible: hover.hovered && raw.truncated
            delay: 350
            contentItem: Ink {
                text: raw.text
                hintWhenClipped: false
            }
            background: Rectangle {
                color: page.p.surface
                border.color: page.p.line
                radius: theme.radius
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.bottomMargin: page.shortPage ? 3 : Math.round(page.t * .4)
            spacing: page.pad
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: page.t + 20
                color: page.p.surface
                border.color: page.typing ? page.p.lit : page.p.line
                radius: theme.radius
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: page.pad
                    anchors.rightMargin: 3
                    spacing: 5
                    TextInput {
                        id: search
                        objectName: "processSearch"
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.fillHeight: true
                        activeFocusOnTab: true
                        verticalAlignment: TextInput.AlignVCenter
                        clip: true
                        color: page.p.bright
                        selectionColor: page.p.lit
                        selectedTextColor: page.p.bg
                        font.family: "monospace"
                        font.pixelSize: page.t
                        selectByMouse: true
                        Accessible.name: prompt.text
                        Ink {
                            id: prompt
                            anchors.fill: parent
                            visible: !search.text.length && !search.preeditText.length
                            text: qsTr("Filter by name, user or PID")
                            color: page.p.soft
                        }
                        text: page.table.filter
                        onTextChanged: {
                            if (text.trim() !== page.table.filter) {
                                page.selected = null
                                page.table.filter = text
                                list.positionViewAtBeginning()
                            }
                        }
                        onAccepted: page.clearSearchFocus()
                        Keys.onDownPressed: {
                            page.clearSearchFocus()
                            list.currentIndex = list.count ? 0 : -1
                        }
                    }
                    Press {
                        objectName: "processSearchAction"
                        visible: search.text.length > 0 || page.withMeter
                        Layout.preferredHeight: page.t + 14
                        sidePadding: 7
                        ink: page.p.soft
                        text: search.text.length ? "" : "Ctrl+F"
                        iconName: search.text.length ? "close" : ""
                        hint: search.text.length ? qsTr("Clear filter") : qsTr("Find a process")
                        onClicked: {
                            search.clear()
                            page.focusSearch()
                        }
                    }
                }
            }
            Ink {
                text: (page.withMeter ? qsTr("Processes") + "  " : "") + F.number(page.table.count)
                      + (page.table.filter ? " / " + F.number(backend.metrics.processCount) : "")
                color: page.p.soft
                Layout.rightMargin: page.pad
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: false
            Layout.leftMargin: page.pad
            Layout.rightMargin: page.pad + 12
            Layout.preferredHeight: page.t + (page.shortPage ? 12 : 18)
            spacing: page.gap
            Heading { field: "name"; text: qsTr("Process"); numeric: false; Layout.fillWidth: true; Layout.minimumWidth: 0 }
            Heading { visible: page.withUser; field: "user"; text: qsTr("User"); numeric: false; Layout.preferredWidth: page.userWidth }
            Ink {
                visible: page.withMeter
                Layout.preferredWidth: page.meterWidth
                text: qsTr("Activity")
                font.bold: true
            }
            Heading { field: "pid"; text: qsTr("PID"); Layout.preferredWidth: page.pidWidth }
            Heading { field: "cpu"; text: qsTr("CPU"); Layout.preferredWidth: page.cpuWidth }
            Heading { field: "memory"; text: qsTr("Memory"); Layout.preferredWidth: page.memoryWidth }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: page.p.line }

        ListView {
            id: list
            objectName: "processList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 0
            model: page.table
            clip: true
            reuseItems: true
            activeFocusOnTab: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
            function showCurrent() {
                if (currentIndex >= 0)
                    page.toggleDetails(page.table.data(page.table.index(currentIndex, 0), Qt.UserRole))
            }
            Keys.onReturnPressed: showCurrent()
            Keys.onEnterPressed: showCurrent()
            delegate: AbstractButton {
                id: row
                required property var reading
                required property int index
                readonly property bool chosen: page.isSelected(reading)
                width: list.width - 12
                height: page.rowHeight
                leftPadding: page.pad
                rightPadding: page.pad
                hoverEnabled: true
                focusPolicy: Qt.NoFocus
                Accessible.name: reading.name + " " + reading.pid + " " + page.cpuText(reading.cpu) + " " + F.bytes(reading.memory)
                onClicked: {
                    page.clearSearchFocus()
                    list.currentIndex = index
                    page.toggleDetails(reading)
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                background: Rectangle {
                    color: row.chosen || row.hovered || (row.ListView.isCurrentItem && list.activeFocus)
                           ? page.p.selection : row.index % 2 ? page.p.surface : page.p.bg
                    Rectangle {
                        visible: row.chosen
                        width: 3
                        height: parent.height
                        color: page.p.lit
                    }
                }
                contentItem: RowLayout {
                    spacing: page.gap
                    Ink {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        text: row.reading.name || "—"
                        color: row.chosen ? page.p.lit : page.p.bright
                        hintWhenClipped: false
                    }
                    Ink {
                        visible: page.withUser
                        Layout.preferredWidth: page.userWidth
                        text: row.reading.user || "—"
                        color: page.p.soft
                        hintWhenClipped: false
                    }
                    Pixel {
                        visible: page.withMeter
                        Layout.preferredWidth: page.meterWidth
                        Layout.preferredHeight: Math.max(12, page.t - 1)
                        kind: "meter"
                        value: row.reading.cpu
                        opacity: F.valid(value) ? 1 : 0
                    }
                    Ink {
                        Layout.preferredWidth: page.pidWidth
                        text: String(row.reading.pid)
                        horizontalAlignment: Text.AlignRight
                        color: page.p.soft
                    }
                    Ink {
                        Layout.preferredWidth: page.cpuWidth
                        text: page.cpuText(row.reading.cpu)
                        horizontalAlignment: Text.AlignRight
                        color: row.reading.cpu > 0 ? page.p.lit : page.p.fg
                        font.bold: row.reading.cpu > 0
                    }
                    Ink {
                        Layout.preferredWidth: page.memoryWidth
                        text: F.bytes(row.reading.memory)
                        horizontalAlignment: Text.AlignRight
                    }
                }
            }

            Ink {
                anchors.centerIn: parent
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                visible: list.count === 0
                color: page.p.soft
                text: !backend.ready ? qsTr("Reading processes…")
                      : page.table.filter ? qsTr("No matching processes") : qsTr("No readable processes")
            }
        }

        RowLayout {
            visible: !page.selected && page.height >= 13 * page.t
            Layout.fillWidth: true
            Layout.topMargin: page.pad
            Ink { Layout.fillWidth: true; text: qsTr("100% CPU is one logical core."); color: page.p.soft }
            Ink { visible: page.withMeter; text: qsTr("Select a process for details"); color: page.p.soft }
        }

        Rectangle {
            id: details
            objectName: "processDetails"
            readonly property var entry: page.selected || ({})
            visible: !!page.selected
            Layout.fillWidth: true
            Layout.topMargin: 4
            implicitHeight: info.implicitHeight + (page.shortPage ? 8 : page.pad)
            color: page.p.selection
            radius: theme.radius
            GridLayout {
                id: info
                anchors.left: parent.left
                anchors.leftMargin: page.pad
                anchors.right: closeDetails.left
                anchors.verticalCenter: parent.verticalCenter
                columns: page.width < 46 * page.t ? 2 : 3
                columnSpacing: page.gap
                rowSpacing: page.shortPage ? 1 : 3
                uniformCellWidths: true
                DetailText {
                    text: (details.entry.name || "—") + " · " + (details.entry.pid || "")
                    color: page.p.lit
                    font.bold: true
                    elide: Text.ElideMiddle
                }
                DetailText { text: qsTr("User %1").arg(details.entry.user || "—") }
                Ink { Layout.fillWidth: true; text: page.stateText(details.entry.state) }
                Ink { Layout.fillWidth: true; text: qsTr("Threads %1").arg(F.number(details.entry.threads)) }
                Ink { Layout.fillWidth: true; text: qsTr("Read %1").arg(F.bytes(details.entry.readRate, true)) }
                Ink { Layout.fillWidth: true; text: qsTr("Write %1").arg(F.bytes(details.entry.writeRate, true)) }
            }
            Press {
                id: closeDetails
                objectName: "closeProcessDetails"
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                iconName: "close"
                hint: qsTr("Close")
                onClicked: page.selected = null
            }
        }
    }
}
