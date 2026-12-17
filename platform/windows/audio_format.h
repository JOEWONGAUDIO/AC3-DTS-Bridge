#pragma once
// Pure format helpers are also compiled and tested on macOS; no Windows headers.
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <stdexcept>
namespace ac3dtsbridge::windows {
inline std::array<int,6> speakerMapping(uint32_t mask,int channels) {
 // Windows WAVEFORMATEXTENSIBLE samples follow ascending set bits.
 constexpr uint32_t speakers[]={1,2,4,8,0x200,0x400};
 std::array<int,6> result{};
 for(int c=0;c<6;++c) {
  auto bit=speakers[c];
  if(!(mask&bit) && c>=4) bit=c==4?0x10:0x20; // 5.1 back -> logical SL/SR.
  if(mask==0) {result[c]=c<channels?c:-1; continue;}
  result[c]=-1;
  if(mask&bit) {int index=0;for(uint32_t b=1;b<bit;b<<=1) if(mask&b) ++index; if(index<channels) result[c]=index;}
 }
 return result;
}
inline float pcmSample(const uint8_t* data,int bits,int validBits,bool floating) noexcept {
 if(floating) {float sample=0;std::memcpy(&sample,data,4);return std::isfinite(sample)?std::clamp(sample,-1.f,1.f):0.f;}
 // Windows integer PCM uses signed, left-aligned valid bits (except unsigned 8-bit).
 if(bits==16) {int16_t sample;std::memcpy(&sample,data,2);return float(sample)/32768.f;}
 if(bits==24) {int32_t sample=int32_t(data[0])|(int32_t(data[1])<<8)|(int32_t(data[2])<<16);if(sample&0x800000) sample-=0x1000000;return float(sample)/8388608.f;}
 if(bits==32 && validBits>0 && validBits<=32) {int32_t sample;std::memcpy(&sample,data,4);return float(double(sample)/2147483648.0);}
 return 0;
}
}
