#include "platform/windows/audio_backend.h"
#include "core/encoder/live_encoder.h"
#include "logging/logging.h"
#include "config/config.h"
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QCryptographicHash>
#include <QDir>
#include <QLockFile>
#include <QLocalServer>
#include <QLocalSocket>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QTimer>
#include <atomic>
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <csignal>
#include <thread>
#include <spdlog/spdlog.h>
extern "C" {
#include <libavutil/avutil.h>
#include <libavcodec/avcodec.h>
}
#include "runtime_identity.h"
using namespace ac3dtsbridge;
namespace {
volatile std::sig_atomic_t interrupted=0;
void signalStop(int){interrupted=1;}
QJsonObject endpointJson(const windows::Endpoint& e) {
 QJsonArray mapping;for(int i:e.mapping)mapping.append(i);
 return {{"id",QString::fromStdWString(e.id)},{"name",QString::fromStdWString(e.name)},
 {"channels",e.channels},{"rate",e.rate},{"loopback",e.loopback},{"ac3",e.ac3},{"dts",e.dts},
 {"mapping",mapping},{"problem",QString::fromStdString(e.problem)}};
}
}
int main(int argc,char** argv) {
 QCoreApplication app(argc,argv);app.setApplicationName("AC3DTSBridgeEngine");app.setApplicationVersion(BRIDGE_VERSION);
 QCommandLineParser parser;parser.addHelpOption();parser.addVersionOption();
 parser.addOption({"dependency-info","Print exact runtime dependency details as JSON, without opening audio."});
 parser.addOption({"serve","Run the Windows audio and status IPC server."});
 parser.addOption({"ipc-name","Override pipe name for isolated tests.","name"});parser.process(app);
 const auto runtime=bridgeRuntimeInfo();
 auto dependencyInfo=[&] {auto info=QJsonObject{{"version",2},{"type","info"},{"ffmpeg",av_version_info()},{"ffmpegConfiguration",avcodec_configuration()},{"ffmpegLicense",avcodec_license()},{"qt",qVersion()},{"engine",BRIDGE_VERSION}};for(auto it=runtime.begin();it!=runtime.end();++it)info.insert(it.key(),it.value());return info;};
 if(parser.isSet("dependency-info")){auto bytes=QJsonDocument(dependencyInfo()).toJson(QJsonDocument::Compact);fprintf(stdout,"%s\n",bytes.constData());return runtime.value("firVerified").toBool()?0:2;}
 if(!parser.isSet("serve"))parser.showHelp(0);
 try {
  initializeLogging("AC3DTSBridgeEngine.log");
  spdlog::info("FIR=C2 release={} loaded_avcodec={} SHA256={} verified={}",BRIDGE_VERSION,runtime.value("loadedAvcodecPath").toString().toStdString(),runtime.value("avcodecSha256").toString().toStdString(),runtime.value("firVerified").toBool());
  if(!runtime.value("firVerified").toBool())throw std::runtime_error("C2 FFmpeg DLL path/hash mismatch; restore the release DLL");
  auto dir=dataDirectory();QLockFile lock(QDir(dir).filePath(parser.isSet("ipc-name")?"engine-test.lock":"engine.lock"));
  lock.setStaleLockTime(0);if(!lock.tryLock(0))return 0;
  auto sid=QString::fromStdWString(windows::currentUserSid()).toUtf8();
  QString name=parser.isSet("ipc-name")?parser.value("ipc-name"):"AC3DTSBridge.windows.v2."+QString::fromLatin1(QCryptographicHash::hash(sid,QCryptographicHash::Sha256).toHex().left(16));
  QLocalServer server;server.setSocketOptions(QLocalServer::UserAccessOption);
  windows::Stats stats;std::thread worker;QSet<QLocalSocket*> clients;QString mode,codec;bool shutdown=false;
  auto send=[](QLocalSocket* s,const QJsonObject& o){s->write(QJsonDocument(o).toJson(QJsonDocument::Compact)+"\n");};
  auto status=[&] {
   QJsonArray peaks;for(auto& peak:stats.peaks){float p=peak.exchange(0);peaks.append(p>0?std::clamp(20.0*std::log10(p),-60.0,3.0):-60.0);}
   QJsonArray outputPeaks,gains;for(auto& peak:stats.outputPeaks){float p=peak.exchange(0);outputPeaks.append(p>0?std::clamp(20.0*std::log10(p),-60.0,12.0):-60.0);}
   const auto mix=stats.mix.load();for(unsigned c=0;c<6;++c)gains.append(MixControls::db(mix,c));
   const double latency=stats.currentLatencyMs();const auto parts=stats.currentLatencyBreakdown();
   double partsSum=0;for(auto part:parts)partsSum+=part;
   const bool partsAvailable=parts[0]>=0 && latency>=0 && std::abs(partsSum-latency)<1e-6;
   QJsonObject latencyParts{{"available",partsAvailable}};
   if(partsAvailable) {
    const char* keys[]={"frameSpanMs","captureAndPcmWaitMs","encodeAndMuxMs","encodedQueueMs","outputLeadMs"};
    for(int i=0;i<5;++i)latencyParts.insert(keys[i],parts[i]);
   }
   return QJsonObject{{"version",2},{"state",stats.state.load()},{"active",stats.active.load()},{"mode",mode},{"codec",codec},
    {"peaks",peaks},{"outputPeaks",outputPeaks},{"outputClips",int(stats.outputClips.load())},{"gainDb",gains},{"soloMask",int(MixControls::solo(mix))},
    {"error",QString::fromStdString(stats.getError())},{"dtsAvailable",codecAvailable("dts")},
    {"ac3Available",codecAvailable("ac3")},{"packets",double(stats.packets.load())},{"inputDrops",double(stats.inputDrops.load())},
    {"underruns",double(stats.underruns.load())},{"trimmedFrames",double(stats.trimmedFrames.load())},{"queuedFrames",stats.queuedFrames.load()},
    {"outputBufferFrames",stats.outputBufferFrames.load()},{"captureBufferFrames",stats.captureBufferFrames.load()},{"targetBursts",stats.targetBursts.load()},
    {"latencyMs",latency},{"latencyScope","capture-to-iec-output"},{"latencyBreakdown",latencyParts},
    {"capturePeriodFramesAtOpen",stats.capturePeriodFramesAtOpen.load()},{"capturePacketMaxFrames",stats.capturePacketMaxFrames.load()},
    {"primeSourceFrames",stats.primeSourceFrames.load()},{"ac3GamingRequested",stats.ac3GamingRequested.load()},
    {"ac3GamingActive",stats.ac3GamingActive.load()},{"ac3GamingFallback",stats.ac3GamingFallback.load()}};
  };
  auto devices=[&] {
   auto list=windows::enumerateDevices();QJsonArray inputs,outputs;
   for(const auto& e:list.inputs)inputs.append(endpointJson(e));for(const auto& e:list.outputs)outputs.append(endpointJson(e));
   return QJsonObject{{"version",2},{"type","devices"},{"inputs",inputs},{"outputs",outputs}};
  };
  QObject::connect(&server,&QLocalServer::newConnection,&app,[&]{
   while(auto* socket=server.nextPendingConnection()) {
    clients.insert(socket);socket->setReadBufferSize(65537);
    QObject::connect(socket,&QLocalSocket::disconnected,&app,[&,socket]{clients.remove(socket);socket->deleteLater();});
    auto readRequests=[&,socket]{
     if(socket->bytesAvailable()>65536){socket->abort();return;}
     while(socket->canReadLine()) {
      QJsonParseError error;auto doc=QJsonDocument::fromJson(socket->readLine(),&error);auto request=doc.object();
      if(error.error!=QJsonParseError::NoError || !doc.isObject() || request.value("version").toInt()!=2) {send(socket,{{"version",2},{"error","Malformed JSON or unsupported protocol"}});continue;}
      const auto command=request.value("command").toString();
      try {
       if(command=="status"){send(socket,status());continue;}
       if(command=="devices"){if(stats.active.load())throw std::runtime_error("Stop the session before rescanning devices");send(socket,devices());continue;}
       if(command=="info") {send(socket,dependencyInfo());continue;}
       if(command=="mix") {
        const auto values=request.value("gainDb").toArray();const auto mask=request.value("soloMask");
        if(values.size()!=6 || !mask.isDouble() || mask.toDouble()!=mask.toInt(-1) || mask.toInt(-1)<0 || mask.toInt()>63)throw std::runtime_error("Six gains and a valid solo mask required");
        std::array<double,6> gains{};for(int c=0;c<6;++c){if(!values[c].isDouble())throw std::runtime_error("Invalid channel gain");gains[c]=values[c].toDouble();}
        stats.mix.set(gains,unsigned(mask.toInt()));send(socket,status());continue;
       }
       if(command=="clear-clips") {
        const auto mask=request.value("mask");
        if(!mask.isDouble() || mask.toDouble()!=mask.toInt(-1) || mask.toInt(-1)<0 || mask.toInt()>63)throw std::runtime_error("Invalid clip reset mask");
        stats.outputClips.fetch_and(~unsigned(mask.toInt()));send(socket,status());continue;
       }
       if(command=="stop" || command=="shutdown"){stats.cancel.store(true);shutdown=shutdown || command=="shutdown";continue;}
       if(command!="start" && command!="monitor")throw std::runtime_error("Unknown command");
       if(shutdown || stats.active.load())throw std::runtime_error("Stop current session before starting another");
       if(worker.joinable())worker.join();
       windows::SessionConfig config;config.inputId=request.value("inputId").toString().toStdWString();config.outputId=request.value("outputId").toString().toStdWString();
       config.codec=request.value("codec").toString("ac3").toStdString();config.loopback=request.value("loopback").toBool();
       config.monitorOnly=command=="monitor";config.reconnect=request.value("reconnect").toBool();
       if(request.contains("ac3Gaming") && !request.value("ac3Gaming").isBool())throw std::runtime_error("AC3 gaming option must be boolean");
       config.ac3Gaming=!config.monitorOnly && request.value("ac3Gaming").toBool(false);
       if(config.inputId.empty() || (!config.monitorOnly && config.outputId.empty()))throw std::runtime_error("Select exact input/output endpoints");
       if(!config.monitorOnly && config.loopback && config.inputId==config.outputId)throw std::runtime_error("Loopback input cannot be the same endpoint as exclusive output");
       if(!config.monitorOnly && !codecAvailable(config.codec))throw std::runtime_error("Encoder not available");
       auto mapping=request.value("mapping").toArray();QSet<int> used;
       if(mapping.size()!=6)throw std::runtime_error("Six channel assignments required");
       for(int i=0;i<6;++i){int n=mapping[i].toInt(-1);if(n<0 || n>=32 || !mapping[i].isDouble() || mapping[i].toDouble()!=n || used.contains(n))throw std::runtime_error("Invalid or duplicate channel mapping");config.mapping[i]=n;used.insert(n);}
       mode=command;codec=QString::fromStdString(config.codec);stats.cancel.store(false);stats.active.store(true);stats.state.store(1);stats.setError("");
       try{worker=std::thread(windows::runSession,config,std::ref(stats));}catch(...){stats.active.store(false);stats.state.store(4);throw;}
      }catch(const std::exception& ex){send(socket,{{"version",2},{"error",ex.what()}});}
     }
    };
    QObject::connect(socket,&QLocalSocket::readyRead,&app,readRequests);
    // A client may write immediately after connecting, before readyRead is
    // attached. Drain bytes already buffered instead of waiting for another write.
    if(socket->bytesAvailable())QTimer::singleShot(0,socket,readRequests);
    send(socket,status());
   }
  });
  if(!server.listen(name))throw std::runtime_error("Cannot listen on per-user control pipe");
  std::signal(SIGINT,signalStop);std::signal(SIGTERM,signalStop);
  QTimer timer;int previous=-1,diagnosticTicks=0;
  QObject::connect(&timer,&QTimer::timeout,&app,[&]{
   if(interrupted){shutdown=true;stats.cancel.store(true);}
   auto message=status();const auto snapshot=clients;
   for(auto* client:snapshot){if(client->bytesToWrite()>65536)client->abort();else send(client,message);}
   if(previous!=stats.state.load()){previous=stats.state.load();spdlog::info("State {}: {}",previous,stats.getError());}
   if(++diagnosticTicks>=100) {
    diagnosticTicks=0;
    if(stats.active.load())spdlog::info("Audio buffers: input={} output={} targetBursts={} pcm={} packets={} underruns={} trimmed={} drops={}",
     stats.captureBufferFrames.load(),stats.outputBufferFrames.load(),stats.targetBursts.load(),stats.queuedFrames.load(),
     stats.packets.load(),stats.underruns.load(),stats.trimmedFrames.load(),stats.inputDrops.load());
   }
   if(!stats.active.load() && worker.joinable())worker.join();
   if(shutdown && !stats.active.load())app.quit();
  });timer.start(50);
  spdlog::info("Windows engine {} FFmpeg {}",BRIDGE_VERSION,av_version_info());
  int rc=app.exec();stats.cancel.store(true);if(worker.joinable())worker.join();
  const auto remaining=clients;for(auto* client:remaining){QObject::disconnect(client,nullptr,&app,nullptr);client->abort();delete client;}
  clients.clear();server.close();spdlog::shutdown();return rc;
 }catch(const std::exception& ex){fprintf(stderr,"Engine failed: %s\n",ex.what());return 1;}
}
