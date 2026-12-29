import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

AbstractButton {
    id: control
    property bool selected: false
    property bool outline: false
    property bool filled: false
    property string iconName: ""
    property string hint: ""
    property color ink: selected ? appearance.palette.lit : appearance.palette.fg
    property color backgroundColor: filled ? appearance.palette.surface : "transparent"
    property bool strong: selected
    property string family: "monospace"
    property int textSize: appearance.textSize
    property int boxRadius: theme.radius
    property int iconSize: Math.max(16, textSize)
    property int sidePadding: Math.max(8, appearance.textSize * 0.8)
    implicitHeight: Math.max(32, textSize + 20)
    implicitWidth: text === "" ? Math.max(implicitHeight, iconSize + 12) : contentItem.implicitWidth + 2 * sidePadding
    leftPadding: text === "" ? 0 : sidePadding
    rightPadding: leftPadding
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    opacity: enabled ? 1 : 0.55
    Accessible.name: text || hint
    ToolTip.visible: hovered && hint.length > 0
    ToolTip.text: hint
    ToolTip.delay: 450
    background: Rectangle {
        color: control.down || control.hovered || control.visualFocus ? appearance.palette.selection : control.backgroundColor
        radius: control.boxRadius
        border.width: control.outline || control.visualFocus ? 1 : 0
        border.color: control.visualFocus || control.hovered ? appearance.palette.lit : appearance.palette.line
    }
    contentItem: RowLayout {
        spacing: control.text === "" ? 0 : 8
        Item { Layout.fillWidth: true; implicitWidth: 0; visible: control.text === "" }
        Pixel {
            visible: control.iconName !== ""
            kind: control.iconName || "pulse"
            ink: control.ink
            Layout.preferredWidth: control.iconSize
            Layout.preferredHeight: control.iconSize
        }
        Ink {
            visible: control.text !== ""
            horizontalAlignment: Text.AlignHCenter
            text: control.text
            color: control.ink
            font.family: control.family
            font.bold: control.strong
            font.pixelSize: control.textSize
            Layout.fillWidth: true
        }
        Item { Layout.fillWidth: true; implicitWidth: 0; visible: control.text === "" }
    }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
}
