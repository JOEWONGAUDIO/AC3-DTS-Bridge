#include "bridge_model.h"
#include "native_mac.h"
#include "platform/macos/device_probe.h"
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QPointer>
#include <QSet>
#include <algorithm>
#include <QJsonDocument>
#include <QJsonArray>
#include <QProcess>
#include <QUrl>
#include <QSysInfo>
#include <QFutureWatcher>
#include <QtConcurrent>
#include <cmath>
#include <unistd.h>
namespace {
QString socketName(){return "AC3DTSBridge.engine.v2."+QString::number(getuid());}
QVariantMap selected(const QVariantList& list,const QString& uid) {for(const auto& d:list) if(d.toMap().value("uid").toString()==uid) return d.toMap(); return {};}
}
BridgeModel::BridgeModel(QObject* parent):QObject(parent) {
 root_=QDir::homePath()+"/Library/Application Support/AC3-DTS Bridge"; QDir().mkpath(root_+"/logs");
 QFile::setPermissions(root_,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner);
 for(int i=0;i<6;++i) {levels_.append(-60.0); mapping_.append(i);}
 loginStatus_=bridge_native::loginStatus();
 load(); pendingAutoEncode_=autoEncode_;
 saveTimer_.setSingleShot(true); saveTimer_.setInterval(150); connect(&saveTimer_,&QTimer::timeout,this,&BridgeModel::save);
 connect(&socket_,&QLocalSocket::connected,this,[this]{lastStatus_.restart(); emit changed();});
 connect(&socket_,&QLocalSocket::disconnected,this,[this]{
  connected_=false; active_=false; dts_=false; state_=0; mode_.clear(); pending_.clear();
  if(!quitting_) engineError_="后台引擎已断开，请在设置中重新连接。";
  for(auto& x:levels_) x=-60.0; emit changed(); emit levelsChanged();
 });
 connect(&socket_,&QLocalSocket::errorOccurred,this,[this](QLocalSocket::LocalSocketError){
  if(connected_) {connected_=false; active_=false; dts_=false; pending_.clear(); engineError_="后台连接出现错误，请重新连接引擎。"; emit changed();}
 });
 socket_.setReadBufferSize(65537);
 connect(&socket_,&QLocalSocket::readyRead,this,[this] {
  if(socket_.bytesAvailable()>65536) {socket_.abort(); error_="后台状态消息过大"; emit changed(); return;}
  while(socket_.canReadLine()) {
   QJsonParseError parse; auto document=QJsonDocument::fromJson(socket_.readLine(),&parse); auto data=document.object();
   if(parse.error!=QJsonParseError::NoError || !document.isObject() || data.value("version").toInt()!=2 ||
      !data.value("state").isDouble() || data.value("state").toInt(-1)<0 || data.value("state").toInt()>5 || !data.value("active").isBool()) {
    error_="后台返回了无效状态，请重新连接引擎。"; socket_.abort(); emit changed(); return;
   }
   connected_=true; lastStatus_.restart();
   state_=data.value("state").toInt(); mode_=data.value("mode").toString(); active_=data.value("active").toBool(); dts_=data.value("dtsAvailable").toBool();
   const auto rawError=data.value("error").toString(); metrics_=data;
   engineError_=rawError;
   auto peaks=data.value("peaks").toArray();
   if(peaks.size()==6) for(int i=0;i<6;++i) {
    const double value=peaks[i].toDouble(-60);
    levels_[i]=std::max(std::isfinite(value)?std::clamp(value,-60.0,3.0):-60.0,levels_[i].toDouble()-4.0);
   }
   emit levelsChanged(); emit changed();
   if(active_) pendingAutoEncode_=false; else maybeAutoStart();
   if(!active_ && !pending_.isEmpty()) {auto p=pending_; pending_.clear(); QTimer::singleShot(0,this,[this,p]{requestSession(p);});}
  }
 });
 reconnectTimer_.setInterval(1000);
 connect(&reconnectTimer_,&QTimer::timeout,this,[this]{
  if(quitting_) return;
  if(socket_.state()==QLocalSocket::ConnectedState && lastStatus_.isValid() && lastStatus_.elapsed()>3000) {engineError_="后台引擎无响应，请重新连接。"; socket_.abort();}
  if(socket_.state()==QLocalSocket::UnconnectedState) socket_.connectToServer(socketName());
 });
 reconnectTimer_.start(); socket_.connectToServer(socketName());
 QTimer::singleShot(600,this,[this]{if(!connected_) restartEngine();});
 refreshDevices();
 auto* poll=new QTimer(this); poll->setInterval(5000); connect(poll,&QTimer::timeout,this,&BridgeModel::refreshDevices); poll->start();
}
BridgeModel::~BridgeModel() {
 saveTimer_.stop(); reconnectTimer_.stop();
 QObject::disconnect(&socket_,nullptr,this,nullptr); socket_.abort();
}
void BridgeModel::load() {
 QFile file(root_+"/config.json"); if(!file.exists()) return;
 if(!file.open(QIODevice::ReadOnly)) {configReadOnly_=true; error_="无法读取配置文件；原文件不会被覆盖。"; return;}
 if(file.size()>1024*1024) {configReadOnly_=true; error_="配置文件过大，已保留原文件。"; return;}
 QJsonParseError parse; auto document=QJsonDocument::fromJson(file.readAll(),&parse);
 if(parse.error!=QJsonParseError::NoError || !document.isObject() || document.object().value("schemaVersion").toInt()!=2) {
  configReadOnly_=true; error_="配置版本不兼容或文件损坏；原文件保持不变，本次更改不会覆盖它。"; return;
 }
 auto c=document.object(); inputUid_=c.value("inputUid").toString(); outputUid_=c.value("outputUid").toString();
 codec_=c.value("codec").toString("ac3"); if(codec_!="ac3" && codec_!="dts") codec_="ac3";
 autoEncode_=c.value("autoEncode").toBool(); reconnect_=c.value("reconnect").toBool(true);
 auto map=c.value("mapping").toArray(); QSet<int> used;
 if(map.size()==6) {bool valid=true; for(const auto& m:map) {int n=m.toInt(-1); if(n<0 || n>=64 || used.contains(n)) valid=false; used.insert(n);} if(valid) mapping_=map.toVariantList();}
}
void BridgeModel::save() {
 if(configReadOnly_) {error_="配置文件需要修复；为保留原文件，本次设置未写入磁盘。"; emit changed(); return;}
 QJsonObject c{{"schemaVersion",2},{"codec",codec_},{"inputUid",inputUid_},{"outputUid",outputUid_},
  {"autoEncode",autoEncode_},{"reconnect",reconnect_},{"mapping",QJsonArray::fromVariantList(mapping_)}};
 QSaveFile file(root_+"/config.json");
 if(!file.open(QIODevice::WriteOnly)) {error_="无法保存配置文件"; emit changed(); return;}
 auto bytes=QJsonDocument(c).toJson(); if(file.write(bytes)!=bytes.size() || !file.commit()) {error_="配置保存失败"; emit changed();}
 else QFile::setPermissions(root_+"/config.json",QFile::ReadOwner|QFile::WriteOwner);
}
void BridgeModel::send(const QString& command) {
 if(!connected_) {error_="后台引擎未连接，请在设置中重新连接。"; emit changed(); return;}
 QJsonObject c{{"version",2},{"command",command},{"codec",codec_},{"inputUid",inputUid_},{"outputUid",outputUid_},
  {"mapping",QJsonArray::fromVariantList(mapping_)},{"reconnect",reconnect_}};
 socket_.write(QJsonDocument(c).toJson(QJsonDocument::Compact)+"\n");
}
void BridgeModel::requestSession(const QString& mode) {
 if(quitting_ || permissionPending_) return;
 if(mode=="start" && !canStart()) {error_="输入需至少 6 声道 / 48 kHz，输出需支持压缩载波。"; emit changed(); return;}
 if(mode=="monitor" && (active_ || selected(inputs_,inputUid_).isEmpty())) return;
 permissionPending_=true; QPointer<BridgeModel> self(this);
 bridge_native::requestAudioPermission([self,mode](bool allowed){
  if(!self) return; self->permissionPending_=false;
  if(self->quitting_) return;
  if(!allowed) {self->error_="请在系统设置 → 隐私与安全性 → 麦克风中允许音频输入。"; emit self->changed(); return;}
  if(mode=="start" && !self->canStart()) {self->error_="设备状态已变化，请检查输入和输出后重试。"; emit self->changed(); return;}
  if(!self->configReadOnly_) self->error_.clear(); self->send(mode);
 });
}
void BridgeModel::toggle() {pendingAutoEncode_=false; if(active_ && !monitoring()) {pending_.clear(); send("stop");} else if(monitoring()) {pending_="start"; send("stop");} else requestSession("start");}
void BridgeModel::toggleMonitor() {pendingAutoEncode_=false; if(active_) {pending_.clear(); send("stop");} else if(!inputUid_.isEmpty()) requestSession("monitor");}
void BridgeModel::refreshDevices() {
 if(refreshing_ || quitting_) return; refreshing_=true;
 auto* watcher=new QFutureWatcher<QVariantMap>(this);
 connect(watcher,&QFutureWatcher<QVariantMap>::finished,this,[this,watcher] {
  auto result=watcher->result(); watcher->deleteLater(); refreshing_=false;
  loginStatus_=bridge_native::loginStatus();
  if(quitting_) return;
  if(result.contains("error")) {error_=result.value("error").toString(); emit changed(); return;}
  inputs_=result.value("inputs").toList(); outputs_=result.value("outputs").toList();
  if(!initialized_) {
   initialized_=true;
   if(inputUid_.isEmpty()) for(const auto& value:inputs_) if(value.toMap().value("blackhole").toBool()) {inputUid_=value.toMap().value("uid").toString(); break;}
   if(outputUid_.isEmpty()) for(const auto& value:outputs_) if(value.toMap().value("compatible").toBool()) {outputUid_=value.toMap().value("uid").toString(); break;}

  }
  updateReadiness(); emit changed(); maybeAutoStart();
 });
 watcher->setFuture(QtConcurrent::run([] {
  QVariantList inputs,outputs;
  try {for(const auto& d:ac3dtsbridge::macos::enumerateDevices()) {
   QVariantMap m{{"uid",QString::fromStdString(d.uid)},{"name",QString::fromStdString(d.name)},
    {"channels",int(d.inputChannels)},{"rate",d.sampleRate},{"blackhole",d.uid.rfind("BlackHole",0)==0},
    {"complete",d.errors.empty()},{"compatible",false}};
   if(d.inputChannels) inputs.append(m);
   bool compatible=false;
   if(d.outputStreams.size()==1 && d.errors.empty()) for(const auto& f:d.outputStreams[0].physicalFormats) if(ac3dtsbridge::macos::isUsableAc3Carrier(f))
    for(const auto& v:d.outputStreams[0].virtualFormats) if(ac3dtsbridge::macos::isUsableAc3Carrier(v) &&
      f.format.mFormatFlags==v.format.mFormatFlags && f.format.mBytesPerPacket==v.format.mBytesPerPacket && f.format.mFramesPerPacket==v.format.mFramesPerPacket) compatible=true;
   m["compatible"]=compatible; m["channels"]=int(d.outputChannels);
   if(d.outputChannels) outputs.append(m);
  }} catch(const std::exception& e) {return QVariantMap{{"error",QString::fromUtf8(e.what())}};}
  return QVariantMap{{"inputs",inputs},{"outputs",outputs}};
 }));
}
void BridgeModel::maybeAutoStart() {
 if(pendingAutoEncode_ && initialized_ && !active_ && canStart()) {
  pendingAutoEncode_=false; QTimer::singleShot(0,this,[this]{if(!active_ && !quitting_) requestSession("start");});
 }
}

