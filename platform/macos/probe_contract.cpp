#include "device_probe.h"
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>
namespace ac3dtsbridge::macos {
bool advertisesAc3At48k(const PhysicalFormat& f) {
 // Only the IEC 60958 carrier is a candidate, not raw AC-3 or ordinary stereo PCM.
 return f.format.mFormatID==kAudioFormat60958AC3 &&
        std::isfinite(f.rates.mMinimum) && std::isfinite(f.rates.mMaximum) &&
        f.rates.mMinimum<=48000 && f.rates.mMaximum>=48000;
}
bool isUsableAc3Carrier(const PhysicalFormat& f) {
 const auto& a=f.format;
 // Conservative M0 profile: 16-bit interleaved IEC carrier, 2 x 48k channels.
 // No PCM/raw-AC3 fallback and no compressed packets with ambiguous storage.
 return advertisesAc3At48k(f) && a.mChannelsPerFrame==2 &&
        a.mBytesPerFrame==4 && a.mBitsPerChannel==16 &&
        ((a.mFramesPerPacket==1 && a.mBytesPerPacket==4) ||
         (a.mFramesPerPacket==1536 && a.mBytesPerPacket==6144)) &&
        !(a.mFormatFlags & (kAudioFormatFlagIsNonInterleaved | kAudioFormatFlagIsFloat | kAudioFormatFlagIsAlignedHigh));
}
const Device& selectOutputByUid(const std::vector<Device>& devices,const std::string& uid) {
 if(uid.empty()) throw std::runtime_error("An exact output UID is required");
 const Device* selected=nullptr;
 for(const auto& d:devices) if(d.uid==uid) {
  if(selected) throw std::runtime_error("Ambiguous output UID");
  selected=&d;
 }
 if(!selected) throw std::runtime_error("Selected output is missing; no fallback is permitted");
 if(!selected->outputChannels) throw std::runtime_error("Selected device has no output channels");
 if(!selected->errors.empty()) throw std::runtime_error("Incomplete device properties; inspect diagnostics first");
 return *selected;
}
std::string jsonString(const std::string& value) {
 std::ostringstream out; out << '"';
 for(unsigned char c:value) {
  switch(c) {
   case '"': out << "\\\""; break;
   case '\\': out << "\\\\"; break;
   default: if(c<32) out << "\\u" << std::hex << std::setw(4) << std::setfill('0') << unsigned(c);
            else out << char(c);
  }
 }
 out << '"'; return out.str();
}
}
