import QtQuick
import QtQuick.Layouts
import Quickshell.Io
import qs.Commons
import qs.Commons as Commons
import qs.Ui

BarWidget {
  id: root
  moduleName: "io.github.shoussam.touchpad-edges"
  implicitWidth: button.implicitWidth
  implicitHeight: button.implicitHeight

  property bool popupOpen: false
  property bool daemonInstalled: true
  property bool daemonRunning: true
  property bool rightEdgeEnabled: true
  property bool leftEdgeEnabled: true
  property bool topEdgeEnabled: true
  property bool topLeftEnabled: true
  property bool topRightEnabled: true
  property bool osdEnabled: true
  property real edgeWidthFrac: 0.140
  property bool installCopied: false

  readonly property string ctlScript: Qt.resolvedUrl("touchpad-edges-ctl").toString().replace("file://", "")

  function close() {
    popupOpen = false
  }

  function refreshState() {
    if (!statusProc.running) {
      statusProc.running = true
    }
  }

  function runAction(args) {
    actionProc.command = [root.ctlScript].concat(args)
    actionProc.running = true
  }

  function toggleBoolKey(key, currentVal) {
    runAction(["set", key, currentVal ? "false" : "true"])
  }

  function setEdgeWidth(valStr, numericVal) {
    root.edgeWidthFrac = numericVal
    runAction(["set", "side_edge_width", valStr])
  }

  Component.onCompleted: refreshState()

  onPopupOpenChanged: {
    if (popupOpen) {
      installCopied = false
      refreshState()
    }
  }

  Commons.Translations {
    id: strings
    directory: Qt.resolvedUrl("i18n")
  }

  Process {
    id: statusProc
    command: [root.ctlScript, "status"]
    stdout: StdioCollector {
      onStreamFinished: {
        var lines = this.text.split("\n")
        for (var i = 0; i < lines.length; i++) {
          var line = lines[i].trim()
          if (!line) continue
          var eq = line.indexOf("=")
          if (eq <= 0) continue
          var k = line.slice(0, eq)
          var v = line.slice(eq + 1)
          if (k === "installed") root.daemonInstalled = (v === "1")
          else if (k === "running") root.daemonRunning = (v === "1")
          else if (k === "enable_right_edge") root.rightEdgeEnabled = (v === "true" || v === "1" || v === "on")
          else if (k === "enable_left_edge") root.leftEdgeEnabled = (v === "true" || v === "1" || v === "on")
          else if (k === "enable_top_edge") root.topEdgeEnabled = (v === "true" || v === "1" || v === "on")
          else if (k === "enable_top_left") root.topLeftEnabled = (v === "true" || v === "1" || v === "on")
          else if (k === "enable_top_right") root.topRightEnabled = (v === "true" || v === "1" || v === "on")
          else if (k === "enable_osd") root.osdEnabled = (v === "true" || v === "1" || v === "on")
          else if (k === "side_edge_width") {
            var num = parseFloat(v)
            if (!isNaN(num) && num >= 0.02 && num <= 0.35) root.edgeWidthFrac = num
          }
        }
      }
    }
  }

  Process {
    id: actionProc
    onExited: root.refreshState()
  }

  WidgetButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    text: "\u{F073E}"
    active: !root.daemonInstalled || !root.daemonRunning
    tooltipText: !root.daemonInstalled
      ? strings.t("tooltip.missing")
      : (root.daemonRunning ? strings.t("tooltip.running") : strings.t("tooltip.stopped"))
    onPressed: function(mouseButton) {
      if (mouseButton === Qt.RightButton && root.daemonInstalled) {
        root.daemonRunning = !root.daemonRunning
        root.runAction(["service", "toggle"])
      } else {
        root.popupOpen = !root.popupOpen
      }
    }
  }

  PopupCard {
    id: popup
    anchorItem: root
    bar: root.bar
    owner: root
    open: root.popupOpen
    contentWidth: popup.fittedContentWidth(Style.space(310))
    contentHeight: popup.fittedContentHeight(contentCol.implicitHeight)

    Column {
      id: contentCol
      width: parent.width
      spacing: Style.space(10)

      // Header with live status pill
      RowLayout {
        width: parent.width
        spacing: Style.space(8)

        Text {
          textFormat: Text.PlainText
          text: strings.t("title")
          color: Commons.Color.popups.text
          font.family: Style.font.family
          font.pixelSize: Style.font.subtitle
          font.bold: true
          Layout.fillWidth: true
        }

        Rectangle {
          radius: Style.space(10)
          color: root.daemonInstalled && root.daemonRunning
            ? Qt.rgba(Commons.Color.accent.r, Commons.Color.accent.g, Commons.Color.accent.b, 0.18)
            : Qt.rgba(Commons.Color.popups.text.r, Commons.Color.popups.text.g, Commons.Color.popups.text.b, 0.1)
          implicitWidth: statusLbl.implicitWidth + Style.space(14)
          implicitHeight: statusLbl.implicitHeight + Style.space(6)

          Text {
            id: statusLbl
            anchors.centerIn: parent
            textFormat: Text.PlainText
            text: !root.daemonInstalled
              ? strings.t("status.missing")
              : (root.daemonRunning ? strings.t("status.running") : strings.t("status.stopped"))
            color: root.daemonInstalled && root.daemonRunning
              ? Commons.Color.accent
              : Commons.Color.popups.text
            font.family: Style.font.family
            font.pixelSize: Style.font.caption
            font.bold: true
          }
        }
      }

      // Live Mini Touchpad Surface Diagram
      Rectangle {
        visible: root.daemonInstalled
        width: parent.width
        height: Style.space(68)
        radius: Style.space(8)
        color: Qt.rgba(Commons.Color.popups.text.r, Commons.Color.popups.text.g, Commons.Color.popups.text.b, 0.05)
        border.width: 1
        border.color: Qt.rgba(Commons.Color.popups.text.r, Commons.Color.popups.text.g, Commons.Color.popups.text.b, 0.12)

        // Left Edge Rail
        Rectangle {
          anchors.left: parent.left
          anchors.leftMargin: Style.space(8)
          anchors.top: parent.top
          anchors.topMargin: Style.space(22)
          anchors.bottom: parent.bottom
          anchors.bottomMargin: Style.space(8)
          width: Style.space(5)
          radius: Style.space(3)
          color: Commons.Color.accent
          opacity: (root.daemonRunning && root.leftEdgeEnabled) ? 0.9 : 0.12
          Behavior on opacity { NumberAnimation { duration: Style.duration(160); easing.type: Easing.OutCubic } }
        }

        // Right Edge Rail
        Rectangle {
          anchors.right: parent.right
          anchors.rightMargin: Style.space(8)
          anchors.top: parent.top
          anchors.topMargin: Style.space(22)
          anchors.bottom: parent.bottom
          anchors.bottomMargin: Style.space(8)
          width: Style.space(5)
          radius: Style.space(3)
          color: Commons.Color.accent
          opacity: (root.daemonRunning && root.rightEdgeEnabled) ? 0.9 : 0.12
          Behavior on opacity { NumberAnimation { duration: Style.duration(160); easing.type: Easing.OutCubic } }
        }

        // Top Edge Rail (Media Seek)
        Rectangle {
          anchors.left: parent.left
          anchors.right: parent.right
          anchors.leftMargin: Style.space(36)
          anchors.rightMargin: Style.space(36)
          anchors.top: parent.top
          anchors.topMargin: Style.space(8)
          height: Style.space(5)
          radius: Style.space(3)
          color: Commons.Color.accent
          opacity: (root.daemonRunning && root.topEdgeEnabled) ? 0.9 : 0.12
          Behavior on opacity { NumberAnimation { duration: Style.duration(160); easing.type: Easing.OutCubic } }
        }

        // Top-Left Corner
        Rectangle {
          anchors.left: parent.left
          anchors.leftMargin: Style.space(6)
          anchors.top: parent.top
          anchors.topMargin: Style.space(6)
          width: Style.space(24)
          height: Style.space(12)
          radius: Style.space(3)
          color: Commons.Color.accent
          opacity: (root.daemonRunning && root.topLeftEnabled) ? 0.8 : 0.12
          Behavior on opacity { NumberAnimation { duration: Style.duration(160); easing.type: Easing.OutCubic } }
        }

        // Top-Right Corner
        Rectangle {
          anchors.right: parent.right
          anchors.rightMargin: Style.space(6)
          anchors.top: parent.top
          anchors.topMargin: Style.space(6)
          width: Style.space(24)
          height: Style.space(12)
          radius: Style.space(3)
          color: Commons.Color.accent
          opacity: (root.daemonRunning && root.topRightEnabled) ? 0.8 : 0.12
          Behavior on opacity { NumberAnimation { duration: Style.duration(160); easing.type: Easing.OutCubic } }
        }

        Text {
          anchors.centerIn: parent
          textFormat: Text.PlainText
          text: root.daemonRunning ? "1–5F" : strings.t("status.stopped")
          color: Commons.Color.popups.text
          opacity: 0.45
          font.family: Style.font.family
          font.pixelSize: Style.font.caption
        }
      }

      // Missing daemon onboarding state
      Column {
        visible: !root.daemonInstalled
        width: parent.width
        spacing: Style.space(8)

        Text {
          width: parent.width
          wrapMode: Text.WordWrap
          textFormat: Text.PlainText
          text: strings.t("missing.body")
          color: Commons.Color.popups.text
          opacity: 0.85
          font.family: Style.font.family
          font.pixelSize: Style.font.caption
        }

        Button {
          width: parent.width
          text: root.installCopied ? strings.t("missing.copied") : strings.t("missing.copy")
          bordered: true
          active: root.installCopied
          onClicked: {
            root.installCopied = true
            root.runAction(["copy-install"])
          }
        }
      }

      // Active daemon controls
      Column {
        visible: root.daemonInstalled
        width: parent.width
        spacing: Style.space(4)

        Toggle {
          width: parent.width
          label: strings.t("master.label")
          description: root.daemonRunning ? strings.t("master.desc.running") : strings.t("master.desc.stopped")
          checked: root.daemonRunning
          foreground: Commons.Color.popups.text
          onClicked: {
            root.daemonRunning = !root.daemonRunning
            root.runAction(["service", root.daemonRunning ? "start" : "stop"])
          }
        }

        PanelSeparator { width: parent.width }

        Toggle {
          width: parent.width
          label: strings.t("zone.right.label")
          description: strings.t("zone.right.desc")
          checked: root.rightEdgeEnabled
          foreground: Commons.Color.popups.text
          onClicked: {
            var prev = root.rightEdgeEnabled
            root.rightEdgeEnabled = !prev
            root.toggleBoolKey("enable_right_edge", prev)
          }
        }

        Toggle {
          width: parent.width
          label: strings.t("zone.left.label")
          description: strings.t("zone.left.desc")
          checked: root.leftEdgeEnabled
          foreground: Commons.Color.popups.text
          onClicked: {
            var prev = root.leftEdgeEnabled
            root.leftEdgeEnabled = !prev
            root.toggleBoolKey("enable_left_edge", prev)
          }
        }

        Toggle {
          width: parent.width
          label: strings.t("zone.top.label")
          description: strings.t("zone.top.desc")
          checked: root.topEdgeEnabled
          foreground: Commons.Color.popups.text
          onClicked: {
            var prev = root.topEdgeEnabled
            root.topEdgeEnabled = !prev
            root.toggleBoolKey("enable_top_edge", prev)
          }
        }

        Toggle {
          width: parent.width
          label: strings.t("zone.tl.label")
          description: strings.t("zone.tl.desc")
          checked: root.topLeftEnabled
          foreground: Commons.Color.popups.text
          onClicked: {
            var prev = root.topLeftEnabled
            root.topLeftEnabled = !prev
            root.toggleBoolKey("enable_top_left", prev)
          }
        }

        Toggle {
          width: parent.width
          label: strings.t("zone.tr.label")
          description: strings.t("zone.tr.desc")
          checked: root.topRightEnabled
          foreground: Commons.Color.popups.text
          onClicked: {
            var prev = root.topRightEnabled
            root.topRightEnabled = !prev
            root.toggleBoolKey("enable_top_right", prev)
          }
        }

        Toggle {
          width: parent.width
          label: strings.t("zone.osd.label")
          description: strings.t("zone.osd.desc")
          checked: root.osdEnabled
          foreground: Commons.Color.popups.text
          onClicked: {
            var prev = root.osdEnabled
            root.osdEnabled = !prev
            root.toggleBoolKey("enable_osd", prev)
          }
        }

        PanelSeparator { width: parent.width }

        Text {
          textFormat: Text.PlainText
          text: strings.t("section.width")
          color: Commons.Color.popups.text
          opacity: 0.7
          font.family: Style.font.family
          font.pixelSize: Style.font.caption
        }

        RowLayout {
          width: parent.width
          spacing: Style.space(6)

          Button {
            Layout.fillWidth: true
            text: strings.t("width.compact")
            bordered: true
            selected: root.edgeWidthFrac < 0.115
            onClicked: root.setEdgeWidth("0.095", 0.095)
          }
          Button {
            Layout.fillWidth: true
            text: strings.t("width.balanced")
            bordered: true
            selected: root.edgeWidthFrac >= 0.115 && root.edgeWidthFrac <= 0.165
            onClicked: root.setEdgeWidth("0.140", 0.140)
          }
          Button {
            Layout.fillWidth: true
            text: strings.t("width.wide")
            bordered: true
            selected: root.edgeWidthFrac > 0.165
            onClicked: root.setEdgeWidth("0.185", 0.185)
          }
        }
      }
    }
  }
}
