#include <cstdio>
#include <exception>
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QLocalServer>
#include <QLocalSocket>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include "ipc/protocol.h"
#include "config/config.h"
#include "logging/logging.h"
#include <spdlog/spdlog.h>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libswresample/swresample.h>
}
int main(int argc,char** argv) {
 QCoreApplication app(argc,argv); app.setApplicationName("AC3DTSBridgeEngine"); app.setApplicationVersion(BRIDGE_VERSION);
 QCommandLineParser parser; parser.addHelpOption(); parser.addVersionOption();
 parser.addOption({"serve","Run Phase 0 status IPC server (no audio)."}); parser.process(app);
 try {
 ac3dtsbridge::initializeLogging("AC3DTSBridgeEngine.log");
 QObject::connect(&app,&QCoreApplication::aboutToQuit,[]{ spdlog::shutdown(); });
 auto config=ac3dtsbridge::Config::load(); Q_UNUSED(config);
 spdlog::info("Engine {} FFmpeg {} avcodec {} avformat {} swresample {}",BRIDGE_VERSION,av_version_info(),avcodec_version(),avformat_version(),swresample_version());
 if(!parser.isSet("serve")) { parser.showHelp(0); }
 QLocalServer server; server.setSocketOptions(QLocalServer::UserAccessOption);
 // Never remove a live server endpoint belonging to another instance.
 if(!server.listen(ac3dtsbridge::ipc::serverName())) { spdlog::error("IPC server unavailable"); return 2; }
 QObject::connect(&server,&QLocalServer::newConnection,&app,[&] {
 while(auto* socket=server.nextPendingConnection()) {
 socket->setReadBufferSize(ac3dtsbridge::ipc::maxMessageBytes+1);
 auto* timer=new QTimer(socket); timer->setSingleShot(true);
 QObject::connect(timer,&QTimer::timeout,socket,&QLocalSocket::abort); timer->start(5000);
 QObject::connect(socket,&QLocalSocket::disconnected,socket,&QObject::deleteLater);
 QObject::connect(socket,&QLocalSocket::readyRead,socket,[socket] {
 if(socket->bytesAvailable()>ac3dtsbridge::ipc::maxMessageBytes) {socket->abort(); return;}
 if(!socket->canReadLine()) return;
 auto request=QJsonDocument::fromJson(socket->readLine()).object();
 bool valid=request.value("version").toInt()==1 && request.value("command").toString()=="status";
 QJsonObject reply{{"version",1},{"ok",valid},{"state","STOPPED"},{"phase",0},{"audioAvailable",false},
 {"message",valid ? "Phase 0 skeleton; audio is not implemented." : "Unsupported command or protocol version."}};
 socket->write(QJsonDocument(reply).toJson(QJsonDocument::Compact)+"\n"); socket->disconnectFromServer();
 });
 }
 });
 return app.exec();
 } catch(const std::exception& e) { fprintf(stderr,"Engine initialization failed: %s\n",e.what()); return 1; }
}
