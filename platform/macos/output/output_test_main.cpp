#include "core_audio_output.h"
#include "tools/offline/fixture.h"
#include <csignal>
#include <iostream>
#include <stdexcept>
#include <string>
namespace {
volatile std::sig_atomic_t interrupted=0;
void signalHandler(int) {interrupted=1;}
}
int main(int argc,char** argv) {
 try {
  if(argc==2 && std::string(argv[1])=="--help") {
   std::cout << "Experimental offline AC-3 output test\nUsage: AC3DTSBridgeOutputTest --output-uid <exact UID> --fixture <speakers.spdif> --play\n"
    "Temporarily owns the selected digital output and changes its stream formats. Attempts restoration on normal/error exit; cleanup failures are reported.\n"
    "No default-device changes. Requires compressed physical AND virtual carrier; never falls back to PCM.\n"; return 0;
  }
  std::string uid,path; bool play=false;
  for(int i=1;i<argc;++i) {
   std::string arg=argv[i];
   if(arg=="--output-uid" && uid.empty() && i+1<argc) uid=argv[++i];
   else if(arg=="--fixture" && path.empty() && i+1<argc) path=argv[++i];
   else if(arg=="--play" && !play) play=true;
   else throw std::runtime_error("Unknown, duplicated or incomplete argument; use --help");
  }
  if(uid.empty() || path.empty() || !play) throw std::runtime_error("Exact UID, verified fixture and --play are required; use --help");
  auto fixture=ac3dtsbridge::offline::readFixture(path.c_str());
  ac3dtsbridge::offline::verify(fixture); // All decoding/IO/allocation precedes device ownership.
  auto silence=ac3dtsbridge::offline::generate(true);
  silence.resize(6144);
  std::vector<uint8_t> program; program.reserve((8+48+32)*6144);
  for(int i=0;i<8;++i) program.insert(program.end(),silence.begin(),silence.end());
  program.insert(program.end(),fixture.begin(),fixture.end());
  for(int i=0;i<32;++i) program.insert(program.end(),silence.begin(),silence.end());
  std::signal(SIGINT,signalHandler); std::signal(SIGTERM,signalHandler);
  std::cerr << "Offline test requested for exact UID. A compatible device will be owned temporarily; no fallback.\n";
  auto result=ac3dtsbridge::macos::playOffline(uid,program,silence,interrupted);
  if(!result.error.empty()) std::cerr << result.error << '\n';
  for(const auto& e:result.cleanupErrors) std::cerr << "Cleanup failure: " << e << '\n';
  if(!result.cleanupErrors.empty()) return 4;
  if(!result.ok()) return 1;
  std::cout << "Carrier data submitted and original formats/ownership restored. Receiver decode is NOT verified by software.\n";
  return 0;
 } catch(const std::exception& e) {std::cerr << e.what() << '\n'; return 2;}
}
