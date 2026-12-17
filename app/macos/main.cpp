#include "bridge_model.h"
#include "native_mac.h"
#include <QApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QQuickStyle>
#include <QSystemTrayIcon>
#include <QMenu>
#include <QPainter>
#include <QDir>
#include <QLockFile>
#include <QTimer>
#include <QCommandLineParser>
#include <QFile>
#include <QTextStream>
#include <spdlog/async.h>
#include <spdlog/spdlog.h>
#include <spdlog/sinks/rotating_file_sink.h>
namespace {
void qtLog(QtMsgType type,const QMessageLogContext&,const QString& message) {
 auto text=message.toStdString();
 if(type==QtWarningMsg || type==QtCriticalMsg || type==QtFatalMsg) {spdlog::warn("{}",text); fprintf(stderr,"%s\n",text.c_str());}
 else spdlog::info("{}",text);
}
QIcon trayIcon() {
 QPixmap pixmap(40,40); pixmap.fill(Qt::transparent); QPainter p(&pixmap); p.setRenderHint(QPainter::Antialiasing);
 p.setPen(QPen(QColor("#81edcb"),3,Qt::SolidLine,Qt::RoundCap));
 int heights[]={10,22,16,28,12}; for(int i=0;i<5;++i) p.drawLine(8+i*6,20-heights[i]/2,8+i*6,20+heights[i]/2);
 return QIcon(pixmap);
}
}
int main(int argc,char** argv) {
 QApplication app(argc,argv); app.setApplicationName("AC3-DTS Bridge"); app.setApplicationVersion("0.1.0");
 app.setOrganizationName("AC3DTSBridge"); app.setQuitOnLastWindowClosed(false);
 QQuickStyle::setStyle("Basic");
 QCommandLineParser parser; parser.addHelpOption(); parser.addVersionOption();
 parser.addOption({"smoke-test","Open GUI, save own-window render, then exit (no audio).","image"});
 parser.addOption({"smoke-settings","Also save settings render during smoke test."});
 parser.process(app);
 auto root=QDir::homePath()+"/Library/Application Support/AC3-DTS Bridge"; QDir().mkpath(root+"/logs");
 QLockFile lock(root+"/gui.lock"); lock.setStaleLockTime(0); if(!lock.tryLock(0)) return 0;
 spdlog::init_thread_pool(4096,1);
 auto log=spdlog::rotating_logger_mt<spdlog::async_factory>("gui",(root+"/logs/AC3DTSBridge.log").toStdString(),2*1024*1024,3);
 spdlog::set_default_logger(log); spdlog::flush_every(std::chrono::seconds(2)); qInstallMessageHandler(qtLog);
 BridgeModel model; QQmlApplicationEngine engine;
 engine.rootContext()->setContextProperty("bridge",&model);
 QObject::connect(&engine,&QQmlApplicationEngine::objectCreationFailed,&app,[]{QCoreApplication::exit(2);},Qt::QueuedConnection);
 engine.loadFromModule("AC3DTSBridgeMac","Main");
 if(engine.rootObjects().isEmpty()) return 2;
 auto* window=qobject_cast<QQuickWindow*>(engine.rootObjects().first()); if(!window) return 2;
 QTimer::singleShot(200,window,[window]{bridge_native::applyFrost(window);});
 auto show=[window]{window->show(); window->raise(); window->requestActivate();};
 QSystemTrayIcon tray(trayIcon()); tray.setToolTip("AC3-DTS Bridge"); QMenu menu;
 auto* title=menu.addAction("AC3-DTS Bridge"); title->setEnabled(false);
 auto* status=menu.addAction(model.status()); status->setEnabled(false); menu.addSeparator();
 auto* toggle=menu.addAction("开始直通"); QObject::connect(toggle,&QAction::triggered,&model,&BridgeModel::toggle);
 auto* open=menu.addAction("打开 AC3-DTS Bridge"); QObject::connect(open,&QAction::triggered,&app,show);
 auto* settings=menu.addAction("设置…"); QObject::connect(settings,&QAction::triggered,&app,[window,show]{show(); window->setProperty("settingsOpen",true);});
 menu.addSeparator(); auto* quit=menu.addAction("退出"); QObject::connect(quit,&QAction::triggered,&model,&BridgeModel::quit);
 tray.setContextMenu(&menu); tray.show();
 QObject::connect(&tray,&QSystemTrayIcon::activated,&app,[show](QSystemTrayIcon::ActivationReason reason){if(reason==QSystemTrayIcon::Trigger) show();});
 QObject::connect(&model,&BridgeModel::changed,&app,[&]{status->setText(model.status()); toggle->setText(model.running()?"停止直通":"开始直通"); toggle->setEnabled(model.active() || model.canStart());});
 QObject::connect(&model,&BridgeModel::requestQuit,&app,&QCoreApplication::quit);
 QObject::connect(&app,&QCoreApplication::aboutToQuit,&model,[&]{if(!model.quitting()) model.quit();});
 QObject::connect(&app,&QApplication::applicationStateChanged,window,[show](Qt::ApplicationState s){if(s==Qt::ApplicationActive) show();});
 if(parser.isSet("smoke-test")) {
  auto imagePath=parser.value("smoke-test");
  QTimer::singleShot(5000,window,[window,imagePath,&model,&parser] {
   if(!window->grabWindow().save(imagePath)) {fprintf(stderr,"Unable to save own-window render\n"); model.quit(); return;}
   if(parser.isSet("smoke-settings")) {
    window->setProperty("settingsOpen",true);
    QTimer::singleShot(500,window,[window,imagePath,&model]{window->grabWindow().save(imagePath+".settings.png"); model.quit();});
   } else model.quit();
  });
 }
 int rc=app.exec(); qInstallMessageHandler(nullptr); spdlog::shutdown(); return rc;
}
