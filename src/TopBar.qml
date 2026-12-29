import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: bar
    required property int page
    required property var pages
    readonly property var p: appearance.palette
    readonly property int mode: appearance.layout
    readonly property int t: appearance.textSize
    readonly property bool compact: width < 50 * t
    readonly property int inset: mode === 0 ? 0 : 9
    readonly property int capsule: mode === 1 ? 21 : Math.min(4, theme.radius)
    implicitHeight: t + 27 + inset
    signal navigate(int index)
    signal themesRequested()
    signal helpRequested()

    component Edge: Pixel {
        kind: "edge"
        anchors.bottom: parent.bottom
        width: parent.width
        height: 8
        dotSize: 1.5
        opacity: 0.65
    }
    component Segment: Rectangle {
        height: bar.height - bar.inset
        anchors.bottom: parent.bottom
        color: bar.mode === 0 ? "transparent" : bar.p.surface
        radius: bar.capsule
        border.width: bar.mode === 0 ? 0 : 1
        border.color: bar.p.line
        Edge {
            visible: bar.mode !== 0
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width - 2 * bar.capsule
            anchors.bottomMargin: 1
        }
    }
    Rectangle {
        visible: bar.mode === 0
        anchors.fill: parent
        color: bar.p.surface
        Edge { anchors.bottomMargin: 1 }
        Rectangle { width: parent.width; height: 1; anchors.bottom: parent.bottom; color: bar.p.accent }
    }
    Segment {
        anchors.left: parent.left
        width: workspaces.implicitWidth + 16
        RowLayout {
            id: workspaces
            anchors.centerIn: parent
            spacing: 1
            AbstractButton {
                id: logo
                objectName: "omarchyLogo"
                Layout.preferredWidth: bar.t + 24
                Layout.preferredHeight: bar.t + 22
                focusPolicy: Qt.TabFocus
                hoverEnabled: true
                Accessible.name: qsTr("Themes")
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Themes")
                ToolTip.delay: 500
                onClicked: bar.themesRequested()
                contentItem: Ink {
                    text: appearance.hasLogo ? "\ue900" : "O"
                    font.family: appearance.hasLogo ? "omarchy" : "monospace"
                    font.pixelSize: bar.t + 9
                    color: logo.hovered || logo.visualFocus ? bar.p.bright : bar.p.lit
                    horizontalAlignment: Text.AlignHCenter
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }
            Rectangle { visible: !bar.compact; implicitWidth: 1; implicitHeight: bar.t + 3; color: bar.p.line }
            Repeater {
                model: bar.compact ? 0 : bar.pages.length
                delegate: Press {
                    id: pageNumber
                    required property int index
                    objectName: "pageKey" + index
                    Layout.preferredWidth: bar.t + 18
                    Layout.preferredHeight: bar.t + 12
                    sidePadding: 0
                    text: String(index + 1)
                    hint: bar.pages[index]
                    selected: bar.page === index
                    onClicked: bar.navigate(index)
                    ink: selected ? (bar.mode === 1 ? bar.p.bg : bar.p.lit) : bar.p.soft
                    background: Rectangle {
                        radius: bar.mode === 1 ? height / 2 : 0
                        color: pageNumber.selected && bar.mode === 1 ? bar.p.lit : pageNumber.selected || pageNumber.hovered || pageNumber.visualFocus ? bar.p.selection : "transparent"
                        Rectangle {
                            visible: pageNumber.selected && bar.mode !== 1
                            anchors.bottom: parent.bottom
                            height: 2
                            width: parent.width
                            color: bar.p.lit
                        }
                    }
                }
            }
        }
    }
    Item {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: bar.mode === 2 ? 0 : bar.inset
        height: bar.height - bar.inset + (bar.mode === 2 ? 4 : 0)
        width: dateText.implicitWidth + (bar.mode === 2 ? 58 : 40)
        Rectangle {
            visible: bar.mode === 1
            anchors.fill: parent
            color: bar.p.surface
            border.color: bar.p.line
            radius: height / 2
        }
        // Four small steps on each edge keep the angled clock on the pixel grid.
        Repeater {
            model: bar.mode === 2 ? 5 : 0
            delegate: Rectangle {
                required property int index
                color: bar.p.selection
                x: index * 4
                y: Math.floor(index * parent.height / 5)
                height: Math.ceil(parent.height / 5)
                width: parent.width - x * 2
            }
        }
        Rectangle {
            visible: bar.mode === 2
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            width: parent.width - 32
            height: 2
            color: bar.p.accent
        }
        Edge {
            visible: bar.mode !== 0
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width - 40
            anchors.bottomMargin: 2
        }
        RowLayout {
            id: dateText
            anchors.centerIn: parent
            spacing: 10
            Ink {
                visible: !bar.compact
                text: backend.ready ? Qt.locale().toString(backend.asOf, bar.mode === 0 ? "dddd" : "ddd") : ""
                color: bar.p.fg
                font.capitalization: bar.mode === 0 ? Font.MixedCase : Font.AllUppercase
                font.bold: true
            }
            Ink {
                text: backend.ready ? Qt.locale().toString(backend.asOf, "HH:mm") : "––:––"
                color: bar.p.lit
                font.pixelSize: bar.t + 3
                font.bold: true
                font.letterSpacing: bar.mode === 2 ? 1.5 : 0
            }
        }
    }
    Segment {
        anchors.right: parent.right
        width: controls.implicitWidth + 16
        RowLayout {
            id: controls
            anchors.centerIn: parent
            spacing: 3
            Press {
                objectName: "pauseButton"
                iconName: backend.paused ? "play" : "pause"
                text: backend.paused ? qsTr("Resume") : qsTr("Pause")
                hint: "Space"
                ink: backend.paused ? bar.p.warning : bar.p.fg
                textSize: bar.t
                iconSize: 14
                sidePadding: 7
                Layout.preferredHeight: bar.t + 15
                onClicked: backend.paused = !backend.paused
            }
            Rectangle { implicitWidth: 1; implicitHeight: bar.t + 2; color: bar.p.line }
            Press {
                objectName: "helpButton"
                text: "?"
                strong: true
                sidePadding: 4
                hint: qsTr("Keyboard shortcuts")
                Layout.preferredWidth: bar.t + 16
                Layout.preferredHeight: bar.t + 15
                onClicked: bar.helpRequested()
            }
        }
    }
}