void BridgeModel::updateReadiness() {
 auto in=selected(inputs_,inputUid_),out=selected(outputs_,outputUid_);
 inputInfo_=in.isEmpty()?"未找到虚拟输入":QString("%1 声道  ·  %2 kHz").arg(in.value("channels").toInt()).arg(in.value("rate").toDouble()/1000,0,'g',5);
 outputInfo_=out.isEmpty()?"请选择数字输出":out.value("compatible").toBool()?"压缩载波可用 · 功放解码需实测":"当前仅报告 PCM · 不可直通";
}
bool BridgeModel::canStart() const {
 auto in=selected(inputs_,inputUid_),out=selected(outputs_,outputUid_);
 bool mapValid=mapping_.size()==6; QSet<int> used; for(const auto& v:mapping_) {const int n=v.toInt(); if(n<0 || n>=in.value("channels").toInt() || used.contains(n)) mapValid=false; used.insert(n);}
 return !quitting_ && !permissionPending_ && connected_ && in.value("complete").toBool() && in.value("channels").toInt()>=6 && in.value("rate").toDouble()==48000 && out.value("compatible").toBool() && mapValid && (codec_=="ac3" || dts_);
}
QString BridgeModel::status() const {
 if(!connected_) return "连接引擎中";
 switch(state_) {case 1:return "正在启动"; case 2:return "监听输入"; case 3:return "直通运行中"; case 4:return "需要检查"; case 5:return "正在重连"; default:return "待机";}
}
QString BridgeModel::detail() const {
 if(!error_.isEmpty()) return error_;
 if(!engineError_.isEmpty()) {
  if(engineError_.contains("6 input channels")) return "5.1 直通需要至少六个输入声道，请选择 BlackHole 多声道版本。";
  if(engineError_.contains("48 kHz") || engineError_.contains("sample rate")) return "输入设备需要设置为 48 kHz，请在音频 MIDI 设置中检查。";
  if(engineError_.contains("compressed carrier") || engineError_.contains("PCM conversion")) return "所选输出未提供可用的压缩直通格式，请选择兼容的数字输出。";
  if(engineError_.contains("disconnected") || engineError_.contains("missing")) return "音频设备已断开，请检查原设备的连接。";
  if(engineError_.contains("owned") || engineError_.contains("in use") || engineError_.contains("exclusive")) return "所选输出暂时被占用，请关闭其他音频应用后重试。";
  return "音频链路未就绪，请在设置中查看诊断。";
 }
 if(running()) return "正在编码并输出 IEC 载波；功放解码需由实际设备确认。";
 if(monitoring()) return "仅监听输入电平，没有向功放输出音频。";
 if(!canStart()) return "准备好多声道输入和兼容数字输出后，即可开始。";
 return "链路已就绪。开启直通，连接你的环绕声。";
}
void BridgeModel::setInputUid(const QString& v) {if(active_ || v==inputUid_) return; inputUid_=v; updateReadiness(); saveTimer_.start(); emit changed();}
void BridgeModel::setOutputUid(const QString& v) {if(active_ || v==outputUid_) return; outputUid_=v; updateReadiness(); saveTimer_.start(); emit changed();}
void BridgeModel::setCodec(const QString& v) {if(active_ || (v!="ac3" && v!="dts") || (v=="dts" && !dts_)) return; codec_=v; saveTimer_.start(); emit changed();}
void BridgeModel::setMapping(int channel,int source) {if(active_ || channel<0 || channel>=6 || source<0 || source>63) return; mapping_[channel]=source; saveTimer_.start(); emit changed();}
void BridgeModel::setAutoEncode(bool v){autoEncode_=v; pendingAutoEncode_=false; saveTimer_.start(); emit changed();}
void BridgeModel::setReconnect(bool v){reconnect_=v; saveTimer_.start(); emit changed();}
bool BridgeModel::launchAtLogin() const {return loginStatus_==1;}
bool BridgeModel::loginPending() const {return loginStatus_==2;}
void BridgeModel::setLaunchAtLogin(bool v) {auto e=bridge_native::setLogin(v); loginStatus_=bridge_native::loginStatus(); if(!e.isEmpty()) error_="登录项设置失败："+e; emit changed();}
void BridgeModel::openLoginSettings(){bridge_native::openLoginSettings();}
void BridgeModel::openAudioSettings(){QDesktopServices::openUrl(QUrl::fromLocalFile("/System/Applications/Utilities/Audio MIDI Setup.app"));}
void BridgeModel::openBlackHole(){QDesktopServices::openUrl(QUrl("https://existential.audio/blackhole/"));}
void BridgeModel::openLogs(){QDesktopServices::openUrl(QUrl::fromLocalFile(root_+"/logs"));}
QString BridgeModel::diagnostics() const {return "AC3-DTS Bridge 0.1.0\n"+QSysInfo::prettyProductName()+" / "+QSysInfo::currentCpuArchitecture()+"\nQt "+QT_VERSION_STR+"\nInput UID: "+inputUid_+"\nOutput UID: "+outputUid_+"\nCodec: "+codec_+"\nConfig: "+root_+"/config.json\nConfig protected: "+(configReadOnly_?"yes":"no")+"\n"+inputInfo_+"\n"+outputInfo_+"\n"+QString::fromUtf8(QJsonDocument(metrics_).toJson(QJsonDocument::Indented));}
void BridgeModel::copyDiagnostics(){QApplication::clipboard()->setText(diagnostics());}
void BridgeModel::clearError(){error_.clear(); emit changed();}
void BridgeModel::quit(){if(quitting_) return; quitting_=true; pending_.clear(); saveTimer_.stop(); save(); if(connected_) {send("shutdown"); socket_.flush(); socket_.waitForBytesWritten(200);} emit changed(); emit requestQuit();}
void BridgeModel::restartEngine() {
 if(connected_) return;
 auto path=QCoreApplication::applicationDirPath()+"/AC3DTSBridgeEngine";
 if(!QFile::exists(path)) {error_="找不到后台引擎，请重新安装完整 App。"; emit changed(); return;}
 if(socket_.state()!=QLocalSocket::UnconnectedState) socket_.abort();
 QProcess process;
 process.setProgram(path);
 process.setStandardErrorFile(root_+"/logs/engine-stderr.log",QIODevice::Append);
 process.setStandardOutputFile(QProcess::nullDevice());
 if(!process.startDetached()) {error_="无法启动后台引擎"; emit changed();}
 else {if(!configReadOnly_) error_.clear(); engineError_.clear(); socket_.connectToServer(socketName()); emit changed();}
}
