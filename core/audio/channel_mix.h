#pragma once
#include <array>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
namespace ac3dtsbridge {
class MixControls {
 static constexpr uint64_t unity=uint64_t(120)|(uint64_t(120)<<8)|(uint64_t(120)<<16)|(uint64_t(120)<<24)|(uint64_t(120)<<32)|(uint64_t(120)<<40);
 std::atomic<uint64_t> value_{unity};
public:
 static_assert(std::atomic<uint64_t>::is_always_lock_free);
 static uint64_t pack(const std::array<double,6>& db,unsigned solo) {
  if(solo>63)throw std::invalid_argument("Invalid solo mask");
  uint64_t word=uint64_t(solo)<<48;
  for(unsigned c=0;c<6;++c) {
   if(!std::isfinite(db[c]) || db[c]<-12 || db[c]>12)throw std::invalid_argument("Channel gain must be -12 to +12 dB");
   word|=uint64_t(std::lround(db[c]*10)+120)<<(8*c);
  }
  return word;
 }
 static double db(uint64_t word,unsigned c)noexcept{return (int((word>>(8*c))&255)-120)/10.;}
 static unsigned solo(uint64_t word)noexcept{return unsigned((word>>48)&63);}
 uint64_t load()const noexcept{return value_.load(std::memory_order_acquire);}
 void set(const std::array<double,6>& db,unsigned solo){value_.store(pack(db,solo),std::memory_order_release);}
};
struct MixedFrame {std::array<float,6> samples{},peaks{};unsigned clips=0;};
class ChannelMixer {
 uint64_t word_;
 std::array<float,6> current_{},target_{},step_{};
 unsigned remaining_=0;
 void targets(uint64_t word)noexcept {
  const auto solo=MixControls::solo(word);
  for(unsigned c=0;c<6;++c)target_[c]=solo && !(solo&(1u<<c))?0.f:float(std::pow(10.,MixControls::db(word,c)/20.));
 }
public:
 explicit ChannelMixer(uint64_t word):word_(word){targets(word);current_=target_;}
 void update(uint64_t word)noexcept {
  if(word==word_)return;word_=word;targets(word);remaining_=240; // 5 ms ramp at 48 kHz.
  for(unsigned c=0;c<6;++c)step_[c]=(target_[c]-current_[c])/240.f;
 }
 MixedFrame process(const std::array<float,6>& input)noexcept {
  if(remaining_) {
   for(unsigned c=0;c<6;++c)current_[c]+=step_[c];
   if(!--remaining_)current_=target_;
  }
  MixedFrame result;
  for(unsigned c=0;c<6;++c) {
   const float raw=(std::isfinite(input[c])?input[c]:0.f)*current_[c];
   result.peaks[c]=std::abs(raw);if(result.peaks[c]>=1.f)result.clips|=1u<<c;
   result.samples[c]=std::clamp(raw,-1.f,1.f);
  }
  return result;
 }
};
}
