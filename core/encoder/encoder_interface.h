#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
namespace ac3dtsbridge {
// Canonical interleaved float order: FL FR FC LFE SL SR.
struct EncoderConfig { int sampleRate=48000; int channels=6; int bitrate=640000; };
struct AudioFrame { std::span<const float> samples; std::size_t frames=0; };
// Caller owns fixed output storage; encode must report bytes written.
struct EncodedPacket { std::span<std::uint8_t> storage; std::size_t size=0; };
struct CodecCapabilities { bool available=false; int framesPerPacket=0; };
class IAudioEncoder {
public:
 virtual ~IAudioEncoder()=default;
 virtual bool open(const EncoderConfig&)=0;
 virtual bool encode(const AudioFrame&,EncodedPacket&)=0;
 // Offline end of stream. Repeated calls return size=0 once drained; flush resets.
 virtual bool drain(EncodedPacket& out) {out.size=0; return true;}
 virtual void flush()=0;
 virtual CodecCapabilities capabilities() const=0;
};
// Ac3Encoder implementation belongs to Phase 1; DTS belongs to Phase 4.
}
