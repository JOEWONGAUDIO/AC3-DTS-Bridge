#include "device_probe.h"
#include <CoreFoundation/CoreFoundation.h>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <sstream>
#include <stdexcept>
namespace ac3dtsbridge::macos {
namespace {
AudioObjectPropertyAddress address(AudioObjectPropertySelector s,AudioObjectPropertyScope scope=kAudioObjectPropertyScopeGlobal) {
 return {s,scope,kAudioObjectPropertyElementMain};
}
void check(OSStatus status,const char* context) {
 if(status!=noErr) throw std::runtime_error(std::string(context)+": OSStatus "+std::to_string(status));
}
template<class T> T scalar(AudioObjectID id,AudioObjectPropertySelector key,AudioObjectPropertyScope scope=kAudioObjectPropertyScopeGlobal) {
 T value{}; UInt32 bytes=sizeof(T); auto a=address(key,scope);
 check(AudioObjectGetPropertyData(id,&a,0,nullptr,&bytes,&value),"Read property");
 if(bytes!=sizeof(T)) throw std::runtime_error("Unexpected scalar property size");
 return value;
}
template<class T> std::vector<T> list(AudioObjectID id,AudioObjectPropertySelector key,AudioObjectPropertyScope scope=kAudioObjectPropertyScopeGlobal) {
 auto a=address(key,scope);
 // A device may disappear or its stream list change during enumeration.
 for(int attempt=0;attempt<3;++attempt) {
  UInt32 bytes=0; check(AudioObjectGetPropertyDataSize(id,&a,0,nullptr,&bytes),"Property size");
  if(bytes%sizeof(T)) throw std::runtime_error("Invalid array property size");
  if(!bytes) return {};
  std::vector<T> result(bytes/sizeof(T));
  auto status=AudioObjectGetPropertyData(id,&a,0,nullptr,&bytes,result.data());
  if(status==kAudioHardwareBadPropertySizeError) continue;
  check(status,"Read array property");
  if(bytes%sizeof(T) || bytes>result.size()*sizeof(T)) throw std::runtime_error("Changed array property size");
  result.resize(bytes/sizeof(T)); return result;
 }
 throw std::runtime_error("Device changed repeatedly during enumeration");
}
std::string stringProperty(AudioObjectID id,AudioObjectPropertySelector key) {
 auto ref=scalar<CFStringRef>(id,key);
 if(!ref) return {};
 auto size=CFStringGetMaximumSizeForEncoding(CFStringGetLength(ref),kCFStringEncodingUTF8)+1;
 std::vector<char> buffer(static_cast<std::size_t>(size));
 bool ok=CFStringGetCString(ref,buffer.data(),size,kCFStringEncodingUTF8); CFRelease(ref);
 if(!ok) throw std::runtime_error("Cannot convert device string to UTF-8");
 return buffer.data();
}
UInt32 channels(AudioDeviceID id,AudioObjectPropertyScope scope) {
 auto a=address(kAudioDevicePropertyStreamConfiguration,scope); UInt32 bytes=0;
 check(AudioObjectGetPropertyDataSize(id,&a,0,nullptr,&bytes),"Stream configuration size");
 if(bytes<offsetof(AudioBufferList,mBuffers)) throw std::runtime_error("Invalid buffer list size");
 // uint64 storage supplies sufficient alignment for AudioBufferList.
 std::vector<std::uint64_t> storage((bytes+7)/8); auto capacity=storage.size()*8;
 check(AudioObjectGetPropertyData(id,&a,0,nullptr,&bytes,storage.data()),"Stream configuration");
 auto* buffers=reinterpret_cast<const AudioBufferList*>(storage.data());
 if(bytes>capacity || bytes<offsetof(AudioBufferList,mBuffers) ||
 buffers->mNumberBuffers>(bytes - offsetof(AudioBufferList,mBuffers))/sizeof(AudioBuffer))
 throw std::runtime_error("Invalid audio buffer list");
 UInt32 count=0; for(UInt32 i=0;i<buffers->mNumberBuffers;++i) count+=buffers->mBuffers[i].mNumberChannels;
 return count;
}
std::string fourcc(UInt32 value) {
 std::string s; for(int shift=24;shift>=0;shift-=8) {
 char c=char((value>>shift)&255); s+=c>=32 && c<=126 ? c : '?';
 } return s;
}
}
std::vector<Device> enumerateDevices() {
 std::vector<Device> result;
 for(auto id:list<AudioDeviceID>(kAudioObjectSystemObject,kAudioHardwarePropertyDevices)) {
  Device d; d.id=id;
  auto read=[&](const char* context,auto operation) {
   try {operation();} catch(const std::exception& e) {d.errors.push_back(std::string(context)+": "+e.what());}
  };
  read("UID",[&]{d.uid=stringProperty(id,kAudioDevicePropertyDeviceUID);});
  read("Name",[&]{d.name=stringProperty(id,kAudioObjectPropertyName);});
  read("Model UID",[&]{d.modelUid=stringProperty(id,kAudioDevicePropertyModelUID);});
  read("Transport",[&]{d.transport=scalar<UInt32>(id,kAudioDevicePropertyTransportType);});
  read("Input channels",[&]{d.inputChannels=channels(id,kAudioObjectPropertyScopeInput);});
  read("Output channels",[&]{d.outputChannels=channels(id,kAudioObjectPropertyScopeOutput);});
  read("Sample rate",[&]{d.sampleRate=scalar<Float64>(id,kAudioDevicePropertyNominalSampleRate);});
  read("Buffer frames",[&]{d.bufferFrames=scalar<UInt32>(id,kAudioDevicePropertyBufferFrameSize);});
  read("Buffer range",[&]{d.bufferFrameRange=scalar<AudioValueRange>(id,kAudioDevicePropertyBufferFrameSizeRange);});
  if(d.outputChannels) {
   read("Output device latency",[&]{d.outputLatencyFrames=scalar<UInt32>(id,kAudioDevicePropertyLatency,kAudioObjectPropertyScopeOutput);});
   read("Output safety offset",[&]{d.outputSafetyOffsetFrames=scalar<UInt32>(id,kAudioDevicePropertySafetyOffset,kAudioObjectPropertyScopeOutput);});
  }
  read("Output streams",[&]{
   for(auto streamId:list<AudioStreamID>(id,kAudioDevicePropertyStreams,kAudioObjectPropertyScopeOutput)) {
    Stream s; s.id=streamId;
    read("Stream latency",[&]{s.latencyFrames=scalar<UInt32>(streamId,kAudioStreamPropertyLatency);});
    read("Current physical format",[&]{s.currentPhysical=scalar<AudioStreamBasicDescription>(streamId,kAudioStreamPropertyPhysicalFormat);});
    read("Current virtual format",[&]{s.currentVirtual=scalar<AudioStreamBasicDescription>(streamId,kAudioStreamPropertyVirtualFormat);});
    read("Virtual formats",[&]{
     for(const auto& f:list<AudioStreamRangedDescription>(streamId,kAudioStreamPropertyAvailableVirtualFormats))
      s.virtualFormats.push_back({f.mFormat,f.mSampleRateRange});
    });
    read("Physical formats",[&]{
     for(const auto& f:list<AudioStreamRangedDescription>(streamId,kAudioStreamPropertyAvailablePhysicalFormats))
      s.physicalFormats.push_back({f.mFormat,f.mSampleRateRange});
    });
    d.outputStreams.push_back(std::move(s));
   }
  });
  result.push_back(std::move(d));
 }
 return result;
}
std::string diagnosticsJson(const std::vector<Device>& devices) {
 std::ostringstream out;
 out << "{\"schemaVersion\":1,\"readOnly\":true,\"receiverDecodeVerified\":false,\"devices\":[";
 bool first=true;
 for(const auto& d:devices) {
  if(!first) out << ','; first=false;
  bool ac3=false; for(const auto& s:d.outputStreams) for(const auto& f:s.physicalFormats) ac3|=advertisesAc3At48k(f);
  out << "{\"uid\":" << jsonString(d.uid) << ",\"name\":" << jsonString(d.name)
      << ",\"modelUid\":" << jsonString(d.modelUid) << ",\"transportFourCC\":" << jsonString(fourcc(d.transport))
      << ",\"inputChannels\":" << d.inputChannels << ",\"outputChannels\":" << d.outputChannels
      << ",\"sampleRate\":" << (std::isfinite(d.sampleRate)?d.sampleRate:0)
      << ",\"bufferFrames\":" << d.bufferFrames
      << ",\"outputDeviceLatencyFrames\":" << (d.outputLatencyFrames?std::to_string(*d.outputLatencyFrames):"null")
      << ",\"outputSafetyOffsetFrames\":" << (d.outputSafetyOffsetFrames?std::to_string(*d.outputSafetyOffsetFrames):"null")
      << ",\"bufferMinFrames\":" << (d.bufferFrameRange?std::to_string(d.bufferFrameRange->mMinimum):"null")
      << ",\"bufferMaxFrames\":" << (d.bufferFrameRange?std::to_string(d.bufferFrameRange->mMaximum):"null")
      << ",\"blackHoleUidCandidate\":" << ((d.uid.rfind("BlackHole",0)==0 && d.modelUid.rfind("BlackHole",0)==0)?"true":"false")
      << ",\"multichannelCaptureAt48kCandidate\":" << ((d.inputChannels>=6 && d.sampleRate==48000)?"true":"false")
      << ",\"ac3Carrier48kAdvertised\":" << (ac3?"true":"false")
      << ",\"dtsSupport\":\"unverified\",\"outputStreams\":[";
  bool fs=true;
  for(const auto& s:d.outputStreams) {
   if(!fs) out << ','; fs=false; out << "{\"latencyFrames\":" << (s.latencyFrames?std::to_string(*s.latencyFrames):"null") << ",\"physicalFormats\":["; bool ff=true;
   auto writeFormat=[&](const PhysicalFormat& f) {
    out << "{\"format\":" << jsonString(fourcc(f.format.mFormatID))
        << ",\"formatId\":" << f.format.mFormatID
        << ",\"formatFlags\":" << f.format.mFormatFlags
        << ",\"nominalRate\":" << (std::isfinite(f.format.mSampleRate)?f.format.mSampleRate:0)
        << ",\"bytesPerPacket\":" << f.format.mBytesPerPacket
        << ",\"framesPerPacket\":" << f.format.mFramesPerPacket
        << ",\"bytesPerFrame\":" << f.format.mBytesPerFrame
        << ",\"bitsPerChannel\":" << f.format.mBitsPerChannel
        << ",\"carrierProfileAccepted\":" << (isUsableAc3Carrier(f)?"true":"false")
        << ",\"channels\":" << f.format.mChannelsPerFrame
        << ",\"minRate\":" << (std::isfinite(f.rates.mMinimum)?f.rates.mMinimum:0)
        << ",\"maxRate\":" << (std::isfinite(f.rates.mMaximum)?f.rates.mMaximum:0) << '}';
   };
   for(const auto& f:s.physicalFormats) {
    if(!ff) out << ','; ff=false; writeFormat(f);
   }
   out << "],\"virtualFormats\":["; ff=true;
   for(const auto& f:s.virtualFormats) {
    if(!ff) out << ','; ff=false; writeFormat(f);
   }
   out << "],\"currentPhysical\":";
   if(s.currentPhysical) writeFormat({*s.currentPhysical,{s.currentPhysical->mSampleRate,s.currentPhysical->mSampleRate}});
   else out << "null";
   out << ",\"currentVirtual\":";
   if(s.currentVirtual) writeFormat({*s.currentVirtual,{s.currentVirtual->mSampleRate,s.currentVirtual->mSampleRate}});
   else out << "null";
   out << '}';
  }
  out << "],\"errors\":["; bool fe=true;
  for(const auto& e:d.errors) {if(!fe) out << ','; fe=false; out << jsonString(e);}
  out << "]}";
 }
 out << "]}\n"; return out.str();
}
}
