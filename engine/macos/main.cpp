#include "audio_session.h"
#include "core/encoder/live_encoder.h"
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QTimer>
#include <QSet>
#include <QStandardPaths>
#include <thread>
#include <algorithm>
#include <cmath>
#include <atomic>
#include <csignal>
#include <spdlog/spdlog.h>
#include <unistd.h>
#include <spdlog/async.h>
#include <spdlog/sinks/rotating_file_sink.h>
using namespace ac3dtsbridge;
namespace {
volatile std::sig_atomic_t stopRequested=0;
void requestStop(int) {stopRequested=1;}
}
QString engineSocketName() {return "AC3DTSBridge.engine.v2."+QString::number(getuid());}
int main(int argc,char** argv) {
 QCoreApplication app(argc,argv); app.setApplicationName("AC3-DTS Bridge"); app.setOrganizationName("AC3DTSBridge");
 QCommandLineParser parser; parser.addHelpOption();
 parser.addOption({"ipc-name","Override local control socket for isolated CLI/debug runs.","name"});
 parser.addOption({"data-dir","Override app data directory for isolated CLI/debug runs.","path"});
 parser.process(app);
 const QString ipcName=parser.isSet("ipc-name")?parser.value("ipc-name"):engineSocketName();
 if(ipcName.isEmpty()) return 2;
 const auto dir=parser.isSet("data-dir")?QFileInfo(parser.value("data-dir")).absoluteFilePath():QDir::homePath()+"/Library/Application Support/AC3-DTS Bridge";
 if(!QDir().mkpath(dir+"/logs")) return 2;
 QLockFile lock(dir+"/engine.lock"); lock.setStaleLockTime(0); if(!lock.tryLock(0)) return 0;
 QFile::setPermissions(dir,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner);
 spdlog::init_thread_pool(4096,1);
 auto log=spdlog::rotating_logger_mt<spdlog::async_factory>("engine",(dir+"/logs/engine.log").toStdString(),2*1024*1024,3);
 spdlog::set_default_logger(log); spdlog::flush_every(std::chrono::seconds(2));
 QLocalServer server; server.setSocketOptions(QLocalServer::UserAccessOption);
 QLocalServer::removeServer(ipcName);
 if(!server.listen(ipcName)) return 2;
 std::signal(SIGINT,requestStop); std::signal(SIGTERM,requestStop);
 LiveStats stats; std::thread worker; QSet<QLocalSocket*> clients; bool shuttingDown=false; QString sessionMode;
 auto status=[&] {
  QJsonArray peaks;
  for(auto& value:stats.peaks) {float p=value.exchange(0); peaks.append(p>0?std::clamp(20.0*std::log10(p),-60.0,3.0):-60.0);}
  return QJsonObject{{"version",2},{"mode",sessionMode},{"state",stats.state.load()},{"active",stats.active.load()},
   {"peaks",peaks},{"error",QString::fromStdString(stats.getError())},{"dtsAvailable",codecAvailable("dts")},
   {"packets",double(stats.packets.load())},{"inputDrops",double(stats.inputDrops.load())},
   {"underruns",double(stats.underruns.load())},{"trimmedFrames",double(stats.trimmedFrames.load())},{"queuedFrames",stats.queuedFrames.load()}};
 };
 auto send=[](QLocalSocket* socket,const QJsonObject& data) {socket->write(QJsonDocument(data).toJson(QJsonDocument::Compact)+"\n");};
 QObject::connect(&server,&QLocalServer::newConnection,&app,[&] {
  while(auto* socket=server.nextPendingConnection()) {
   clients.insert(socket); socket->setReadBufferSize(65537);
   QObject::connect(socket,&QLocalSocket::disconnected,&app,[&,socket]{clients.remove(socket); socket->deleteLater();});
   QObject::connect(socket,&QLocalSocket::readyRead,&app,[&,socket] {
    if(socket->bytesAvailable()>65536) {socket->abort(); return;}
    while(socket->canReadLine()) {
     QJsonParseError parse; const auto document=QJsonDocument::fromJson(socket->readLine(),&parse); auto command=document.object();
     if(parse.error!=QJsonParseError::NoError || !document.isObject() || command.value("version").toInt()!=2) {send(socket,{{"version",2},{"error","Unsupported protocol or malformed JSON"}}); continue;}
     auto name=command.value("command").toString();
     if(name=="stop" || name=="shutdown") {stats.cancel.store(true); shuttingDown=shuttingDown || name=="shutdown";}
     else if(name=="start" || name=="monitor") {
      if(shuttingDown) {send(socket,{{"version",2},{"error","Engine is shutting down"}}); continue;}
      if(stats.active.load()) {stats.setError("Stop the current session before changing modes"); continue;}
      if(worker.joinable()) worker.join();
      try {
       SessionConfig config; config.inputUid=command.value("inputUid").toString().toStdString();
       config.outputUid=command.value("outputUid").toString().toStdString(); config.codec=command.value("codec").toString("ac3").toStdString();
       config.monitorOnly=name=="monitor"; config.reconnect=command.value("reconnect").toBool();
       if(config.inputUid.empty() || (!config.monitorOnly && config.outputUid.empty())) throw std::runtime_error("Select input and output devices");
       if(!codecAvailable(config.codec)) throw std::runtime_error("Selected codec is unavailable");
       auto mapping=command.value("mapping").toArray(); QSet<int> used;
       if(mapping.size()!=6) throw std::runtime_error("Six channel assignments are required");
       for(int i=0;i<6;++i) {int m=mapping[i].toInt(-1); if(m<0 || m>=64 || used.contains(m)) throw std::runtime_error("Invalid or duplicated channel assignments"); config.mapping[i]=m; used.insert(m);}
       sessionMode=name; stats.cancel.store(false); stats.active.store(true); stats.state.store(1); stats.setError("");
       stats.inputDrops=0; stats.underruns=0; stats.trimmedFrames=0; stats.packets=0;
       spdlog::info("Session requested codec={} monitor={}",config.codec,config.monitorOnly);
       worker=std::thread([config,&stats] {
        try {runSession(config,stats);} catch(const std::exception& e) {stats.setError(e.what()); stats.state=4; stats.active=false;} catch(...) {stats.setError("Unexpected audio worker failure"); stats.state=4; stats.active=false;}
       });
      } catch(const std::exception& e) {stats.setError(e.what()); stats.state=4; stats.active=false;}
     } else if(name!="status") {send(socket,{{"version",2},{"error","Unknown command"}});}
    }
   });
  }
 });
 QTimer timer; int oldState=-1;
 QObject::connect(&timer,&QTimer::timeout,&app,[&] {
  if(stopRequested) {stats.cancel.store(true); shuttingDown=true;}
  auto data=status();
  if(oldState!=stats.state.load()) {oldState=stats.state.load(); spdlog::info("State {} {}",oldState,stats.getError());}
  const auto snapshot=clients;
  for(auto* client:snapshot) {
   if(client->bytesToWrite()>65536) {client->abort(); continue;} send(client,data);
  }
  if(!stats.active.load() && worker.joinable()) worker.join();
  if(shuttingDown && !stats.active.load()) app.quit();
 }); timer.start(50);
 int rc=app.exec(); stats.cancel=true; if(worker.joinable()) worker.join();
 const auto remaining=clients;
 for(auto* client:remaining) {QObject::disconnect(client,nullptr,&app,nullptr); client->abort(); delete client;}
 clients.clear(); server.close(); QLocalServer::removeServer(ipcName); spdlog::shutdown(); return rc;
}
