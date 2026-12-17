#include "core_audio_output.h"
#include "carrier_cursor.h"
#include "platform/macos/device_probe.h"
#include <CoreAudio/CoreAudio.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <thread>
#include <unistd.h>
namespace ac3dtsbridge::macos {
namespace {
using Clock=std::chrono::steady_clock;
AudioObjectPropertyAddress addr(AudioObjectPropertySelector key) {
 return {key,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
}
void check(OSStatus status,const char* message) {
 if(status!=noErr) throw std::runtime_error(std::string(message)+" (OSStatus "+std::to_string(status)+")");
}
template<class T> T get(AudioObjectID object,AudioObjectPropertySelector key) {
 auto a=addr(key); T result{}; UInt32 size=sizeof(result);
 check(AudioObjectGetPropertyData(object,&a,0,nullptr,&size,&result),"Read output property");
 if(size!=sizeof(result)) throw std::runtime_error("Output property size changed");
 return result;
}
void requireSettable(AudioObjectID object,AudioObjectPropertySelector key) {
 auto a=addr(key); Boolean settable=false;
 check(AudioObjectIsPropertySettable(object,&a,&settable),"Check property access");
 if(!settable) throw std::runtime_error("Required output property is read-only");
}
template<class T> void set(AudioObjectID object,AudioObjectPropertySelector key,T value) {
 auto a=addr(key); check(AudioObjectSetPropertyData(object,&a,0,nullptr,sizeof(value),&value),"Set output property");
}
bool rateEquals(Float64 a,Float64 b) {return std::isfinite(a) && std::isfinite(b) && std::abs(a-b)<0.01;}
bool equal(const AudioStreamBasicDescription& a,const AudioStreamBasicDescription& b) {
 return rateEquals(a.mSampleRate,b.mSampleRate) && a.mFormatID==b.mFormatID &&
 a.mFormatFlags==b.mFormatFlags && a.mBytesPerPacket==b.mBytesPerPacket &&
 a.mFramesPerPacket==b.mFramesPerPacket && a.mBytesPerFrame==b.mBytesPerFrame &&
 a.mChannelsPerFrame==b.mChannelsPerFrame && a.mBitsPerChannel==b.mBitsPerChannel;
}
struct CallbackState {
 std::vector<uint8_t> program,silence;
 CarrierCursor cursor;
 LiveCarrierSource* live=nullptr; bool swapWords=false;
 std::atomic<bool> complete{false},failed{false},invalidated{false};
 std::atomic<uint64_t> callbacks{0};
 CallbackState(std::span<const uint8_t> p,std::span<const uint8_t> s,bool bigEndian)
  :program(p.begin(),p.end()),silence(s.begin(),s.end()),cursor(program,silence,bigEndian),swapWords(bigEndian) {}
};
static_assert(std::atomic<bool>::is_always_lock_free && std::atomic<uint64_t>::is_always_lock_free);
OSStatus propertyChanged(AudioObjectID,UInt32,const AudioObjectPropertyAddress*,void* context) {
 static_cast<CallbackState*>(context)->invalidated.store(true,std::memory_order_release); return noErr;
}
void clearOutput(AudioBufferList* output) noexcept {
 if(!output || output->mNumberBuffers>64) return;
 for(UInt32 i=0;i<output->mNumberBuffers;++i) {
  const auto& b=output->mBuffers[i];
  if(b.mData && b.mDataByteSize<=1024*1024) std::memset(b.mData,0,b.mDataByteSize);
 }
}
OSStatus outputCallback(AudioObjectID,const AudioTimeStamp*,const AudioBufferList*,const AudioTimeStamp*,
 AudioBufferList* output,const AudioTimeStamp*,void* context) {
 auto& s=*static_cast<CallbackState*>(context);
 // No property calls, allocations, codec calls, logs or locks on this IO thread.
 if(!output || output->mNumberBuffers!=1) {clearOutput(output); s.failed.store(true); return noErr;}
 auto& b=output->mBuffers[0];
 if(!b.mData || !b.mDataByteSize || b.mDataByteSize>8192*4) {clearOutput(output); s.failed.store(true); return noErr;}
 if(s.failed.load(std::memory_order_relaxed) || s.invalidated.load(std::memory_order_acquire) ||
    b.mNumberChannels!=2 || b.mDataByteSize%4) {
  std::memset(b.mData,0,b.mDataByteSize); s.failed.store(true); return noErr;
 }
 if(!(s.live?s.live->fill({static_cast<uint8_t*>(b.mData),b.mDataByteSize},s.swapWords):s.cursor.fill({static_cast<uint8_t*>(b.mData),b.mDataByteSize}))) {
  std::memset(b.mData,0,b.mDataByteSize); s.failed.store(true); return noErr;
 }
 s.callbacks.fetch_add(1,std::memory_order_relaxed);
 if(!s.live && s.cursor.complete()) s.complete.store(true,std::memory_order_release);
 return noErr;
}
class CoreAudioOutput final:public OutputOperations {
 std::string uid_;
 std::span<const uint8_t> program_,silence_;
 volatile std::sig_atomic_t* cancel_;
 LiveCarrierSource* live_=nullptr;
 bool cancelled() const {return live_?live_->cancelled():(cancel_ && *cancel_);}
 AudioDeviceID device_=0; AudioStreamID stream_=0; AudioDeviceIOProcID io_=nullptr;
 AudioStreamBasicDescription originalPhysical_{},originalVirtual_{},target_{};
 Float64 originalRate_=0;
 bool acquisitionAttempted_=false,startIssued_=false;
 std::unique_ptr<CallbackState> state_;
 std::vector<std::pair<AudioObjectID,AudioObjectPropertySelector>> listeners_;
 void confirmIdentity() {
  auto devices=enumerateDevices(); const auto& current=selectOutputByUid(devices,uid_);
  if(current.id!=device_ || current.outputStreams.size()!=1 || current.outputStreams[0].id!=stream_)
   throw std::runtime_error("Selected output changed; refusing stale device/stream identifiers");
 }
 void format(AudioObjectPropertySelector key,const AudioStreamBasicDescription& value) {
  set(stream_,key,value);
  auto end=Clock::now()+std::chrono::milliseconds(1500);
  do {
   if(equal(get<AudioStreamBasicDescription>(stream_,key),value)) return;
   std::this_thread::sleep_for(std::chrono::milliseconds(10));
  } while(Clock::now()<end);
  throw std::runtime_error("Output format confirmation timed out");
 }
 void addListener(AudioObjectID object,AudioObjectPropertySelector key) {
  auto a=addr(key);
  check(AudioObjectAddPropertyListener(object,&a,propertyChanged,state_.get()),"Register output listener");
  listeners_.emplace_back(object,key);
 }
 void removeListeners(std::vector<std::string>& errors) {
  for(auto [object,key]:listeners_) {
   auto a=addr(key); auto status=AudioObjectRemovePropertyListener(object,&a,propertyChanged,state_.get());
   if(status!=noErr) errors.push_back("Remove listener OSStatus "+std::to_string(status));
  }
  // Failed removals may leave queued callbacks. Retain context until process termination.
  if(!errors.empty() && state_) state_.release();
  listeners_.clear();
 }
public:
 CoreAudioOutput(const std::string& uid,std::span<const uint8_t> p,std::span<const uint8_t> s,
 volatile std::sig_atomic_t& cancel):uid_(uid),program_(p),silence_(s),cancel_(&cancel) {}
 CoreAudioOutput(const std::string& uid,LiveCarrierSource& live):uid_(uid),cancel_(nullptr),live_(&live) {}
 ~CoreAudioOutput() override {
  std::vector<std::string> ignored; removeListeners(ignored);
  if(io_) state_.release(); // Never free an active callback context after detach failure.
 }
 void prepare() override {
  auto devices=enumerateDevices(); const auto& d=selectOutputByUid(devices,uid_);
  device_=d.id;
  if(d.outputStreams.size()!=1) throw std::runtime_error("M0 requires a single output stream; no implicit buffer routing");
  stream_=d.outputStreams[0].id;
  bool physicalFound=false,found=false;
  for(const auto& f:d.outputStreams[0].physicalFormats) if(isUsableAc3Carrier(f)) {
   physicalFound=true; auto candidate=f.format; candidate.mSampleRate=48000;
   for(const auto& v:d.outputStreams[0].virtualFormats) if(isUsableAc3Carrier(v)) {
    auto virtualCandidate=v.format; virtualCandidate.mSampleRate=48000;
    if(equal(candidate,virtualCandidate)) {target_=candidate; found=true; break;}
   }
   if(found) break;
  }
  if(!physicalFound) throw std::runtime_error("Output has no accepted compressed carrier. No audio played");
  if(!found) throw std::runtime_error("No identical compressed virtual carrier; PCM conversion is disabled");
  if(get<UInt32>(device_,kAudioDevicePropertyDeviceIsAlive)!=1) throw std::runtime_error("Output disconnected");
  if(get<pid_t>(device_,kAudioDevicePropertyHogMode)!=-1) throw std::runtime_error("Output already owned exclusively");
  if(get<UInt32>(device_,kAudioDevicePropertyDeviceIsRunningSomewhere)) throw std::runtime_error("Output in use; close other audio applications");
  if(!d.bufferFrames || d.bufferFrames>8192) throw std::runtime_error("M0 output buffer outside supported range");
  requireSettable(device_,kAudioDevicePropertyHogMode);
  requireSettable(stream_,kAudioStreamPropertyPhysicalFormat);
  requireSettable(stream_,kAudioStreamPropertyVirtualFormat);
  originalPhysical_=get<AudioStreamBasicDescription>(stream_,kAudioStreamPropertyPhysicalFormat);
  originalVirtual_=get<AudioStreamBasicDescription>(stream_,kAudioStreamPropertyVirtualFormat);
  originalRate_=get<Float64>(device_,kAudioDevicePropertyNominalSampleRate);
  if(!std::isfinite(originalRate_) || originalRate_<=0) throw std::runtime_error("Invalid original sample rate");
  if(originalRate_!=48000) requireSettable(device_,kAudioDevicePropertyNominalSampleRate);
  state_=std::make_unique<CallbackState>(program_,silence_,bool(target_.mFormatFlags&kAudioFormatFlagIsBigEndian));
  state_->live=live_;
  listeners_.reserve(5);
 }
 void acquire() override {
  if(cancelled()) throw std::runtime_error("Playback interrupted before output start");
  confirmIdentity();
  if(get<pid_t>(device_,kAudioDevicePropertyHogMode)!=-1) throw std::runtime_error("Output ownership changed");
  // Hog-mode writes toggle ownership; the read guard is essential. The passed PID is ignored by HAL.
  acquisitionAttempted_=true; set(device_,kAudioDevicePropertyHogMode,getpid());
  if(get<pid_t>(device_,kAudioDevicePropertyHogMode)!=getpid()) throw std::runtime_error("Cannot acquire exclusive output");
 }
 void configure() override {
  if(cancelled()) throw std::runtime_error("Playback interrupted before output start");
  confirmIdentity();
  format(kAudioStreamPropertyPhysicalFormat,target_);
  format(kAudioStreamPropertyVirtualFormat,target_);
  if(!rateEquals(get<Float64>(device_,kAudioDevicePropertyNominalSampleRate),48000))
   throw std::runtime_error("Device sample clock is not 48 kHz");
 }
 void createIo() override {
  if(cancelled()) throw std::runtime_error("Playback interrupted before output start");
  confirmIdentity();
  addListener(device_,kAudioDevicePropertyDeviceIsAlive);
  addListener(device_,kAudioDevicePropertyDeviceHasChanged);
  addListener(device_,kAudioDevicePropertyNominalSampleRate);
  addListener(stream_,kAudioStreamPropertyPhysicalFormat);
  addListener(stream_,kAudioStreamPropertyVirtualFormat);
  check(AudioDeviceCreateIOProcID(device_,outputCallback,state_.get(),&io_),"Create output callback");
 }
 void start() override {
  if(get<UInt32>(device_,kAudioDevicePropertyDeviceIsAlive)!=1 ||
     get<pid_t>(device_,kAudioDevicePropertyHogMode)!=getpid() ||
     !rateEquals(get<Float64>(device_,kAudioDevicePropertyNominalSampleRate),48000))
   throw std::runtime_error("Output clock, availability or ownership changed before start");
  if(cancelled()) throw std::runtime_error("Playback interrupted before output start");
  if(!equal(get<AudioStreamBasicDescription>(stream_,kAudioStreamPropertyPhysicalFormat),target_) ||
     !equal(get<AudioStreamBasicDescription>(stream_,kAudioStreamPropertyVirtualFormat),target_))
   throw std::runtime_error("Output format changed before playback");
  if(state_->invalidated.load()) throw std::runtime_error("Output changed before playback");
  startIssued_=true; // A failed start may still have partially started IO.
  check(AudioDeviceStart(device_,io_),"Start exclusive output");
  // RUNNING is reported only after the first successfully filled IO callback.
 }
 void wait() override {
  auto now=Clock::now(), end=now+std::chrono::seconds(8), lastProgress=now, nextDeviceCheck=now;
  uint64_t lastCallbacks=0; bool liveStarted=false;
  while(live_ || Clock::now()<end) {
   if(cancelled()) {if(live_) return; throw std::runtime_error("Playback interrupted");}
   if(state_->failed.load() || state_->invalidated.load()) throw std::runtime_error("Output callback format or device changed");
   now=Clock::now();
   if(now>=nextDeviceCheck) {
    if(get<UInt32>(device_,kAudioDevicePropertyDeviceIsAlive)!=1) throw std::runtime_error("Output disconnected");
    nextDeviceCheck=now+std::chrono::milliseconds(100);
   }
   if(live_) {
    auto callbacks=state_->callbacks.load(std::memory_order_acquire);
    if(callbacks!=lastCallbacks) {
     lastCallbacks=callbacks; lastProgress=now;
     if(!liveStarted) {live_->started(); liveStarted=true;}
    } else if(now-lastProgress>std::chrono::seconds(2)) throw std::runtime_error("Output callback stopped progressing");
    live_->pump();
   } else if(state_->complete.load(std::memory_order_acquire)) return;
   std::this_thread::sleep_for(std::chrono::milliseconds(live_?1:10));
  }
  throw std::runtime_error("Output playback timed out (no completion within 8 seconds)");
 }

 void stop() override {
  if(io_ && startIssued_) {check(AudioDeviceStop(device_,io_),"Stop output"); startIssued_=false;}
 }
 void destroyIo() override {
  if(io_) {check(AudioDeviceDestroyIOProcID(device_,io_),"Detach output callback"); io_=nullptr; startIssued_=false;}
 }
 void restore() override {
  confirmIdentity();
  if(get<pid_t>(device_,kAudioDevicePropertyHogMode)!=getpid())
   throw std::runtime_error("Cannot restore formats without owning the selected output");
  std::vector<std::string> errors;
  auto attempt=[&](auto fn) {try {fn();} catch(const std::exception& e) {errors.push_back(e.what());}};
  // Physical format changes may implicitly alter rate/virtual format: restore them in that order.
  attempt([&]{format(kAudioStreamPropertyPhysicalFormat,originalPhysical_);});
  attempt([&]{
   if(!rateEquals(get<Float64>(device_,kAudioDevicePropertyNominalSampleRate),originalRate_)) {
    set(device_,kAudioDevicePropertyNominalSampleRate,originalRate_);
    auto end=Clock::now()+std::chrono::milliseconds(1500);
    while(!rateEquals(get<Float64>(device_,kAudioDevicePropertyNominalSampleRate),originalRate_)) {
     if(Clock::now()>=end) throw std::runtime_error("Original device rate restore timed out");
     std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
   }
  });
  attempt([&]{format(kAudioStreamPropertyVirtualFormat,originalVirtual_);});
  attempt([&]{
   if(!equal(get<AudioStreamBasicDescription>(stream_,kAudioStreamPropertyPhysicalFormat),originalPhysical_) ||
      !equal(get<AudioStreamBasicDescription>(stream_,kAudioStreamPropertyVirtualFormat),originalVirtual_) ||
      !rateEquals(get<Float64>(device_,kAudioDevicePropertyNominalSampleRate),originalRate_))
    throw std::runtime_error("Final physical/virtual/rate snapshot does not match the original state");
  });
  if(!errors.empty()) {std::string all; for(const auto& e:errors) all+=e+"; "; throw std::runtime_error(all);}
 }
 void release() override {
  std::vector<std::string> errors; removeListeners(errors);
  try {
   if(acquisitionAttempted_) confirmIdentity();
   if(acquisitionAttempted_ && get<pid_t>(device_,kAudioDevicePropertyHogMode)==getpid()) {
    set(device_,kAudioDevicePropertyHogMode,pid_t(-1));
    if(get<pid_t>(device_,kAudioDevicePropertyHogMode)==getpid()) throw std::runtime_error("Output ownership release not confirmed");
   }
  } catch(const std::exception& e) {errors.push_back(e.what());}
  if(!errors.empty()) {std::string all; for(const auto& e:errors) all+=e+"; "; throw std::runtime_error(all);}
 }
};
}
OutputResult playLive(const std::string& uid,LiveCarrierSource& source) {
 CoreAudioOutput output(uid,source); return runOutputTransaction(output);
}
OutputResult playOffline(const std::string& uid,std::span<const uint8_t> program,
 std::span<const uint8_t> silence,volatile std::sig_atomic_t& cancel) {
 CoreAudioOutput output(uid,program,silence,cancel); return runOutputTransaction(output);
}
}
