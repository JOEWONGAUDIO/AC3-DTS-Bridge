#pragma once
#include <QString>
namespace ac3dtsbridge::ipc {
inline QString serverName() { return "AC3DTSBridge.Phase0.v1"; }
inline constexpr int version = 1;
inline constexpr int maxMessageBytes = 4096;
// UTF-8 newline-delimited JSON: {"version":1,"command":"status"}.
// Phase 0 supports status only. Audio start must fail explicitly.
}
