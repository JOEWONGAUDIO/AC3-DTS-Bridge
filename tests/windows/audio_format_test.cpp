#include "platform/windows/audio_format.h"
#include "core/streaming/burst_cursor.h"
#include <vector>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>
using namespace ac3dtsbridge::windows;
void require(bool value){if(!value)throw std::runtime_error("Windows PCM / speaker mapping contract failed");}
int main(){
 try {
  require(speakerMapping(0x60f,6)==std::array<int,6>{0,1,2,3,4,5});
  require(speakerMapping(0x3f,6)==std::array<int,6>{0,1,2,3,4,5});
  require(speakerMapping(0x63f,8)==std::array<int,6>{0,1,2,3,6,7});
  require(speakerMapping(3,2)==std::array<int,6>{0,1,-1,-1,-1,-1});
  uint8_t minimum16[]={0,128},maximum24[]={255,255,127},minimum24[]={0,0,128};
  require(pcmSample(minimum16,16,16,false)==-1.f);
  require(pcmSample(minimum24,24,24,false)==-1.f);
  require(pcmSample(maximum24,24,24,false)>.99999f);
  float sample=std::numeric_limits<float>::quiet_NaN();require(pcmSample(reinterpret_cast<uint8_t*>(&sample),32,32,true)==0.f);
  sample=2;require(pcmSample(reinterpret_cast<uint8_t*>(&sample),32,32,true)==1.f);
  int32_t leftAligned=-2147483647-1;require(pcmSample(reinterpret_cast<uint8_t*>(&leftAligned),32,24,false)==-1.f);
  for(size_t size:{2048u,6144u}) {
   ac3dtsbridge::BurstCursor cursor(size);std::vector<uint8_t> burst(size),observed;size_t sequence=0;
   for(size_t chunk:{12u,1000u,36u,4096u,140u,8192u,16u}) {
    std::vector<uint8_t> block(chunk);size_t position=0;
    while(position<chunk) {
     if(cursor.atBoundary()){for(size_t i=0;i<size;++i)burst[i]=static_cast<uint8_t>((sequence*31+i)%251);++sequence;}
     position+=cursor.copy(std::span(block).subspan(position),burst);
    }
    observed.insert(observed.end(),block.begin(),block.end());
   }
   for(size_t i=0;i<observed.size();++i)require(observed[i]==static_cast<uint8_t>(((i/size)*31+i%size)%251));
  }
  std::puts("PASS: Windows 5.1 side/back, 7.1 mapping, missing speakers, PCM16/24/32 Float32 edges and fragmented AC-3/DTS carriers");return 0;
 }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
