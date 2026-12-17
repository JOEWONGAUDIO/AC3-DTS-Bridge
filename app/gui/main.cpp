#include <cstdio>
#include <exception>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QLocalSocket>
#include <QTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include "config/config.h"
#include "logging/logging.h"
#include "ipc/protocol.h"
#include <spdlog/spdlog.h>
int main(int argc,char** argv) {
 QGuiApplication app(argc,argv); app.setApplicationName("AC3-DTS Bridge"); app.setApplicationVersion(BRIDGE_VERSION);
 try {
 ac3dtsbridge::initializeLogging("AC3DTSBridge.log");
 QObject::connect(&app,&QCoreApplication::aboutToQuit,[]{ spdlog::shutdown(); });
 auto config=ac3dtsbridge::Config::load(); Q_UNUSED(config);
 spdlog::info("App {} Phase 0 shell",BRIDGE_VERSION);
 QQmlApplicationEngine engine;
 engine.rootContext()->setContextProperty("bridgeVersion",QString(BRIDGE_VERSION));
 engine.rootContext()->setContextProperty("engineStatus",QString("Engine disconnected"));
 QLocalSocket socket;
 QObject::connect(&socket,&QLocalSocket::connected,&app,[&]{socket.write("{\"version\":1,\"command\":\"status\"}\n");});
 QObject::connect(&socket,&QLocalSocket::readyRead,&app,[&]{
 if(socket.canReadLine()) {
 auto reply=QJsonDocument::fromJson(socket.readLine()).object();
 if(reply.value("version").toInt()==1 && reply.value("ok").toBool())
 engine.rootContext()->setContextProperty("engineStatus",QString("Engine connected · Stopped (Phase 0)"));
 }
 });
 socket.setReadBufferSize(4096);
 socket.connectToServer(ac3dtsbridge::ipc::serverName());
 QTimer::singleShot(3000,&socket,[&]{if(socket.state()!=QLocalSocket::UnconnectedState) socket.abort();});
 QObject::connect(&engine,&QQmlApplicationEngine::objectCreationFailed,&app,[]{QCoreApplication::exit(1);},Qt::QueuedConnection);
 engine.loadFromModule("AC3DTSBridge","Main");
 return app.exec();
 } catch(const std::exception& e) { fprintf(stderr,"App initialization failed: %s\n",e.what()); return 1; }
}
