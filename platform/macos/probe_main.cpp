#include "device_probe.h"
#include <iostream>
#include <string_view>
int main(int argc,char** argv) {
 try {
  if(argc==2 && std::string_view(argv[1])=="--probe") {
   std::cout << ac3dtsbridge::macos::diagnosticsJson(ac3dtsbridge::macos::enumerateDevices()); return 0;
  }
  if(argc==3 && std::string_view(argv[1])=="--preflight") {
   auto devices=ac3dtsbridge::macos::enumerateDevices();
   const auto& d=ac3dtsbridge::macos::selectOutputByUid(devices,argv[2]);
   for(const auto& stream:d.outputStreams) for(const auto& f:stream.physicalFormats)
    if(ac3dtsbridge::macos::isUsableAc3Carrier(f)) {
     std::cout << "{\"readOnly\":true,\"carrierCandidate\":true,\"playbackVerified\":false}\n"; return 0;
    }
   std::cerr << "Selected output does not advertise the supported 48 kHz IEC carrier profile. No audio played.\n"; return 3;
  }
  std::cout << "AC3-DTS Bridge macOS M0\nUsage:\n  AC3DTSBridgeProbe --probe\n"
   "  AC3DTSBridgeProbe --preflight <exact-output-uid>\n"
   "Read-only. No format changes, device ownership or playback.\n";
  return argc==2 && std::string_view(argv[1])=="--help" ? 0 : 2;
 } catch(const std::exception& e) {std::cerr << e.what() << '\n'; return 1;}
}
