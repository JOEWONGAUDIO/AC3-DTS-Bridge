#pragma once
#include <QString>
#include <functional>
class QWindow;
namespace bridge_native {
void applyFrost(QWindow* window);
int loginStatus();
QString setLogin(bool enabled);
void openLoginSettings();
void requestAudioPermission(std::function<void(bool)> callback);
}
