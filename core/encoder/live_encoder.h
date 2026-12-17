#pragma once
#include "encoder_interface.h"
#include <memory>
#include <string>
#include <span>
namespace ac3dtsbridge {
struct CodecSpec {const char* id; const char* title; int ffmpegId,bitrate,burstBytes;};
const CodecSpec& codecSpec(const std::string& id);
bool codecAvailable(const std::string& id);
// PCM uses the IAudioEncoder canonical FL FR FC LFE SL SR order.
std::unique_ptr<IAudioEncoder> makeEncoder(const std::string& id);
class IecMux {
 struct Impl; std::unique_ptr<Impl> impl_;
public:
 IecMux(const CodecSpec& spec); ~IecMux();
 int wrap(std::span<const uint8_t> packet,std::span<uint8_t> burst);
};
}
