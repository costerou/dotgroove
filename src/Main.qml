import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "Format.js" as F

ApplicationWindow {
    id: win
    width: 1180
    height: 920
    minimumWidth: 600
    minimumHeight: 460
    property bool dropdown: false
    property int revealOffset: 0
    visible: !dropdown
    onVisibleChanged: if (dropdown && visible) reveal.restart()
    NumberAnimation {
        id: reveal
        target: win
        property: "revealOffset"
        from: -win.height
        to: 0
        duration: 165
        easing.type: Easing.OutCubic
    }
    title: qsTr("System Monitor")
    color: dropdown ? "transparent" : p.bg
    background: Rectangle {
        visible: win.dropdown
        color: win.p.bg
        border.color: win.p.lit
        radius: theme.radius
        transform: Translate { y: win.revealOffset }
    }
    font.family: "monospace"
    font.pixelSize: t

    readonly property var p: appearance.palette
    readonly property int mode: appearance.layout
    readonly property int t: appearance.textSize
    readonly property bool rightToLeft: Qt.locale(translator.language).textDirection === Qt.RightToLeft
    readonly property int margin: Math.round(Math.max(12, Math.min(t * 2, width * 0.022)))
    readonly property bool narrow: frame.width < 48 * t
    readonly property bool shortWindow: height < t * 39
    readonly property var pages: [qsTr("Overview"), qsTr("Sensors"), qsTr("Processes"), qsTr("Resources")]
    readonly property bool typing: page === 2 && processes.typing
    readonly property bool plainKey: !typing && !help.visible && !menu.visible
    readonly property var scrollPage: [overviewPage, sensors, null, resourcesPage][page]
    property int page: 0

    Material.theme: p.light ? Material.Light : Material.Dark
    Material.accent: p.lit
    Material.background: p.bg
    Material.foreground: p.fg

    function go(index) {
        if (typing)
            processes.clearSearchFocus()
        page = index
    }
    function toggleMenu() {
        if (menu.visible)
            menu.close()
        else
            menu.open()
    }

    function scroll(distance) {
        const panel = scrollPage
        if (!panel)
            return
        panel.cancelFlick()
        panel.contentY = Math.max(0, Math.min(panel.contentHeight - panel.height,
                                              panel.contentY + distance * panel.height))
    }

    Shortcut { sequence: "1"; enabled: win.plainKey; onActivated: win.go(0) }
    Shortcut { sequence: "2"; enabled: win.plainKey; onActivated: win.go(1) }
    Shortcut { sequence: "3"; enabled: win.plainKey; onActivated: win.go(2) }
    Shortcut { sequence: "4"; enabled: win.plainKey; onActivated: win.go(3) }
    Shortcut { sequence: "PgDown"; enabled: win.plainKey && !!win.scrollPage; onActivated: win.scroll(0.84) }
    Shortcut { sequence: "PgUp"; enabled: win.plainKey && !!win.scrollPage; onActivated: win.scroll(-0.84) }
    Shortcut { sequence: "End"; enabled: win.plainKey && !!win.scrollPage; onActivated: win.scroll(Infinity) }
    Shortcut { sequence: "Home"; enabled: win.plainKey && !!win.scrollPage; onActivated: win.scroll(-Infinity) }
    Shortcut { sequence: "Space"; enabled: win.plainKey; onActivated: backend.paused = !backend.paused }
    Shortcut { sequence: "Q"; enabled: win.plainKey; onActivated: win.close() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: win.close() }
    Shortcut { sequence: "Ctrl+W"; onActivated: win.close() }
    Shortcut { sequence: "T"; enabled: !win.typing && !help.visible; onActivated: win.toggleMenu() }
    Shortcut { sequence: "Ctrl+1"; onActivated: appearance.layout = 0 }
    Shortcut { sequence: "Ctrl+2"; onActivated: appearance.layout = 1 }
    Shortcut { sequence: "Ctrl+3"; onActivated: appearance.layout = 2 }
    Shortcut { sequence: "Ctrl+="; onActivated: appearance.adjustText(1) }
    Shortcut { sequence: "Ctrl++"; onActivated: appearance.adjustText(1) }
    Shortcut { sequence: "Ctrl+-"; onActivated: appearance.adjustText(-1) }
    Shortcut { sequence: "Ctrl+0"; onActivated: appearance.adjustText(0) }
    Shortcut { sequence: "Ctrl+F"; enabled: !menu.visible && !help.visible; onActivated: { win.go(2); processes.focusSearch() } }
    Shortcut {
        sequence: "Escape"
        enabled: (win.typing || win.dropdown) && !menu.visible && !help.visible
        onActivated: {
            if (win.typing) processes.clearSearchFocus()
            else win.close()
        }
    }
    Shortcut { sequence: "?"; enabled: !win.typing && !menu.visible; onActivated: help.visible ? help.close() : help.open() }
    Shortcut { sequence: "F1"; enabled: !menu.visible; onActivated: help.visible ? help.close() : help.open() }

    Item {
        id: frame
        transform: Translate { y: win.revealOffset }
        width: Math.min(win.width - 2 * win.margin, Math.max(1540, win.t * 92))
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0
            Item {
                id: heading
                Layout.fillWidth: true
                Layout.preferredHeight: win.shortWindow ? Math.round(win.t * 3.2) + 14 :
                                        Math.round(Math.max(84, win.t * 4.6, Math.min(132, win.height * .116)))
                Pixel {
                    visible: sphere.visible
                    anchors.bottom: parent.bottom
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.horizontalCenterOffset: win.narrow ? 0 : win.t
                    kind: "edge"
                    ink: win.p.accent
                    width: parent.width * (win.narrow ? .28 : .36)
                    height: Math.floor(parent.height * .34)
                    opacity: .75
                }
                Pixel {
                    id: sphere
                    objectName: "sphere"
                    kind: "sphere"
                    ink: win.p.sun
                    anchors.bottom: parent.bottom
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.horizontalCenterOffset: win.narrow ? 0 : win.t
                    width: Math.min(parent.width * .4, parent.height * 2.35)
                    height: Math.min(parent.height - 4, width / 2.25)
                    dotSize: height > 110 ? 2.6 : 2
                    visible: parent.width > win.t * 39 && actions.width + width / 2 + win.t * 2 < parent.width / 2
                }
                ColumnLayout {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    width: sphere.visible ? parent.width * .33 : parent.width - actions.width - win.t
                    spacing: win.shortWindow ? 2 : 5
                    Ink {
                        objectName: "windowTitle"
                        Layout.fillWidth: true
                        text: win.title
                        font.bold: true
                        font.pixelSize: Math.round(win.t * (win.shortWindow ? 1.48 : 1.92))
                        font.letterSpacing: -.55
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: win.t
                        color: win.p.bright
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Rectangle {
                            implicitWidth: 7
                            implicitHeight: 7
                            color: backend.paused ? win.p.warning : win.p.mint
                        }
                        Ink {
                            objectName: "liveStatus"
                            Layout.fillWidth: true
                            text: (backend.paused ? qsTr("Paused") : backend.ready ? qsTr("Live") : qsTr("Starting…"))
                                  + " · " + (appearance.name || qsTr("Desktop"))
                            color: backend.paused ? win.p.warning : win.p.soft
                            font.pixelSize: Math.max(13, win.t - 1)
                        }
                    }
                }
                Row {
                    id: actions
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: win.shortWindow ? 3 : 7
                    readonly property bool compact: heading.width < win.t * 61
                    readonly property int extent: win.t + 24
                    Press {
                        objectName: "pauseButton"
                        height: actions.extent
                        text: actions.compact ? "" : backend.paused ? qsTr("Resume") : qsTr("Pause")
                        hint: qsTr("Pause or resume readings") + "  ·  Space"
                        iconName: backend.paused ? "play" : "pause"
                        ink: backend.paused ? win.p.warning : win.p.fg
                        onClicked: backend.paused = !backend.paused
                    }
                    Press {
                        id: themesButton
                        objectName: "themesButton"
                        height: actions.extent
                        text: qsTr("Themes") + "  ▾"
                        hint: "T"
                        iconName: actions.compact ? "" : "paint"
                        strong: true
                        filled: true
                        outline: true
                        boxRadius: win.mode === 1 ? height / 2 : theme.radius
                        ink: win.p.lit
                        sidePadding: actions.compact ? 9 : win.t
                        family: appearance.menuFont
                        onClicked: win.toggleMenu()
                    }
                    Press {
                        objectName: "helpButton"
                        height: actions.extent
                        width: height
                        text: "?"
                        strong: true
                        sidePadding: 4
                        hint: qsTr("Keyboard shortcuts")
                        onClicked: help.open()
                    }
                    Press {
                        objectName: "closeDropdown"
                        height: actions.extent
                        width: height
                        visible: win.dropdown
                        iconName: "close"
                        hint: qsTr("Close")
                        onClicked: win.close()
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: win.p.line }
            RowLayout {
                id: tabs
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: win.t + (win.shortWindow ? 25 : 36)
                spacing: win.narrow ? 2 : 6
                Repeater {
                    model: win.pages
                    delegate: Press {
                        id: tab
                        required property int index
                        required property string modelData
                        objectName: "tab" + index
                        text: modelData
                        selected: win.page === index
                        ink: selected ? (win.mode === 1 ? win.p.bg : win.p.lit) : win.p.soft
                        sidePadding: win.narrow ? 5 : win.t
                        Layout.minimumWidth: 0
                        Layout.fillHeight: win.mode === 0
                        Layout.fillWidth: win.narrow
                        onClicked: win.go(index)
                        background: Rectangle {
                            radius: win.mode === 1 ? height / 2 : 0
                            color: tab.selected && win.mode === 1 ? win.p.lit :
                                    tab.hovered || tab.visualFocus || (tab.selected && win.mode === 2) ? win.p.selection : "transparent"
                            Rectangle {
                                visible: tab.selected && win.mode !== 1
                                width: win.mode === 2 ? 3 : parent.width
                                height: win.mode === 2 ? parent.height : 2
                                anchors.bottom: parent.bottom
                                color: win.p.lit
                            }
                        }
                    }
                }
                Item { Layout.fillWidth: true; visible: !win.narrow }
                Press {
                    objectName: "alerts"
                    visible: backend.alertCount > 0
                    text: win.narrow ? String(backend.alertCount) : qsTr("Alerts · %1").arg(backend.alertCount)
                    iconName: "warn"
                    ink: F.levelColor(win.p, backend.highestLevel, win.p.mint)
                    strong: true
                    sidePadding: win.narrow ? 4 : 10
                    onClicked: {
                        win.go(backend.alertPage)
                        if (win.page === 1) Qt.callLater(() => sensors.jumpToAlert())
                        else Qt.callLater(() => resourcesPage.jumpToAlert())
                    }
                }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: win.p.line }

            StackLayout {
                id: body
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 0
                Layout.minimumHeight: 0
                Layout.topMargin: win.shortWindow ? 8 : win.t
                currentIndex: win.page
                Overview {
                    id: overviewPage
                    objectName: "overview"
                    onShowPage: index => win.go(index)
                    onShowResource: metric => {
                        win.go(3)
                        Qt.callLater(() => resourcesPage.jumpTo(metric))
                    }
                }
                Sensors { id: sensors; objectName: "sensors" }
                Processes { id: processes; objectName: "processes" }
                Resources { id: resourcesPage }
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: win.p.line }
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: win.t + 22
                spacing: 12
                Ink {
                    Layout.fillWidth: true
                    text: appearance.saveFailed ? qsTr("Could not save preferences") :
                            backend.paused ? qsTr("Paused") : qsTr("History · %1 s").arg((backend.history.cpu || []).length)
                    color: appearance.saveFailed ? win.p.critical : backend.paused ? win.p.warning : win.p.soft
                    font.pixelSize: Math.max(13, win.t - 1)
                }
                Ink {
                    visible: !win.narrow
                    text: qsTr("Uptime %1").arg(F.uptime(backend.metrics.uptime))
                    color: win.p.soft
                    font.pixelSize: Math.max(13, win.t - 1)
                }
                Ink {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignRight
                    text: backend.ready ? qsTr("Updated %1").arg(Qt.locale().toString(backend.asOf, "HH:mm:ss")) : qsTr("Reading sensors…")
                    color: win.p.soft
                    font.pixelSize: Math.max(13, win.t - 1)
                }
            }
        }
    }

    ThemeMenu {
        id: menu
        rtl: win.rightToLeft
        width: Math.min(win.width - 24, Math.max(398, win.t * 28))
        height: Math.min(win.height - 24, Math.max(672, win.t * 46))
        x: Math.round(win.rightToLeft ? frame.x : frame.x + frame.width - width)
        y: Math.max(12, Math.min(win.height - height - 12, heading.y + (heading.height + themesButton.height) / 2))
    }
    Popup {
        id: help
        objectName: "help"
        popupType: Popup.Item
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        width: Math.min(win.width - 30, win.t * 38)
        height: Math.min(win.height - 30, shortcuts.implicitHeight + 36)
        padding: 18
        Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.28) }
        background: Rectangle { color: win.p.surface; border.color: win.p.lit; radius: theme.radius }
        contentItem: Flickable {
            clip: true
            contentHeight: shortcuts.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            ColumnLayout {
                id: shortcuts
                width: parent.width - 6
                spacing: 10
                LayoutMirroring.enabled: win.rightToLeft
                LayoutMirroring.childrenInherit: true
                RowLayout {
                    Ink {
                        Layout.fillWidth: true
                        text: qsTr("Keyboard shortcuts")
                        font.bold: true
                        font.pixelSize: win.t + 3
                    }
                    Press {
                        iconName: "close"
                        onClicked: help.close()
                        hint: qsTr("Close")
                    }
                }
                Repeater {
                    model: [
                        ["1 – 4", qsTr("Switch pages")],
                        ["PgUp / Dn", qsTr("Scroll readings")],
                        ["Space", qsTr("Pause or resume readings")],
                        ["T", qsTr("Choose layout and theme")],
                        ["Ctrl+1 – 3", "Horizon · Orbit · Vector"],
                        ["Ctrl+F", qsTr("Find a process")],
                        ["Ctrl+− / +", qsTr("Change text size")],
                        ["Ctrl+0", qsTr("Reset text size")],
                        ["? / F1", qsTr("Keyboard shortcuts")],
                        ["Esc", qsTr("Close the menu or leave search")],
                        ["Q / Ctrl+Q", qsTr("Quit")]
                    ]
                    delegate: RowLayout {
                        required property var modelData
                        spacing: 14
                        Ink {
                            Layout.preferredWidth: win.t * 9
                            text: modelData[0]
                            font.bold: true
                            color: win.p.lit
                        }
                        Ink {
                            Layout.fillWidth: true
                            text: modelData[1]
                            wrapMode: Text.Wrap
                            maximumLineCount: 3
                        }
                    }
                }
            }
        }
    }
}
