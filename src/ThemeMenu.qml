import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Popup {
    id: menu
    objectName: "themeMenu"
    popupType: Popup.Item
    required property bool rtl
    readonly property var p: appearance.palette
    readonly property int t: appearance.textSize
    readonly property int rowH: compact ? t + 16 : t + 22
    readonly property bool compact: height < 560
    readonly property var layouts: ["Horizon", "Orbit", "Vector"]
    readonly property var patterns: [qsTr("Waves"), qsTr("Domes"), qsTr("Peaks"), qsTr("Lattice"), qsTr("Equalizer")]
    readonly property var previewLevels: Array(16).fill(0.84)
    readonly property int selectedIndex: appearance.choices.findIndex(choice => choice.id === appearance.selected)
    padding: compact ? 10 : 18
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    Material.roundedScale: theme.radius
    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.20) }

    background: Rectangle {
        color: menu.p.surface
        border.color: menu.p.lit
        radius: theme.radius
    }

    function reveal() {
        list.currentIndex = selectedIndex
        if (selectedIndex >= 0)
            list.positionViewAtIndex(selectedIndex, ListView.Contain)
        else
            list.positionViewAtBeginning()
    }

    onOpened: {
        reveal()
        list.forceActiveFocus()
    }

    contentItem: ColumnLayout {
        LayoutMirroring.enabled: menu.rtl
        LayoutMirroring.childrenInherit: true
        spacing: menu.compact ? 4 : 10
        RowLayout {
            Layout.fillWidth: true
            Ink {
                text: qsTr("Layout")
                color: menu.p.bright
                font.family: appearance.menuFont
                font.bold: true
                Layout.fillWidth: true
            }
            Press {
                objectName: "dismissMenu"
                iconName: "close"
                sidePadding: 5
                iconSize: 14
                Layout.preferredWidth: menu.t + 16
                Layout.preferredHeight: menu.t + 12
                hint: qsTr("Close")
                onClicked: menu.close()
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                model: menu.layouts
                delegate: AbstractButton {
                    id: layoutButton
                    required property int index
                    required property string modelData
                    readonly property bool chosen: index === appearance.layout
                    objectName: "layout" + index
                    text: modelData
                    Accessible.name: text
                    Accessible.checkable: true
                    Accessible.checked: chosen
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: menu.compact ? menu.rowH : menu.t + 54
                    focusPolicy: Qt.TabFocus
                    hoverEnabled: true
                    onClicked: appearance.layout = index
                    background: Rectangle {
                        color: layoutButton.chosen ? menu.p.lit : layoutButton.visualFocus || layoutButton.hovered ? menu.p.selection : menu.p.bg
                        radius: theme.radius
                        border.width: layoutButton.visualFocus ? 2 : 0
                        border.color: menu.p.bright
                    }
                    contentItem: ColumnLayout {
                        spacing: 4
                        Item { Layout.fillHeight: true }
                        Pixel {
                            visible: !menu.compact
                            kind: "layout"
                            variant: layoutButton.index
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: 58
                            Layout.preferredHeight: 22
                            ink: layoutButton.chosen ? menu.p.bg : menu.p.lit
                        }
                        Ink {
                            Layout.alignment: Qt.AlignHCenter
                            text: layoutButton.text
                            font.family: appearance.menuFont
                            font.bold: true
                            color: layoutButton.chosen ? menu.p.bg : menu.p.fg
                        }
                        Item { Layout.fillHeight: true }
                    }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
        }
        RowLayout {
            Layout.topMargin: menu.compact ? 0 : 6
            Ink {
                Layout.fillWidth: true
                text: qsTr("Omarchy theme")
                font.family: appearance.menuFont
                font.bold: true
                color: menu.p.bright
            }
            Ink {
                text: appearance.name || qsTr("Desktop")
                color: menu.p.soft
                font.family: appearance.menuFont
                Layout.maximumWidth: menu.availableWidth * .54
            }
        }
        Press {
            objectName: "followDesktop"
            family: appearance.menuFont
            Layout.fillWidth: true
            Layout.preferredHeight: menu.rowH
            selected: appearance.selected === ""
            iconName: selected ? "check" : ""
            backgroundColor: selected ? menu.p.selection : menu.p.bg
            text: qsTr("Follow desktop")
            onClicked: {
                appearance.selected = ""
                menu.reveal()
            }
        }
        ListView {
            id: list
            objectName: "paletteList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: menu.rowH
            keyNavigationEnabled: true
            keyNavigationWraps: true
            model: appearance.choices
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            reuseItems: true
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
            function chooseCurrent() {
                if (currentIndex >= 0 && currentIndex < count)
                    appearance.selected = appearance.choices[currentIndex].id
            }
            Keys.onReturnPressed: chooseCurrent()
            Keys.onEnterPressed: chooseCurrent()
            Keys.onSpacePressed: chooseCurrent()
            delegate: AbstractButton {
                id: choice
                required property int index
                required property var modelData
                readonly property bool picked: appearance.selected === modelData.id
                objectName: "palette-" + modelData.id
                width: list.width - 12
                height: menu.rowH
                leftPadding: 9
                rightPadding: 9
                hoverEnabled: true
                focusPolicy: Qt.NoFocus
                text: modelData.name
                Accessible.checkable: true
                Accessible.checked: picked
                onClicked: {
                    list.currentIndex = index
                    appearance.selected = modelData.id
                }
                background: Rectangle {
                    color: choice.picked || choice.hovered ? menu.p.selection : "transparent"
                    border.width: list.activeFocus && list.currentIndex === choice.index && !choice.picked ? 1 : 0
                    border.color: menu.p.lit
                    radius: Math.min(4, theme.radius)
                }
                contentItem: RowLayout {
                    spacing: 12
                    Row {
                        Repeater {
                            model: choice.modelData.swatches
                            delegate: Rectangle {
                                required property var modelData
                                color: modelData
                                width: 10
                                height: menu.t + 2
                            }
                        }
                    }
                    Ink {
                        Layout.fillWidth: true
                        text: choice.modelData.name
                        font.family: appearance.menuFont
                        font.bold: choice.picked
                        color: choice.picked ? menu.p.lit : menu.p.fg
                    }
                    Pixel { visible: choice.picked; kind: "check" }
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: menu.p.line }
        RowLayout {
            Ink {
                Layout.fillWidth: true
                text: qsTr("Text size")
                font.family: appearance.menuFont
                font.bold: true
            }
            Press {
                objectName: "smaller"
                iconName: "minus"
                hint: qsTr("Smaller text")
                enabled: menu.t > 13
                outline: true
                Layout.preferredWidth: menu.rowH
                onClicked: appearance.adjustText(-1)
            }
            Press {
                text: menu.t + " px"
                hint: qsTr("Reset text size")
                onClicked: appearance.adjustText(0)
            }
            Press {
                objectName: "larger"
                iconName: "plus"
                hint: qsTr("Larger text")
                enabled: menu.t < 21
                outline: true
                Layout.preferredWidth: menu.rowH
                onClicked: appearance.adjustText(1)
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Ink {
                text: qsTr("Music visualizer")
                font.family: appearance.menuFont
                font.bold: true
                Layout.fillWidth: true
            }
            Press {
                objectName: "toggleVisualizer"
                Layout.preferredHeight: menu.rowH
                Layout.minimumWidth: menu.t * 5
                text: appearance.visualizer ? qsTr("On") : qsTr("Off")
                selected: appearance.visualizer
                outline: true
                iconName: selected ? "check" : ""
                Accessible.name: qsTr("Music visualizer")
                Accessible.checkable: true
                Accessible.checked: selected
                onClicked: appearance.visualizer = !appearance.visualizer
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: menu.patterns
                delegate: AbstractButton {
                    id: patternButton
                    required property int index
                    required property string modelData
                    readonly property bool chosen: appearance.pattern === index
                    objectName: "pattern" + index
                    text: modelData
                    Accessible.name: text
                    Accessible.checkable: true
                    Accessible.checked: chosen
                    focusPolicy: Qt.TabFocus
                    hoverEnabled: true
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: menu.compact ? menu.rowH : menu.t + 37
                    onClicked: appearance.pattern = index
                    background: Rectangle {
                        color: patternButton.chosen || patternButton.hovered ? menu.p.selection : menu.p.bg
                        radius: theme.radius
                        border.width: patternButton.visualFocus ? 2 : 1
                        border.color: patternButton.visualFocus ? menu.p.bright : patternButton.chosen ? menu.p.lit : menu.p.line
                    }
                    contentItem: Item {
                        Ink {
                            anchors.fill: parent
                            anchors.bottomMargin: menu.compact ? 0 : 17
                            anchors.leftMargin: 3
                            anchors.rightMargin: 3
                            horizontalAlignment: Text.AlignHCenter
                            font.family: appearance.menuFont
                            font.pixelSize: Math.max(13, menu.t - 2)
                            fontSizeMode: Text.HorizontalFit
                            minimumPixelSize: 11
                            font.bold: patternButton.chosen
                            text: patternButton.text
                            color: patternButton.chosen ? menu.p.lit : menu.p.fg
                        }
                        DotHorizon {
                            height: 14
                            visible: !menu.compact
                            anchors.leftMargin: 5
                            anchors.rightMargin: 5
                            anchors.bottomMargin: 6
                            mode: 1
                            colors: menu.p
                            pattern: patternButton.index
                            levels: menu.previewLevels
                        }
                    }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
        }
        RowLayout {
            visible: desktopBar.installed || desktopBar.active
            Layout.fillWidth: true
            Ink {
                text: qsTr("Desktop bar")
                font.family: appearance.menuFont
                font.bold: true
                Layout.fillWidth: true
            }
            Repeater {
                model: ["Omarchy", "Dotgroove"]
                delegate: Press {
                    required property int index
                    required property string modelData
                    objectName: index === 0 ? "originalBar" : "pixelBar"
                    Layout.preferredHeight: menu.rowH
                    text: modelData
                    outline: true
                    selected: (index === 1) === desktopBar.active
                    iconName: selected ? "check" : ""
                    enabled: !desktopBar.busy && (index === 0 || desktopBar.installed)
                    backgroundColor: selected ? menu.p.selection : menu.p.bg
                    Accessible.checkable: true
                    Accessible.checked: selected
                    onClicked: if (!selected) desktopBar.toggle()
                }
            }
        }
        Ink {
            visible: !menu.compact || appearance.saveFailed || desktopBar.failed
            text: desktopBar.failed ? qsTr("Could not change desktop bar") : appearance.saveFailed
                  ? qsTr("Could not save preferences") : qsTr("Applies to System Monitor and Dotgroove")
            color: appearance.saveFailed || desktopBar.failed ? menu.p.critical : menu.p.soft
            font.family: appearance.menuFont
            font.pixelSize: Math.max(13, menu.t - 1)
            Layout.fillWidth: true
        }
    }
}
