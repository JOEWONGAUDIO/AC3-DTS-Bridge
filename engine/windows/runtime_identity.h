#pragma once
#include <windows.h>
#include <QFile>
#include <QFileInfo>
inline QJsonObject bridgeRuntimeInfo() {
 wchar_t path[32768]{};const auto length=GetModuleFileNameW(GetModuleHandleW(L"avcodec-61.dll"),path,32768);
 const QString loaded=length && length<32768?QString::fromWCharArray(path,int(length)):QString();
 QFile file(loaded);QString hash;
 if(file.open(QIODevice::ReadOnly))hash=QString::fromLatin1(QCryptographicHash::hash(file.readAll(),QCryptographicHash::Sha256).toHex());
 const QString expected=QStringLiteral(BRIDGE_AVCODEC_SHA256);
 const auto local=QFileInfo(QCoreApplication::applicationDirPath()+"/avcodec-61.dll").canonicalFilePath();
 const bool verified=hash==expected && !local.isEmpty() && QFileInfo(loaded).canonicalFilePath().compare(local,Qt::CaseInsensitive)==0;
 return {{"firVariant","C2"},{"experimental",false},{"ac3Scheduling","event"},{"ac3GameQueueVersion",2},{"latencyDiagnosticsVersion",1},{"loadedAvcodecPath",loaded},{"avcodecSha256",hash},
  {"expectedAvcodecSha256",expected},{"firVerified",verified},{"configDirectory",ac3dtsbridge::dataDirectory()}};
}
