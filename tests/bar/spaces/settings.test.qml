// Adapted from Omarchy Spaces, copyright (c) 2026 Tornike Gomareli. MIT, see bar/spaces/LICENSE.
import QtQuick
import QtQuick.Window
import QtTest
import Quickshell
import qs.Commons
import "plugin/spaces"
import "plugin/spaces/Model.js" as Model
Window {
  visible: true
  width: 680
  height: Math.max(520, form.implicitHeight) + 32
  SpacesSettings {
    id: form
    anchors.fill: parent
    anchors.margins: 16
    cfg: Model.resolveSettings({})
    onSettingChanged: function(delta) { cfg = Model.resolveSettings(Object.assign({}, cfg, delta)) }
    onResetRequested: cfg = Model.resolveSettings({})
  }
  Timer {
    interval: 500
    running: true
    onTriggered: {
      try { checks.test_settings(); console.log("Interaction checks passed"); Qt.quit() }
      catch (error) { console.error(error); Qt.exit(1) }
    }
  }
  TestCase {
    id: checks
    name: "SpacesSettings"
    // Quickshell supplies its own application, so invoke the checks from
    // the timer and use QtTest only for input synthesis.
    when: false
    function find(item, prop, value) {
      if (item[prop] === value) return item
      for (var i = 0; i < item.children.length; i++) {
        var result = find(item.children[i], prop, value)
        if (result) return result
      }
      return null
    }
    function equal(actual, expected) {
      if (actual !== expected)
        throw new Error("Expected " + expected + ", got " + actual)
    }
    function test_settings() {
      var workspaces = find(form, "text", "Workspaces")
      mouseClick(workspaces)
      equal(form.section, "workspaces")
      var toggle = find(form, "key", "hideEmpty")
      toggle.forceActiveFocus()
      keyClick(Qt.Key_Space)
      equal(form.cfg.hideEmpty, true)
      var row = find(form, "key", "persistentWorkspaces")
      var slider = find(row, "integer", true)
      slider.forceActiveFocus()
      keyClick(Qt.Key_Right)
      equal(form.cfg.persistentWorkspaces, 6)
      keyClick(Qt.Key_End)
      equal(form.cfg.persistentWorkspaces, 10)
      keyClick(Qt.Key_Home)
      equal(form.cfg.persistentWorkspaces, 0)
      mouseClick(find(form, "text", "Reset to defaults…"))
      equal(form.confirmingReset, true)
      equal(form.cfg.hideEmpty, true)
      keyClick(Qt.Key_Escape)
      equal(form.confirmingReset, false)
      mouseClick(find(form, "text", "Reset to defaults…"))
      mouseClick(find(form, "text", "Reset all settings"))
      equal(form.cfg.hideEmpty, false)
      equal(form.cfg.persistentWorkspaces, 5)
      form.section = "appearance"
      wait(50)
      var heightSlider = find(find(form, "key", "pillHeight"), "integer", true)
      heightSlider.forceActiveFocus()
      keyClick(Qt.Key_Right)
      equal(form.cfg.pillHeight, 8)
      keyClick(Qt.Key_Home)
      equal(form.cfg.pillHeight, 0)
      var paddingSlider = find(find(form, "key", "pillPadding"), "integer", true)
      paddingSlider.forceActiveFocus()
      keyClick(Qt.Key_Right)
      equal(form.cfg.pillPadding, 1)
      keyClick(Qt.Key_End)
      equal(form.cfg.pillPadding, 24)
      keyClick(Qt.Key_Home)
      equal(form.cfg.pillPadding, 0)
      form.cfg = Model.resolveSettings({labelStyle: "custom"})
      wait(50)
      var workspacesHeader = find(form, "group", "workspaces")
      equal(form.labelGroup, "")
      equal(workspacesHeader.expanded, false)
      workspacesHeader.clicked()
      equal(form.labelGroup, "workspaces")
      equal(workspacesHeader.expanded, true)
      // The open group shows ten numbered boxes in five columns, and typing in
      // one saves it like any other setting.
      var iconGrid = find(form, "key", "wsIcon3").parent
      equal(iconGrid.visible, true)
      equal(iconGrid.columns, 5)
      for (var slot = 1; slot <= 10; slot++)
        equal(find(iconGrid, "key", "wsIcon" + slot) !== null, true)
      var iconInput = find(find(form, "key", "wsIcon3"), "activeFocusOnTab", true)
      iconInput.text = "★"
      iconInput.editingFinished()
      equal(form.cfg.wsIcon3, "★")
      var activeHeader = find(form, "group", "active")
      activeHeader.clicked()
      equal(form.labelGroup, "active")
      equal(workspacesHeader.expanded, false)
      activeHeader.clicked()
      equal(form.labelGroup, "")
      form.labelGroup = ""
      // Group headings are all the same small-caps label; a title-case heading
      // of its own would stand out from every other group.
      equal(find(form, "text", "Pill size"), null)
      equal(find(form, "text", "PILL SIZE") !== null, true)
      form.cfg = Model.resolveSettings({})
      mouseClick(find(form, "text", "App icons"))
      wait(50)
      mouseClick(find(form, "text", "Monochrome"))
      equal(form.cfg.iconStyle, "mono")
      mouseClick(find(form, "text", "Theme tint"))
      equal(form.cfg.iconStyle, "theme")
      var allTitles = find(form, "key", "allActiveTitles")
      var labelStyle = find(form, "key", "activeLabelStyle")
      equal(labelStyle.visible, false)
      equal(allTitles.Accessible.name, "Label all windows on active workspace")
      equal(allTitles.Accessible.role, Accessible.CheckBox)
      equal(allTitles.Accessible.checked, false)
      allTitles.forceActiveFocus()
      keyClick(Qt.Key_Space)
      equal(form.cfg.allActiveTitles, true)
      equal(allTitles.Accessible.checked, true)
      equal(form.cfg.iconStyle, "theme")
      wait(50)
      equal(labelStyle.visible, true)
      equal(form.cfg.activeLabelStyle, "titles")
      var programs = find(labelStyle, "text", "Program names")
      programs.forceActiveFocus()
      keyClick(Qt.Key_Space)
      equal(programs.Accessible.checked, true)
      equal(form.cfg.activeLabelStyle, "programs")
      equal(form.cfg.iconStyle, "theme")
      equal(Model.programLabels([{}, {}], ["Ardia", "Ardia"]).join(","), "Ardia 1,Ardia 2")
      form.section = "windows"
      wait(50)
      equal(find(form, "key", "titleLength").visible, false)
      form.section = "icons"
      wait(50)
      mouseClick(find(labelStyle, "text", "Window titles"))
      equal(form.cfg.activeLabelStyle, "titles")
      mouseClick(find(form, "text", "Windows"))
      wait(50)
      var focused = find(form, "key", "focusedTitle")
      var length = find(form, "key", "titleLength")
      equal(focused.visible, false)
      equal(length.visible, true)
      equal(form.cfg.titleLength, 24)
      find(length, "integer", true).forceActiveFocus()
      keyClick(Qt.Key_Right)
      equal(form.cfg.titleLength, 25)
      form.section = "icons"
      wait(50)
      mouseClick(allTitles)
      equal(form.cfg.allActiveTitles, false)
      equal(labelStyle.visible, false)
      form.section = "windows"
      wait(50)
      equal(focused.visible, true)
      equal(length.visible, false)
      mouseClick(focused)
      equal(form.cfg.focusedTitle, true)
      equal(length.visible, true)
      equal(form.cfg.titleLength, 25)
      form.section = "icons"
      wait(50)
      mouseClick(allTitles)
      mouseClick(allTitles)
      equal(form.cfg.focusedTitle, true)
      equal(form.cfg.iconStyle, "theme")
      mouseClick(find(form, "text", "Color"))
      equal(form.cfg.iconStyle, "color")
      mouseClick(find(form, "key", "showIcons"))
      equal(form.cfg.showIcons, false)
      equal(find(form, "key", "iconSize").visible, false)
      equal(allTitles.visible, false)
      mouseClick(find(form, "text", "Behaviour"))
      wait(50)
      mouseClick(find(form, "text", "Previous window"))
      equal(form.cfg.activeIconClick, "previous")
      mouseClick(find(form, "text", "Cycles windows"))
      equal(form.cfg.activeIconClick, "cycle")
      mouseClick(find(form, "text", "Previews"))
      wait(50)
      var activePreview = find(form, "key", "previewActive")
      equal(form.cfg.previewActive, false)
      mouseClick(activePreview)
      equal(form.cfg.previewActive, true)
      mouseClick(activePreview)
      equal(form.cfg.previewActive, false)
      mouseClick(find(form, "key", "previews"))
      equal(activePreview.visible, false)
      form.cfg = Model.resolveSettings({focusedTitle: true})
      for (var section of ["icons", "windows", "appearance", "workspaces", "previews", "behavior"]) {
        form.section = section
        form.confirmingReset = true
        wait(50)
        var content = find(form, "objectName", "settingsContent")
        var footer = find(form, "objectName", "settingsFooter")
        if (content.y + content.implicitHeight > footer.y)
          throw new Error("Settings overlap the footer in " + section)
      }
      console.log("All settings assertions completed")
    }
  }
}
