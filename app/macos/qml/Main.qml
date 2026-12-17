import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
 id: window
 width: 1080; height: 820; minimumWidth: 960; minimumHeight: 790
 visible: true; color: "transparent"; title: "AC3-DTS Bridge"
 readonly property color mint: "#81edcb"
 readonly property color muted: "#9ba9bf"
 readonly property color ink: "#f0f3fb"
 property bool settingsOpen: false
 readonly property var channelOptions: { let values=[]; for(let i=0;i<64;++i) values.push({name:String(i+1),uid:i}); return values }
 font.family: Qt.application.font.family
 palette.text: ink; palette.buttonText: ink; palette.highlight: mint; palette.window: "#182232"
 onClosing: function(close) {if(!bridge.quitting) {close.accepted=false; hide()}}
 component T: Text {color: window.ink; font.pixelSize: 14; renderType: Text.NativeRendering}
 component Card: Rectangle {color: "#17ffffff"; radius: 22; border.color: "#18ffffff"; border.width: 1}
 component SmallButton: Button {
  id: small
  font.pixelSize: 12; padding: 12; hoverEnabled: true
  background: Rectangle {radius: 10; color: small.hovered?"#20ffffff":"#0cffffff"; border.color: "#16ffffff"}
  contentItem: T {text: small.text; font.pixelSize: 12; color: small.enabled?window.ink:"#647187"; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter}
 }
 component DeviceBox: ComboBox {
  id: box
  property string placeholder: "选择设备"
  textRole: "name"; valueRole: "uid"; implicitHeight: 46
  background: Rectangle {radius: 12; color: box.hovered?"#162c3c":"#101c2b"; border.color: box.activeFocus?window.mint:"#26394d"}
  contentItem: T {leftPadding: 14; rightPadding: 36; text: box.currentIndex>=0?box.currentText:box.placeholder; font.pixelSize: 13; elide: Text.ElideRight; verticalAlignment: Text.AlignVCenter}
  indicator: T {x: box.width-28; y: 13; text: "⌄"; color: window.muted}
  delegate: ItemDelegate {
   width: box.width; height: 44
   contentItem: T {text: modelData.name; font.pixelSize: 13; elide: Text.ElideRight}
   background: Rectangle {color: highlighted?"#263e50":"#182638"}
   highlighted: box.highlightedIndex===index
  }
  popup: Popup {
   y: box.height+5; width: box.width; padding: 5
   implicitHeight: Math.min(contentItem.implicitHeight+10,230)
   background: Rectangle {color: "#182638"; radius: 12; border.color: "#405265"}
   contentItem: ListView {clip: true; implicitHeight: contentHeight; model: box.popup.visible?box.delegateModel:null; currentIndex: box.highlightedIndex; ScrollIndicator.vertical: ScrollIndicator {}}
  }
 }
 component Toggle: Switch {
  id: control
  implicitWidth: 48; implicitHeight: 28; padding: 0
  indicator: Rectangle {
   width: 48; height: 28; radius: 14; opacity: control.enabled?1:0.35
   color: control.checked?window.mint:"#3b475b"
   Rectangle {x: control.checked?23:3; y: 3; width: 22; height: 22; radius: 11; color: control.checked?"#113e37":"#d9e0ea"; Behavior on x {NumberAnimation {duration: 130}}}
  }
 }
 Rectangle {
  anchors.fill: parent; radius: 12
  gradient: Gradient {GradientStop {position: 0; color: "#df182431"} GradientStop {position: 1; color: "#ec0e1626"}}
 }
 ColumnLayout {
  anchors.fill: parent; anchors.leftMargin: 30; anchors.rightMargin: 30; anchors.topMargin: 48; anchors.bottomMargin: 24; spacing: 16
  RowLayout {
   Layout.fillWidth: true; spacing: 12
   Rectangle {
    width: 34; height: 34; radius: 10; color: "#183f43"; border.color: "#447b70"
    Row {anchors.centerIn: parent; spacing: 3; Repeater {model: [10,19,14,23,11]; Rectangle {width: 3; height: modelData; radius: 2; color: window.mint; anchors.verticalCenter: parent.verticalCenter}}}
   }
   T {text: "AC3-DTS Bridge"; font.pixelSize: 17; font.weight: Font.DemiBold}
   Rectangle {width: 1; height: 15; color: "#344253"; Layout.leftMargin: 7; Layout.rightMargin: 7}
   T {text: "SURROUND, RECONNECTED"; font.pixelSize: 10; font.letterSpacing: 1.7; color: window.muted}
   Item {Layout.fillWidth: true}
   Rectangle {
    width: statusRow.implicitWidth+24; height: 30; radius: 15; color: bridge.running?"#153e34":"#243044"
    Row {id: statusRow; anchors.centerIn: parent; spacing: 7; Rectangle {width: 6; height: 6; radius: 3; color: bridge.running?window.mint:"#9ba9bf"; anchors.verticalCenter: parent.verticalCenter} T {text: bridge.status; font.pixelSize: 11; color: bridge.running?window.mint:window.muted}}
   }
   SmallButton {text: "⚙  设置"; onClicked: window.settingsOpen=true}
  }
  RowLayout {
   Layout.fillWidth: true
   ColumnLayout {spacing: 8; T {text: "让环绕声，重新连接。"; font.pixelSize: 31; font.weight: Font.DemiBold; font.letterSpacing: -0.6} T {text: "为你的功放，搭一座原生音频桥。"; color: window.muted; font.pixelSize: 13}}
   Item {Layout.fillWidth: true}
   T {text: "NATIVE AUDIO\n48 kHz  /  5.1"; horizontalAlignment: Text.AlignRight; lineHeight: 1.5; font.pixelSize: 10; font.letterSpacing: 1.6; color: "#788da7"}
  }
  RowLayout {
   Layout.fillWidth: true; Layout.fillHeight: true; spacing: 18
   ColumnLayout {
    Layout.fillWidth: true; Layout.fillHeight: true; spacing: 18
    Card {
     Layout.fillWidth: true; implicitHeight: 170; Layout.minimumHeight: 170
     ColumnLayout {
      anchors.fill: parent; anchors.margins: 20; spacing: 14
      RowLayout {T {text: "编码格式"; font.weight: Font.DemiBold} Item {Layout.fillWidth: true} T {text: "ENCODING"; font.pixelSize: 9; font.letterSpacing: 1.8; color: window.muted}}
      RowLayout {
       Layout.fillWidth: true; Layout.fillHeight: true; spacing: 12
       Repeater {
        model: [{key:"ac3",title:"AC-3",tag:"5.1",info:"48 kHz · 640 kbps"},{key:"dts",title:"DTS Core",tag:"BETA",info:"48 kHz · 1.411 Mbps"}]
        Rectangle {
         required property var modelData
         Layout.fillWidth: true; Layout.fillHeight: true; radius: 14
         property bool chosen: bridge.codec===modelData.key
         property bool available: modelData.key==="ac3" || bridge.dtsAvailable
         color: chosen?"#183b3e":"#0cffffff"; border.color: chosen?"#5881edcb":"#13ffffff"; opacity: available?1:0.4
         Column {anchors.left: parent.left; anchors.leftMargin: 16; anchors.verticalCenter: parent.verticalCenter; spacing: 9
          Row {spacing: 7; T {text: modelData.title; font.pixelSize: 20; font.weight: Font.DemiBold} Rectangle {width: 35; height: 17; radius: 5; color: "#263b47"; anchors.verticalCenter: parent.verticalCenter; T {anchors.centerIn: parent; text: modelData.tag; font.pixelSize: 8; color: "#c0cbd9"}}}
          T {text: parent.parent.available?modelData.info:"当前编码器不可用"; font.pixelSize: 11; color: window.muted}
         }
         Rectangle {anchors.right: parent.right; anchors.rightMargin: 14; anchors.top: parent.top; anchors.topMargin: 16; width: 14; height: 14; radius: 7; color: chosen?window.mint:"transparent"; border.color: chosen?window.mint:"#546278"; T {anchors.centerIn: parent; text: "✓"; font.pixelSize: 10; color: "#153e34"; visible: parent.parent.chosen}}
         MouseArea {anchors.fill: parent; enabled: parent.available && !bridge.active; cursorShape: Qt.PointingHandCursor; onClicked: bridge.codec=modelData.key}
        }
       }
      }
     }
    }
    Card {
     Layout.fillWidth: true; Layout.fillHeight: true; implicitHeight: 216; Layout.minimumHeight: 216
     ColumnLayout {
      anchors.fill: parent; anchors.margins: 20; spacing: 12
      RowLayout {T {text: "音频路由"; font.weight: Font.DemiBold} Item {Layout.fillWidth: true} SmallButton {text: "刷新"; onClicked: bridge.refreshDevices()}}
      RowLayout {
       Layout.fillWidth: true; spacing: 16
       ColumnLayout {
        Layout.fillWidth: true; spacing: 9
        T {text: "虚拟音频输入"; font.pixelSize: 11; color: window.muted}
        DeviceBox {Layout.fillWidth: true; model: bridge.inputs; enabled: !bridge.active; placeholder: "选择 BlackHole 输入"; currentIndex: indexOfValue(bridge.inputUid); onActivated: bridge.inputUid=currentValue}
        T {text: bridge.inputInfo; font.pixelSize: 11; color: window.muted}
       }
       T {text: "→"; color: window.mint; font.pixelSize: 18}
       ColumnLayout {
        Layout.fillWidth: true; spacing: 9
        T {text: "数字音频输出  ·  HDMI / S/PDIF"; color: window.muted; font.pixelSize: 11}
        DeviceBox {Layout.fillWidth: true; model: bridge.outputs; enabled: !bridge.active; placeholder: "选择数字输出"; currentIndex: indexOfValue(bridge.outputUid); onActivated: bridge.outputUid=currentValue}
        T {text: bridge.outputInfo; font.pixelSize: 10; color: bridge.canStart?window.mint:"#c8ad7d"; Layout.fillWidth: true; elide: Text.ElideRight}
       }
      }
      RowLayout {
       Layout.fillWidth: true
       T {text: "PCM  →  编码  →  IEC 61937"; color: "#73869e"; font.pixelSize: 10}
       Item {Layout.fillWidth: true}
       SmallButton {text: bridge.monitoring?"停止监听":"监听电平"; enabled: bridge.connected && (!bridge.active || bridge.monitoring) && bridge.inputUid!==""; onClicked: bridge.toggleMonitor()}
      }
     }
    }
   }
   Card {
    Layout.preferredWidth: 288; Layout.fillHeight: true
    ColumnLayout {
     anchors.fill: parent; anchors.margins: 20; spacing: 12
     RowLayout {T {text: "输入电平"; font.weight: Font.DemiBold} Item {Layout.fillWidth: true} T {text: "LIVE"; font.pixelSize: 9; font.letterSpacing: 1.7; color: bridge.active?window.mint:window.muted}}
     T {text: "真实输入 · dBFS"; font.pixelSize: 11; color: window.muted}
     RowLayout {
      Layout.fillHeight: true; Layout.fillWidth: true; spacing: 10
      Column {Layout.fillHeight: true; Layout.preferredWidth: 18
       Repeater {model: ["0","−12","−24","−36","−48","−60"]; T {height: (parent.height-14)/5; text: modelData; font.pixelSize: 8; color: "#71849e"}}
      }
      Repeater {
       model: ["FL","FR","C","LFE","SL","SR"]
       ColumnLayout {
        required property int index; required property string modelData
        Layout.fillHeight: true; Layout.fillWidth: true; spacing: 9
        property real db: bridge.levels[index]!==undefined?bridge.levels[index]:-60
        T {text: parent.db<=-60?"−∞":Math.round(parent.db); font.pixelSize: 9; color: parent.db>-3?"#f2ae8a":"#8ca2b7"; Layout.alignment: Qt.AlignHCenter}
        Rectangle {
         Layout.fillHeight: true; Layout.fillWidth: true; radius: 5; color: "#101c2c"; border.color: "#1c3042"; clip: true
         Rectangle {
          anchors.bottom: parent.bottom; width: parent.width; radius: 4
          height: Math.max(0,Math.min(1,(parent.parent.db+60)/60))*parent.height
          gradient: Gradient {GradientStop {position: 0; color: "#bcecd1"} GradientStop {position: 0.4; color: "#79dcbf"} GradientStop {position: 1; color: "#398e83"}}
          Behavior on height {NumberAnimation {duration: 75}}
         }
         Column {anchors.fill: parent; spacing: 0; Repeater {model: 24; Item {width: parent.width; height: parent.height/24; Rectangle {anchors.bottom: parent.bottom; width: parent.width; height: 2; color: "#a5101c2c"}}}}
        }
        T {text: modelData; font.pixelSize: 9; font.weight: Font.Medium; color: "#b7c4d5"; Layout.alignment: Qt.AlignHCenter}
       }
      }
     }
     Rectangle {Layout.fillWidth: true; height: 1; color: "#1cffffff"}
     T {text: bridge.monitoring || bridge.running?"正在读取输入设备":"点击「监听电平」查看输入"; font.pixelSize: 10; color: window.muted; Layout.alignment: Qt.AlignHCenter}
    }
   }
  }
  Card {
   Layout.fillWidth: true; implicitHeight: 82; Layout.minimumHeight: 82; color: bridge.running?"#20384c40":"#10ffffff"
   RowLayout {
    anchors.fill: parent; anchors.margins: 20; spacing: 15
    Rectangle {width: 40; height: 40; radius: 14; color: bridge.running?"#28564b":"#293449"; T {anchors.centerIn: parent; text: "↗"; font.pixelSize: 22; color: bridge.running?window.mint:window.muted}}
    ColumnLayout {Layout.fillWidth: true; spacing: 6; T {text: bridge.running?"直通已开启":"开始直通"; font.pixelSize: 16; font.weight: Font.DemiBold} T {text: bridge.detail; font.pixelSize: 11; color: window.muted; Layout.fillWidth: true; elide: Text.ElideRight}}
    T {text: bridge.active && !bridge.monitoring?"ON":"OFF"; font.pixelSize: 10; font.letterSpacing: 1.8; color: bridge.running?window.mint:window.muted}
    Toggle {checked: bridge.active && !bridge.monitoring; enabled: (bridge.active && !bridge.monitoring) || bridge.canStart; onClicked: bridge.toggle()}
   }
  }
  RowLayout {Layout.fillWidth: true; T {text: "原生 C++ 音频引擎  ·  应用与音频独立运行"; color: "#6f819a"; font.pixelSize: 10} Item {Layout.fillWidth: true} T {text: "0.1.0  /  macOS"; color: "#6f819a"; font.pixelSize: 10}}
 }
 Popup {
  id: settings; parent: Overlay.overlay; anchors.centerIn: parent; width: 640; height: Math.min(740,window.height-40); modal: true; focus: true; padding: 24
  visible: window.settingsOpen; onClosed: window.settingsOpen=false
  background: Rectangle {radius: 22; color: "#f41a2638"; border.color: "#43536a"}
  Overlay.modal: Rectangle {color: "#95080f1b"}
  ColumnLayout {
   anchors.fill: parent; spacing: 16
   RowLayout {T {text: "设置"; font.pixelSize: 24; font.weight: Font.DemiBold} Item {Layout.fillWidth: true} SmallButton {text: "完成"; onClicked: window.settingsOpen=false}}
   ScrollView {
    Layout.fillWidth: true; Layout.fillHeight: true; contentWidth: availableWidth; clip: true
    ColumnLayout {
     width: settings.availableWidth-4; spacing: 16
     T {text: "启动与连接"; font.weight: Font.DemiBold; color: window.mint}
     RowLayout {Layout.fillWidth: true; ColumnLayout {T {text: "登录时启动"} T {text: bridge.loginPending?"需要在系统登录项中批准":"由 macOS 管理，不修改系统音频设置"; color: window.muted; font.pixelSize: 11}} Item {Layout.fillWidth: true} Toggle {checked: bridge.launchAtLogin; onClicked: bridge.setLaunchAtLogin(checked)}}
     SmallButton {visible: bridge.loginPending; text: "打开系统登录项设置"; onClicked: bridge.openLoginSettings()}
     RowLayout {Layout.fillWidth: true; T {text: "启动后自动开启直通"; Layout.fillWidth: true} Toggle {checked: bridge.autoEncode; onClicked: bridge.autoEncode=checked}}
     RowLayout {Layout.fillWidth: true; T {text: "设备中断后尝试重新连接"; Layout.fillWidth: true} Toggle {checked: bridge.reconnect; onClicked: bridge.reconnect=checked}}
     Rectangle {Layout.fillWidth: true; height: 1; color: "#28384d"}
     T {text: "虚拟音频设备"; font.weight: Font.DemiBold; color: window.mint}
     T {text: "5.1 输入需要 BlackHole 16ch 等多声道版本，并设置为 48 kHz。\nBlackHole 2ch 可监听双声道，不能用于独立 5.1 编码。"; font.pixelSize: 12; color: window.muted; lineHeight: 1.5; wrapMode: Text.Wrap; Layout.fillWidth: true}
     RowLayout {SmallButton {text: "BlackHole 官网"; onClicked: bridge.openBlackHole()} SmallButton {text: "打开音频 MIDI 设置"; onClicked: bridge.openAudioSettings()}}
     T {text: "输入声道映射"; font.weight: Font.DemiBold; color: window.mint}
     T {text: "把每个逻辑声道对应到虚拟设备的输入通道。更改前请停止监听/直通。"; color: window.muted; font.pixelSize: 11; wrapMode: Text.Wrap; Layout.fillWidth: true}
     RowLayout {spacing: 12; Repeater {model: ["FL","FR","C","LFE","SL","SR"]; ColumnLayout {required property int index; required property string modelData; T {text: modelData; Layout.alignment: Qt.AlignHCenter; font.pixelSize: 11} DeviceBox {Layout.preferredWidth: 76; Layout.maximumWidth: 76; implicitHeight: 36; model: window.channelOptions; currentIndex: bridge.mapping[parent.index]; enabled: !bridge.active; onActivated: bridge.setMapping(parent.index,currentValue)}}}}
     Rectangle {Layout.fillWidth: true; height: 1; color: "#28384d"}
     T {text: "诊断"; font.weight: Font.DemiBold; color: window.mint}
     T {text: "AC-3 与 DTS 均存在编码成帧及设备缓冲延迟，不承诺 10 ms 以内。\nDTS 为 Beta；HDMI 与 S/PDIF 的功放解码及实际延迟需要分别实测。"; color: window.muted; font.pixelSize: 11; lineHeight: 1.5; wrapMode: Text.Wrap; Layout.fillWidth: true}
     RowLayout {SmallButton {text: "复制诊断"; onClicked: bridge.copyDiagnostics()} SmallButton {text: "日志文件夹"; onClicked: bridge.openLogs()} SmallButton {text: "重新连接引擎"; onClicked: bridge.restartEngine()}}
     T {visible: bridge.error!==""; text: bridge.error; color: "#e4b393"; wrapMode: Text.Wrap; Layout.fillWidth: true; font.pixelSize: 11}
     Item {height: 6}
    }
   }
  }
 }
}
