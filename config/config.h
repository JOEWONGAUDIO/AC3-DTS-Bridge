#pragma once
#include <QJsonObject>
#include <QString>
namespace ac3dtsbridge {
QString dataDirectory();
struct Config {
 QString codec = "ac3", inputEndpointId, outputEndpointId;
 bool autostart = false, autoStartEncoding = false;
 int ac3Bitrate = 640000, dtsBitrate = 1536000;
 QJsonObject bufferSettings{{"safeFrames",1536},{"capacityFrames",65536}};
 QString stereoHandling = "preserve";
 QJsonObject json() const;
 static Config fromJson(const QJsonObject& object);
 static Config load();
 bool save() const;
};
}
