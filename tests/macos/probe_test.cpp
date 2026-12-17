#include "platform/macos/device_probe.h"
#include <iostream>
#include <stdexcept>
#include <limits>
using namespace ac3dtsbridge::macos;
void require(bool ok) {if(!ok) throw std::runtime_error("Probe contract failed");}
int main() {
 PhysicalFormat f{}; f.rates={48000,48000}; f.format.mFormatID=kAudioFormatLinearPCM;
 require(!advertisesAc3At48k(f));
 f.format.mFormatID=kAudioFormatAC3; require(!advertisesAc3At48k(f));
 f.format.mFormatID=kAudioFormat60958AC3; require(advertisesAc3At48k(f));
 f.rates={44100,44100}; require(!advertisesAc3At48k(f));
 f.rates={32000,96000}; require(advertisesAc3At48k(f));
 f.rates={96000,32000}; require(!advertisesAc3At48k(f));
 require(jsonString("a\"\\\n")=="\"a\\\"\\\\\\u000a\"");
 require(jsonString("设备")=="\"设备\"");
 f.rates={48000,48000}; f.format.mChannelsPerFrame=2;
 f.format.mBytesPerFrame=4; f.format.mBitsPerChannel=16;
 f.format.mFramesPerPacket=1; f.format.mBytesPerPacket=4;
 require(isUsableAc3Carrier(f));
 f.format.mFramesPerPacket=1536; f.format.mBytesPerPacket=6144; require(isUsableAc3Carrier(f));
 f.format.mBytesPerPacket=1234; require(!isUsableAc3Carrier(f));
 f.format.mFramesPerPacket=1; f.format.mBytesPerPacket=4;
 f.format.mFormatFlags=kAudioFormatFlagIsNonInterleaved; require(!isUsableAc3Carrier(f));
 f.format.mFormatFlags=kAudioFormatFlagIsFloat; require(!isUsableAc3Carrier(f));
 f.format.mFormatFlags=kAudioFormatFlagIsAlignedHigh; require(!isUsableAc3Carrier(f));
 f.format.mFormatFlags=0; f.format.mChannelsPerFrame=6; require(!isUsableAc3Carrier(f));
 f.format.mChannelsPerFrame=2; f.rates.mMinimum=std::numeric_limits<double>::quiet_NaN();
 require(!advertisesAc3At48k(f));
 std::vector<Device> devices(1); devices[0].uid="exact"; devices[0].outputChannels=2;
 require(selectOutputByUid(devices,"exact").uid=="exact");
 auto fails=[&](const std::string& uid) {
  bool failed=false; try {selectOutputByUid(devices,uid);} catch(const std::runtime_error&) {failed=true;}
  require(failed);
 };
 fails(""); fails("missing");
 devices[0].errors.push_back("hotplug"); fails("exact"); devices[0].errors.clear();
 devices.push_back(devices[0]); fails("exact");
 std::cout << "PASS: carrier identity, rate ranges, JSON escaping\n";
}
