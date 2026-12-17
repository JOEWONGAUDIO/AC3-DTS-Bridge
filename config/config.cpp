#include "config.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <stdexcept>
namespace ac3dtsbridge {
QString dataDirectory() {
 const auto base = qEnvironmentVariable("LOCALAPPDATA");
 if(base.isEmpty()) throw std::runtime_error("LOCALAPPDATA is unavailable");
 return QDir(base).filePath("AC3-DTS Bridge");
}
QJsonObject Config::json() const {
 return {{"schemaVersion",1},{"codec",codec},{"inputEndpointId",inputEndpointId},
 {"outputEndpointId",outputEndpointId},{"autostart",autostart},{"autoStartEncoding",autoStartEncoding},
 {"ac3Bitrate",ac3Bitrate},{"dtsBitrate",dtsBitrate},{"bufferSettings",bufferSettings},{"stereoHandling",stereoHandling}};
}
Config Config::fromJson(const QJsonObject& o) {
 Config c;
 if(o.value("schemaVersion").toInt(1)!=1) throw std::runtime_error("Unsupported config schema");
 c.codec=o.value("codec").toString(c.codec);
 if(c.codec!="ac3") throw std::runtime_error("Only AC-3 configuration is supported in Phase 0");
 c.inputEndpointId=o.value("inputEndpointId").toString(); c.outputEndpointId=o.value("outputEndpointId").toString();
 c.autostart=o.value("autostart").toBool(); c.autoStartEncoding=o.value("autoStartEncoding").toBool();
 c.ac3Bitrate=o.value("ac3Bitrate").toInt(c.ac3Bitrate); c.dtsBitrate=o.value("dtsBitrate").toInt(c.dtsBitrate);
 if(o.value("bufferSettings").isObject()) c.bufferSettings=o.value("bufferSettings").toObject();
 c.stereoHandling=o.value("stereoHandling").toString(c.stereoHandling);
 if(c.ac3Bitrate!=640000 || c.stereoHandling!="preserve" ||
 c.bufferSettings.value("safeFrames").toInt(-1)<0 || c.bufferSettings.value("capacityFrames").toInt(0)<=0)
 throw std::runtime_error("Invalid Phase 0 configuration");
 return c;
}
Config Config::load() {
 QFile f(QDir(dataDirectory()).filePath("config.json"));
 if(!f.exists()) return {};
 if(!f.open(QIODevice::ReadOnly)) throw std::runtime_error("Cannot read config");
 QJsonParseError e; auto d=QJsonDocument::fromJson(f.readAll(),&e);
 if(e.error!=QJsonParseError::NoError || !d.isObject()) throw std::runtime_error("Invalid config JSON");
 return fromJson(d.object());
}
bool Config::save() const {
 if(!QDir().mkpath(dataDirectory())) return false;
 QSaveFile f(QDir(dataDirectory()).filePath("config.json"));
 auto bytes=QJsonDocument(json()).toJson();
 return f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size() && f.commit();
}
}
