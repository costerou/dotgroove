import QtQuick
import Quickshell
import qs.Ui
import qs.Commons as Commons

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

    // U+E900 is a brand mark in the shell's own icon asset.
    FontLoader {
        id: mark
        source: Commons.Util.fileUrl((Quickshell.env("OMARCHY_PATH") || "/usr/share/omarchy")
                                     + "/default/fonts/omarchy/omarchy.ttf")
    }

    BarIconButton {
        id: button
        objectName: "systemMonitorLauncher"
        anchors.fill: parent
        bar: launcher.bar
        text: "\ue900"
        fontFamily: mark.name
        foreground: tooltipHovered ? launcher.pulse.colors.bright : launcher.pulse.colors.lit
        fixedWidth: launcher.vertical ? launcher.barSize : slotSize + Commons.Style.spacing.xxl
        fixedHeight: launcher.vertical ? slotSize + Commons.Style.spacing.md : launcher.barSize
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
            height: Commons.Style.bar.iconCanvas
            width: 1
            color: Commons.Util.alpha(launcher.pulse.ink, 0.18)
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }
}
