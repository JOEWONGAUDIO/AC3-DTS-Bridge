#pragma once
#include <CoreAudio/CoreAudio.h>
#include <string>
#include <optional>
#include <cstdint>
#include <vector>
namespace ac3dtsbridge::macos {
struct PhysicalFormat {
 AudioStreamBasicDescription format{};
 AudioValueRange rates{};
};
struct Stream {
 AudioStreamID id{};
 std::optional<UInt32> latencyFrames;
 std::vector<PhysicalFormat> physicalFormats, virtualFormats;
 std::optional<AudioStreamBasicDescription> currentPhysical, currentVirtual;
};
struct Device {
 AudioDeviceID id{}; // Session-local diagnostic only; persist uid instead.
 std::string uid, name, modelUid;
 UInt32 transport{}, inputChannels{}, outputChannels{}, bufferFrames{};
 Float64 sampleRate{};
 std::optional<UInt32> outputLatencyFrames, outputSafetyOffsetFrames;
 std::optional<AudioValueRange> bufferFrameRange;
 std::vector<Stream> outputStreams;
 std::vector<std::string> errors;
};
bool isUsableAc3Carrier(const PhysicalFormat& format);
const Device& selectOutputByUid(const std::vector<Device>& devices, const std::string& uid);
bool advertisesAc3At48k(const PhysicalFormat& format);
std::string jsonString(const std::string& value);
std::vector<Device> enumerateDevices();
std::string diagnosticsJson(const std::vector<Device>& devices);
}
