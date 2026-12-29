import QtQuick
import Quickshell
import qs.Ui

BarWidget {
    id: launcher
    required property var pulse
    moduleName: "omarchy.menu"
    implicitWidth: button.implicitWidth
    implicitHeight: button.implicitHeight

    function open() {
        const window = launcher.QsWindow.window
        launcher.pulse.openMonitor(window && window.screen ? window.screen.name : "")
    }

    BarIconButton {
        id: button
        objectName: "systemMonitorLauncher"
        anchors.fill: parent
        bar: launcher.bar
        text: "\ue900"
        fontFamily: "omarchy"
        foreground: tooltipHovered ? launcher.pulse.colors.bright : launcher.pulse.colors.lit
        fixedWidth: launcher.vertical ? launcher.barSize : launcher.pulse.labelSize + 24
        fixedHeight: launcher.vertical ? 34 : launcher.barSize
        tooltipText: launcher.pulse.message("launcher")
        Accessible.role: Accessible.Button
        Accessible.name: tooltipText.split("\n")[0]
        Accessible.onPressAction: launcher.open()
        onPressed: function(mouseButton) {
            if (mouseButton === Qt.LeftButton) {
                launcher.open()
            } else if (mouseButton === Qt.RightButton) {
                launcher.bar.run("xdg-terminal-exec")
            } else if (mouseButton === Qt.MiddleButton) {
                launcher.bar.run("omarchy-shell shell toggle omarchy.menu '{\"menu\":\"root\"}'")
            }
        }
        Rectangle {
            visible: !launcher.vertical
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            height: launcher.pulse.labelSize + 3
            width: 1
            color: launcher.pulse.colors.line
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }
}
