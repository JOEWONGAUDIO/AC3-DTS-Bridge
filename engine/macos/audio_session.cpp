#include "audio_session.h"
#include "core/encoder/live_encoder.h"
#include "platform/macos/device_probe.h"
#include "platform/macos/output/core_audio_output.h"
#include <CoreAudio/CoreAudio.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <thread>
#include <pthread.h>
#include <cstdio>
#include <cstdlib>
namespace ac3dtsbridge {
namespace {
using PcmRing=SpscRing<float,131072>;
using ByteRing=SpscRing<uint8_t,65536>;
static_assert(std::atomic<float>::is_always_lock_free);
void check(OSStatus s) {if(s!=noErr) throw std::runtime_error("Core Audio error "+std::to_string(s));}
template<class T> T property(AudioObjectID object,AudioObjectPropertySelector key,AudioObjectPropertyScope scope=kAudioObjectPropertyScopeGlobal) {
 T value{}; UInt32 size=sizeof(T); AudioObjectPropertyAddress a{key,scope,kAudioObjectPropertyElementMain};
 check(AudioObjectGetPropertyData(object,&a,0,nullptr,&size,&value)); if(size!=sizeof(T)) throw std::runtime_error("Device property size changed"); return value;
}
struct Capture {
 LiveStats& stats; PcmRing pcm; std::array<int,6> mapping;
 std::array<float,8192*6> scratch{};
 AudioDeviceID device=0; AudioDeviceIOProcID io=nullptr;
 std::string uid;
 std::vector<AudioStreamID> streams;
 std::vector<std::pair<AudioObjectID,AudioObjectPropertySelector>> listeners;
 std::atomic<bool> failed{false}; int totalChannels=0;
 void validateIdentity() const {
  auto value=property<CFStringRef>(device,kAudioDevicePropertyDeviceUID);
  if(!value) throw std::runtime_error("Input UID unavailable");
  std::array<char,4096> buffer{};
  bool ok=CFStringGetCString(value,buffer.data(),buffer.size(),kCFStringEncodingUTF8); CFRelease(value);
  if(!ok || uid!=buffer.data()) throw std::runtime_error("Selected input identity changed");
 }
 static OSStatus changed(AudioObjectID,UInt32,const AudioObjectPropertyAddress*,void* context) {
  static_cast<Capture*>(context)->failed.store(true,std::memory_order_release); return noErr;
 }
 void listen(AudioObjectID object,AudioObjectPropertySelector selector) {
  AudioObjectPropertyAddress a{selector,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
  check(AudioObjectAddPropertyListener(object,&a,changed,this)); listeners.emplace_back(object,selector);
 }
 Capture(LiveStats& s,const SessionConfig& c):stats(s),mapping(c.mapping),uid(c.inputUid) {
  for(const auto& d:macos::enumerateDevices()) if(d.uid==c.inputUid) {
   if(device) throw std::runtime_error("Ambiguous input UID"); device=d.id; totalChannels=d.inputChannels;
  }
  if(!device || totalChannels<1) throw std::runtime_error("Selected input is missing");
  validateIdentity();
  if(!c.monitorOnly && totalChannels<6) throw std::runtime_error("BlackHole requires at least 6 input channels (install BlackHole 16ch)");
  if(property<Float64>(device,kAudioDevicePropertyNominalSampleRate)!=48000) throw std::runtime_error("Set the virtual input to 48 kHz in Audio MIDI Setup");
  if(!c.monitorOnly) for(int channel:mapping) if(channel<0 || channel>=totalChannels) throw std::runtime_error("Input channel mapping is out of range");
  AudioObjectPropertyAddress a{kAudioDevicePropertyStreams,kAudioObjectPropertyScopeInput,kAudioObjectPropertyElementMain};
  UInt32 size=0; check(AudioObjectGetPropertyDataSize(device,&a,0,nullptr,&size));
  if(!size || size%sizeof(AudioStreamID)) throw std::runtime_error("Input has no streams");
  const auto capacity=size;
  streams.resize(size/sizeof(AudioStreamID)); check(AudioObjectGetPropertyData(device,&a,0,nullptr,&size,streams.data()));
  if(size>capacity || size%sizeof(AudioStreamID)) throw std::runtime_error("Input streams changed while opening");
  streams.resize(size/sizeof(AudioStreamID));
  listeners.reserve(streams.size()+3);
  for(auto stream:streams) {
   auto f=property<AudioStreamBasicDescription>(stream,kAudioStreamPropertyVirtualFormat);
   const auto samplesPerFrame=(f.mFormatFlags&kAudioFormatFlagIsNonInterleaved)?1u:f.mChannelsPerFrame;
   if(f.mFormatID!=kAudioFormatLinearPCM || !(f.mFormatFlags&kAudioFormatFlagIsFloat) ||
     !f.mChannelsPerFrame || f.mChannelsPerFrame>64 || f.mBitsPerChannel!=32 ||
     f.mBytesPerFrame!=samplesPerFrame*4 || f.mFramesPerPacket!=1 || f.mBytesPerPacket!=f.mBytesPerFrame ||
     (f.mFormatFlags&kAudioFormatFlagIsAlignedHigh) || (f.mFormatFlags&kAudioFormatFlagIsBigEndian) || f.mSampleRate!=48000)
    throw std::runtime_error("Input must expose native float32 PCM at 48 kHz");
  }
 }
 static OSStatus callback(AudioObjectID,const AudioTimeStamp*,const AudioBufferList* input,const AudioTimeStamp*,AudioBufferList*,const AudioTimeStamp*,void* ctx) {
  auto& s=*static_cast<Capture*>(ctx);
  if(s.failed.load(std::memory_order_acquire)) return noErr;
  if(!input || !input->mNumberBuffers || input->mNumberBuffers>64) {s.failed.store(true); return noErr;}
  const auto& first=input->mBuffers[0];
  if(!first.mNumberChannels || first.mNumberChannels>64 || first.mDataByteSize%(4*first.mNumberChannels)) {s.failed.store(true); return noErr;}
  auto frames=first.mDataByteSize/(4*first.mNumberChannels);
  if(frames>8192) {s.failed.store(true); return noErr;}
  unsigned count=0;
  for(UInt32 b=0;b<input->mNumberBuffers;++b) {
   const auto& buf=input->mBuffers[b];
   if(!buf.mData || !buf.mNumberChannels || buf.mNumberChannels>64 || buf.mDataByteSize!=frames*4*buf.mNumberChannels) {s.failed.store(true); return noErr;}
   count+=buf.mNumberChannels;
  }
  if(count!=static_cast<unsigned>(s.totalChannels)) {s.failed.store(true); return noErr;}
  float peaks[6]{};
  for(unsigned frame=0;frame<frames;++frame) for(int c=0;c<6;++c) {
   int index=s.mapping[c]; float value=0;
   if(index>=0 && index<s.totalChannels) for(UInt32 b=0;b<input->mNumberBuffers;++b) {
    const auto& buf=input->mBuffers[b];
    if(index<static_cast<int>(buf.mNumberChannels)) {value=static_cast<const float*>(buf.mData)[frame*buf.mNumberChannels+index]; break;}
    index-=buf.mNumberChannels;
   }
   if(!std::isfinite(value)) value=0;
   s.scratch[frame*6+c]=value; peaks[c]=std::max(peaks[c],std::abs(value));
  }
  if(!s.pcm.write({s.scratch.data(),frames*6})) s.stats.inputDrops.fetch_add(frames,std::memory_order_relaxed);
  for(int c=0;c<6;++c) {
   float old=s.stats.peaks[c].load(std::memory_order_relaxed);
   while(old<peaks[c] && !s.stats.peaks[c].compare_exchange_weak(old,peaks[c],std::memory_order_relaxed)) {}
  }
  return noErr;
 }
 void start() {
  validateIdentity();
  if(property<Float64>(device,kAudioDevicePropertyNominalSampleRate)!=48000) throw std::runtime_error("Input sample rate changed before capture");
  listen(device,kAudioDevicePropertyDeviceIsAlive); listen(device,kAudioDevicePropertyNominalSampleRate);
  listen(device,kAudioDevicePropertyDeviceHasChanged);
  for(auto stream:streams) listen(stream,kAudioStreamPropertyVirtualFormat);
  check(AudioDeviceCreateIOProcID(device,callback,this,&io));
  if(failed.load()) throw std::runtime_error("Input changed before capture start");
  check(AudioDeviceStart(device,io));
 }
 void stop() {
  OSStatus stopped=noErr;
  if(io) {
   stopped=AudioDeviceStop(device,io); auto detached=AudioDeviceDestroyIOProcID(device,io);
   if(detached!=noErr) {fprintf(stderr,"Capture callback detach failed; terminating engine to preserve callback lifetime\n"); fflush(stderr); std::_Exit(4);}
   io=nullptr;
  }
  for(auto [object,selector]:listeners) {
   AudioObjectPropertyAddress a{selector,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
   if(AudioObjectRemovePropertyListener(object,&a,changed,this)!=noErr) {
    fprintf(stderr,"Capture listener detach failed; terminating engine to preserve callback lifetime\n"); fflush(stderr); std::_Exit(4);
   }
  }
  listeners.clear(); check(stopped);
 }
 ~Capture() {try {stop();} catch(...) {}}
};
class LiveSource:public macos::LiveCarrierSource {
 const CodecSpec& spec; LiveStats& stats; Capture& capture;
 std::unique_ptr<IAudioEncoder> encoder; std::unique_ptr<IecMux> mux;
 ByteRing bytes; std::array<uint8_t,8192> packet{}; std::array<uint8_t,6144> burst{},silence{},current{};
 std::array<float,1536*6> pcm{}; int frameSize=0,offset=0;
 std::chrono::steady_clock::time_point nextDeviceCheck{};
public:
 LiveSource(const SessionConfig& c,LiveStats& s,Capture& cap):spec(codecSpec(c.codec)),stats(s),capture(cap),encoder(makeEncoder(c.codec)) {
  if(!encoder->open({48000,6,spec.bitrate})) throw std::runtime_error("Encoder could not be opened");
  mux=std::make_unique<IecMux>(spec); frameSize=encoder->capabilities().framesPerPacket;
  if(frameSize<1 || frameSize>1536) throw std::runtime_error("Unsupported codec frame size");
  EncodedPacket encoded{packet,0};
  if(!encoder->encode({{pcm.data(),static_cast<std::size_t>(frameSize*6)},static_cast<std::size_t>(frameSize)},encoded) || !encoded.size)
   throw std::runtime_error("Encoder did not produce a silence frame");
  if(mux->wrap({packet.data(),encoded.size},silence)!=spec.burstBytes) throw std::runtime_error("Unexpected silence carrier size");
  offset=spec.burstBytes; bytes.write({silence.data(),static_cast<std::size_t>(spec.burstBytes)});
 }
 bool cancelled() const noexcept override {return stats.cancel.load();}
 void started() override {stats.state.store(3);}
 void pump() override {
  if(capture.failed.load()) throw std::runtime_error("Input format changed or capture buffer invalid");
  auto now=std::chrono::steady_clock::now();
  // HAL property queries can block. Keep them off the IO callback and avoid a
  // query on every 1 ms encoding pass.
  if(now>=nextDeviceCheck) {
   capture.validateIdentity();
   if(!property<UInt32>(capture.device,kAudioDevicePropertyDeviceIsAlive)) throw std::runtime_error("Virtual input disconnected");
   if(property<Float64>(capture.device,kAudioDevicePropertyNominalSampleRate)!=48000) throw std::runtime_error("Input sample rate changed");
   nextDeviceCheck=now+std::chrono::milliseconds(100);
  }
  auto available=capture.pcm.count()/6;
  if(available>static_cast<std::size_t>(frameSize*3)) {
   auto trim=available-frameSize*2; capture.pcm.discard(trim*6); stats.trimmedFrames.fetch_add(trim);
  }
  stats.queuedFrames.store(static_cast<int>(capture.pcm.count()/6));
  if(bytes.count()>=static_cast<std::size_t>(spec.burstBytes)) return; // Output clock is master, no unbounded encoded queue.
  if(!capture.pcm.read({pcm.data(),static_cast<std::size_t>(frameSize*6)})) return;
  EncodedPacket encoded{packet,0};
  if(!encoder->encode({{pcm.data(),static_cast<std::size_t>(frameSize*6)},static_cast<std::size_t>(frameSize)},encoded)) throw std::runtime_error("Encoder error");
  if(!encoded.size) return;
  auto size=mux->wrap({packet.data(),encoded.size},burst);
  if(size!=spec.burstBytes || !bytes.write({burst.data(),static_cast<std::size_t>(size)})) throw std::runtime_error("Invalid or overflowing IEC carrier");
  stats.packets.fetch_add(1);
 }
 bool fill(std::span<uint8_t> out,bool swap) noexcept override {
  if(out.empty() || out.size()%4) return false;
  for(std::size_t at=0;at<out.size();) {
   if(offset==spec.burstBytes) {
    if(!bytes.read({current.data(),static_cast<std::size_t>(spec.burstBytes)})) {
     std::memcpy(current.data(),silence.data(),spec.burstBytes); stats.underruns.fetch_add(1,std::memory_order_relaxed);
    }
    offset=0;
   }
   auto n=std::min<std::size_t>(out.size()-at,spec.burstBytes-offset);
   if(swap) for(std::size_t i=0;i<n;i+=2) {out[at+i]=current[offset+i+1]; out[at+i+1]=current[offset+i];}
   else std::memcpy(out.data()+at,current.data()+offset,n);
   offset+=static_cast<int>(n); at+=n;
  }
  return true;
 }
};
}
void runSession(const SessionConfig& config,LiveStats& stats) {
 pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE,0);
 stats.active.store(true); stats.setError(""); int retries=0;
 do {
  try {
   if(stats.cancel.load()) break;
   stats.state.store(retries?5:1);
   auto capture=std::make_unique<Capture>(stats,config);
   if(config.monitorOnly) {
    if(stats.cancel.load()) break;
    capture->start(); stats.state.store(2);
    while(!stats.cancel.load()) {
     if(capture->failed.load() || !property<UInt32>(capture->device,kAudioDevicePropertyDeviceIsAlive)) throw std::runtime_error("Virtual input disconnected");
     capture->pcm.discard(capture->pcm.count()); std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    capture->stop(); break;
   }
   LiveSource live(config,stats,*capture);
   if(stats.cancel.load()) break;
   capture->start();
   auto result=macos::playLive(config.outputUid,live);
   if(!result.cleanupErrors.empty()) {
    fprintf(stderr,"Fatal output cleanup failure; retaining live callback context until process termination\n");
    for(const auto& error:result.cleanupErrors) fprintf(stderr,"%s\n",error.c_str());
    fflush(stderr); std::_Exit(4);
   }
   capture->stop();
   if(!result.error.empty() && !stats.cancel.load()) throw std::runtime_error(result.error);
   break;
  } catch(const std::exception& e) {
   stats.setError(e.what());
   if(stats.cancel.load() || !config.reconnect || ++retries>3) {stats.state.store(4); break;}
   stats.state.store(5);
   for(int i=0;i<30 && !stats.cancel.load();++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
 } while(!stats.cancel.load());
 if(stats.cancel.load()) stats.setError("");
 if(stats.cancel.load() || stats.state.load()!=4) stats.state.store(0);
 stats.queuedFrames.store(0);
 for(auto& peak:stats.peaks) peak.store(0);
 stats.active.store(false);
}
}
