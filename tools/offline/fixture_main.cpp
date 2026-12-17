#include "fixture.h"
#include <cstdio>
#include <iostream>
#include <stdexcept>
#include <string_view>
extern "C" {
#include <libavcodec/avcodec.h>
}
using namespace ac3dtsbridge::offline;
namespace { void require(bool ok,const char* message) {if(!ok) throw std::runtime_error(message);} }
int main(int argc,char** argv) {
 try {
  if(argc==2 && std::string_view(argv[1])=="--version") {
   std::cout << av_version_info() << '\n' << avcodec_configuration() << '\n' << avcodec_license() << '\n'; return 0;
  }
  if(argc==2 && std::string_view(argv[1])=="--self-test") {
   auto data=generate(); verify(data);
   auto bad=data; bad[6]^=1; bool rejected=false;
   try {verify(bad);} catch(const std::runtime_error&) {rejected=true;}
   require(rejected,"Corrupted fixture accepted");
   bad=data; bad[burstBytes-1]=1; rejected=false;
   try {verify(bad);} catch(const std::runtime_error&) {rejected=true;}
   require(rejected,"Corrupted padding accepted");
   std::cout << "PASS: 48 IEC bursts, 48k/640k AC-3, six isolated speakers, corrupt input rejection\n"; return 0;
  }
  if(argc==3 && std::string_view(argv[1])=="--verify") {
   verify(readFixture(argv[2])); std::cout << "PASS: IEC structure and decoded six-channel fixture\n"; return 0;
  }
  if(argc==3 && std::string_view(argv[1])=="--generate") {
   auto data=generate(); verify(data);
   // Never overwrite an existing artifact accidentally.
   auto* file=std::fopen(argv[2],"wbx"); require(file,"Cannot create new fixture (file may already exist)");
   bool ok=std::fwrite(data.data(),1,data.size(),file)==data.size(); int closed=std::fclose(file);
   require(ok && closed==0,"Fixture write failed");
   std::cout << "Generated 1.536s offline fixture: FL C FR SR SL LFE. No audio played.\n"; return 0;
  }
  std::cout << "Usage: AC3DTSBridgeFixture --generate <new.spdif> | --verify <fixture.spdif> | --self-test | --version\n";
  return argc==2 && std::string_view(argv[1])=="--help"?0:2;
 } catch(const std::exception& e) {std::cerr << e.what() << '\n'; return 1;}
}
