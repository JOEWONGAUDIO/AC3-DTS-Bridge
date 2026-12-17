import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
ApplicationWindow {
    width: 520; height: 580; visible: true
    title: "AC3-DTS Bridge"
    color: "#101820"
    ColumnLayout {
        anchors.fill: parent; anchors.margins: 28; spacing: 18
        Label { text: "AC3-DTS Bridge"; font.pixelSize: 28; color: "#f0f4f8" }
        Label { text: "Phase 0 · " + bridgeVersion; color: "#8fa9bd" }
        Label { text: "Encoding"; color: "white" }
        RadioButton { text: "AC-3 5.1"; checked: true; enabled: false }
        RadioButton { text: "DTS Core 5.1 — Unavailable"; enabled: false }
        Label { text: "Digital Output"; color: "white" }
        ComboBox { Layout.fillWidth: true; model: ["Device enumeration planned for Phase 1"]; enabled: false }
        Label { text: "Virtual Audio Device
Detection planned for Phase 3"; color: "#8fa9bd" }
        Label { text: "Receiver compatibility: Not probed"; color: "#8fa9bd" }
        Label { text: engineStatus; color: "#8fa9bd"; wrapMode: Text.Wrap; Layout.fillWidth: true }
        Item { Layout.fillHeight: true }
        Button { text: "Start — Audio engine not implemented"; enabled: false; Layout.fillWidth: true }
    }
}
