#pragma once
#include <QObject>
#include <QVariantList>
#include <QLocalSocket>
#include <QTimer>
#include <QJsonObject>
#include <QElapsedTimer>
class BridgeModel:public QObject {
 Q_OBJECT
 Q_PROPERTY(QVariantList inputs READ inputs NOTIFY changed)
 Q_PROPERTY(QVariantList outputs READ outputs NOTIFY changed)
 Q_PROPERTY(QVariantList levels READ levels NOTIFY levelsChanged)
 Q_PROPERTY(QVariantList mapping READ mapping NOTIFY changed)
 Q_PROPERTY(QString inputUid READ inputUid WRITE setInputUid NOTIFY changed)
 Q_PROPERTY(QString outputUid READ outputUid WRITE setOutputUid NOTIFY changed)
 Q_PROPERTY(QString codec READ codec WRITE setCodec NOTIFY changed)
 Q_PROPERTY(QString status READ status NOTIFY changed)
 Q_PROPERTY(QString detail READ detail NOTIFY changed)
 Q_PROPERTY(QString inputInfo READ inputInfo NOTIFY changed)
 Q_PROPERTY(QString outputInfo READ outputInfo NOTIFY changed)
 Q_PROPERTY(QString error READ error NOTIFY changed)
 Q_PROPERTY(bool active READ active NOTIFY changed)
 Q_PROPERTY(bool running READ running NOTIFY changed)
 Q_PROPERTY(bool monitoring READ monitoring NOTIFY changed)
 Q_PROPERTY(bool canStart READ canStart NOTIFY changed)
 Q_PROPERTY(bool dtsAvailable READ dtsAvailable NOTIFY changed)
 Q_PROPERTY(bool connected READ connected NOTIFY changed)
 Q_PROPERTY(bool launchAtLogin READ launchAtLogin NOTIFY changed)
 Q_PROPERTY(bool loginPending READ loginPending NOTIFY changed)
 Q_PROPERTY(bool autoEncode READ autoEncode WRITE setAutoEncode NOTIFY changed)
 Q_PROPERTY(bool reconnect READ reconnect WRITE setReconnect NOTIFY changed)
 Q_PROPERTY(bool quitting READ quitting NOTIFY changed)
 Q_PROPERTY(QString diagnostics READ diagnostics NOTIFY changed)
 QVariantList inputs_,outputs_,levels_,mapping_;
 QString inputUid_,outputUid_,codec_="ac3",error_,engineError_,inputInfo_,outputInfo_;
 QLocalSocket socket_; QTimer reconnectTimer_,saveTimer_;
 bool dts_=false,connected_=false,autoEncode_=false,reconnect_=true,quitting_=false,refreshing_=false,initialized_=false,configReadOnly_=false,permissionPending_=false,pendingAutoEncode_=false;
 int loginStatus_=0;
 int state_=0; bool active_=false; QString pending_,mode_;
 QJsonObject metrics_; QString root_; QElapsedTimer lastStatus_;
 void save(); void load(); void send(const QString& command);
 void requestSession(const QString& mode);
 void updateReadiness(); void maybeAutoStart();
public:
 explicit BridgeModel(QObject* parent=nullptr);
 ~BridgeModel() override;
 QVariantList inputs() const{return inputs_;} QVariantList outputs() const{return outputs_;}
 QVariantList levels() const{return levels_;} QVariantList mapping() const{return mapping_;}
 QString inputUid() const{return inputUid_;} QString outputUid() const{return outputUid_;} QString codec() const{return codec_;}
 QString status() const; QString detail() const;
 QString inputInfo() const{return inputInfo_;} QString outputInfo() const{return outputInfo_;}
 QString error() const{return error_.isEmpty()?engineError_:error_;}
 bool active() const{return active_;} bool running() const{return state_==3;} bool monitoring() const{return state_==2 || (active_ && mode_=="monitor");}
 bool canStart() const; bool dtsAvailable() const{return dts_;} bool connected() const{return connected_;}
 bool launchAtLogin() const; bool loginPending() const;
 bool autoEncode() const{return autoEncode_;} bool reconnect() const{return reconnect_;} bool quitting() const{return quitting_;}
 QString diagnostics() const;
 void setInputUid(const QString&); void setOutputUid(const QString&); void setCodec(const QString&);
 void setAutoEncode(bool); void setReconnect(bool);
 Q_INVOKABLE void setMapping(int channel,int source);
 Q_INVOKABLE void refreshDevices(); Q_INVOKABLE void toggle(); Q_INVOKABLE void toggleMonitor();
 Q_INVOKABLE void setLaunchAtLogin(bool enabled); Q_INVOKABLE void openLoginSettings();
 Q_INVOKABLE void openAudioSettings(); Q_INVOKABLE void openBlackHole(); Q_INVOKABLE void openLogs();
 Q_INVOKABLE void copyDiagnostics(); Q_INVOKABLE void clearError(); Q_INVOKABLE void quit(); Q_INVOKABLE void restartEngine();
signals:
 void changed(); void levelsChanged(); void requestQuit();
};
