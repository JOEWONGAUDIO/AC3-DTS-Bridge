#import <AppKit/AppKit.h>
#import <ServiceManagement/ServiceManagement.h>
#import <AVFoundation/AVFoundation.h>
#include "native_mac.h"
#include <QWindow>
#include <QCoreApplication>
namespace bridge_native {
void applyFrost(QWindow* window) {
 NSView* view=(__bridge NSView*)(void*)window->winId(); NSWindow* native=view.window;
 if(!native) return;
 native.opaque=NO; native.backgroundColor=NSColor.clearColor;
 native.titlebarAppearsTransparent=YES; native.titleVisibility=NSWindowTitleHidden;
 native.styleMask|=NSWindowStyleMaskFullSizeContentView;
 native.appearance=[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
 NSView* content=native.contentView;
 if(content && ![content.identifier isEqualToString:@"AC3DTSBridgeFrost"]) {
  NSVisualEffectView* effect=[[NSVisualEffectView alloc] initWithFrame:content.frame];
  effect.identifier=@"AC3DTSBridgeFrost";
  effect.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;
  effect.material=NSVisualEffectMaterialHUDWindow; effect.blendingMode=NSVisualEffectBlendingModeBehindWindow;
  effect.state=NSVisualEffectStateActive;
  native.contentView=effect;
  content.frame=effect.bounds; content.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;
  [effect addSubview:content];
 }
}
int loginStatus() {if(@available(macOS 13.0,*)) return int(SMAppService.mainAppService.status); return -1;}
QString setLogin(bool enabled) {
 if(@available(macOS 13.0,*)) {
  auto status=SMAppService.mainAppService.status;
  if(enabled && status==SMAppServiceStatusEnabled) return {};
  if(enabled && status==SMAppServiceStatusRequiresApproval) {[SMAppService openSystemSettingsLoginItems]; return {};}
  if(!enabled && (status==SMAppServiceStatusNotRegistered || status==SMAppServiceStatusNotFound)) return {};
  NSError* error=nil;
  BOOL ok=enabled?[SMAppService.mainAppService registerAndReturnError:&error]:[SMAppService.mainAppService unregisterAndReturnError:&error];
  if(!ok) return QString::fromUtf8(error.localizedDescription.UTF8String);
  return {};
 }
 return QStringLiteral("开机启动需要 macOS 13 或更新版本");
}
void openLoginSettings() {if(@available(macOS 13.0,*)) [SMAppService openSystemSettingsLoginItems];}
void requestAudioPermission(std::function<void(bool)> callback) {
 auto status=[AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio];
 if(status==AVAuthorizationStatusAuthorized) {callback(true); return;}
 if(status!=AVAuthorizationStatusNotDetermined) {callback(false); return;}
 [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL allowed) {
  QMetaObject::invokeMethod(QCoreApplication::instance(),[callback,allowed]{callback(allowed);},Qt::QueuedConnection);
 }];
}
}
