#include "core/streaming/buffering.h"
#include "core/streaming/ring.h"
#include <algorithm>
#include <cstdint>
#include <deque>
#include <iostream>
#include <stdexcept>
using ac3dtsbridge::StreamBuffering;
void require(bool b,const char* m){if(!b)throw std::runtime_error(m);}
struct Result {uint64_t gaps=0,trimmed=0,packets=0,fallbacks=0;double firstAge=0;};
Result simulate(bool gaming,size_t output,size_t packet,size_t capacity,size_t offset,size_t stall,size_t stallPhase) {
 constexpr size_t Q=1536;
 const auto stable=StreamBuffering::forDevice(Q,output,capacity,true);
 const auto fast=StreamBuffering::forDevice(Q,output,capacity,true,packet,true);
 bool game=gaming && fast.primeSourceFrames<stable.primeSourceFrames,primed=false,played=false;
 size_t pcm=0,current=0;uint64_t accepted=0,read=0,taken=0;
 std::deque<uint64_t> ready;Result r;uint64_t expected=0;
 // The same carrier warmup and capture origin in both arms isolate prefill.
 const uint64_t origin=((3*Q+output-1)/output)*output+offset;
 uint64_t capture=origin+packet,render=0,encoder=0;
 for(uint64_t now=0;now<48000*15;) {
  now=std::min({capture,render,encoder});
  if(now==capture){accepted+=packet;pcm+=packet;capture+=packet;}
  if(now==encoder) {
   encoder+=48;
   if((now+stallPhase)%4800>=stall) {
    const auto trim=stable.trimFrames(pcm);pcm-=trim;read+=trim;r.trimmed+=trim;
    while(pcm>=Q && ready.size()<(game?fast.targetBursts:stable.targetBursts)){pcm-=Q;ready.push_back(read);read+=Q;}
   }
  }
  if(now==render) {
   render+=output;
   for(size_t remaining=output;remaining;) {
    if(!current) {
     const auto& policy=game?fast:stable;
     const auto pending=StreamBuffering::pendingFrames(accepted,r.trimmed,taken);
     const double age=ready.empty()?-1.:double(now+output-remaining-origin-ready.front())/48.;
     if(!primed && (game?policy.canPrimeGaming(ready.size(),pending,age):policy.canPrime(ready.size(),pending)))primed=true;
     if(primed && !ready.empty()) {
      const auto source=ready.front();ready.pop_front();taken+=Q;
      require(source==expected,"PCM packet lost or reordered");expected+=Q;++r.packets;
      if(!played)r.firstAge=double(now+output-remaining-origin-source)/48.;played=true;
     }else {
      primed=false;
      if(played){++r.gaps;if(game){game=false;++r.fallbacks;}}
     }
     current=Q;
    }
    const auto n=std::min(current,remaining);current-=n;remaining-=n;
   }
  }
 }
 return r;
}
int main(){try{
 const auto stable=StreamBuffering::forDevice(1536,160,1056,true);
 const auto game=StreamBuffering::forDevice(1536,160,1056,true,480,true);
 require(stable.primeSourceFrames==3072 && game.primeSourceFrames==2368 && game.strictPrime,"Unexpected actual-device profile");
 require(stable.targetBursts==2 && game.targetBursts==1,"Low-latency steady queue not applied");
 require(game.pcmRetainFrames==stable.pcmRetainFrames && game.pcmHighFrames==stable.pcmHighFrames,"Trim protection changed");
 const auto dts=StreamBuffering::forDevice(512,160,1056,true,480,true);
 const auto dtsStable=StreamBuffering::forDevice(512,160,1056,false);
 require(dts.targetBursts==1 && dtsStable.targetBursts==3 && dts.primeSourceFrames==1344 && dts.strictPrime,"Unexpected DTS low-latency profile");
 require(StreamBuffering::supportsAc3Gaming(512,160,1056,480) && !StreamBuffering::supportsAc3Gaming(512,960,1056,480),"DTS gaming timing contract failed");
 require(!game.canPrime(0,UINT64_MAX) && game.canPrime(1,0),"Low-latency prime contract");
 require(!game.canPrimeGaming(1,0,-1) && !game.canPrimeGaming(1,0,49.) && game.canPrimeGaming(1,0,49.34),"Low-latency strict prime contract failed");
 ac3dtsbridge::SpscRing<uint32_t,8> peekRing;uint32_t head=99;require(!peekRing.peek(head),"Empty queue peek succeeded");
 for(uint32_t n=0;n<32;++n){require(peekRing.write(std::span<const uint32_t>(&n,1)),"Peek write failed");require(peekRing.peek(head)&&head==n&&peekRing.count()==1,"Peek changed queue or read wrong item");require(peekRing.read(std::span<uint32_t>(&head,1))&&head==n&&peekRing.count()==0,"Peek/read order changed");}
 for(auto p:{0u,481u,960u})require(StreamBuffering::forDevice(1536,160,1056,true,p).primeSourceFrames==stable.primeSourceFrames,"Unsupported capture timing enabled gaming");
 require(!StreamBuffering::supportsAc3Gaming(1536,960,1056,480),"Large output enabled gaming");
 require(!StreamBuffering::supportsAc3Gaming(1536,160,4800,480),"Large capture enabled gaming");
 require(StreamBuffering::forDevice(512,160,1056,false,480).primeSourceFrames==StreamBuffering::forDevice(512,160,1056,false).primeSourceFrames,"DTS policy changed");
 size_t cases=0,improved=0;uint64_t overloadGaps=0,fallbacks=0,moderateGaps=0;
 for(size_t output:{160u,240u,480u})for(size_t packet:{240u,480u})for(size_t offset:{0u,160u,480u,960u,1440u})for(size_t phase:{0u,1200u,2400u,3600u}) {
  const auto a=simulate(false,output,packet,1056,offset,144,phase),b=simulate(true,output,packet,1056,offset,144,phase);
  if(b.gaps || b.trimmed)std::cerr<<"output="<<output<<" packet="<<packet<<" offset="<<offset<<" phase="<<phase<<" gaps="<<b.gaps<<" fallback="<<b.fallbacks<<'\n';
  require((!b.gaps || (b.fallbacks==1 && b.gaps==1)) && !b.trimmed,"Low-latency mode did not recover via stable fallback");
  require(b.firstAge<=a.firstAge,"Low-latency mode increased startup age at ordinary load");
  if(b.firstAge<a.firstAge)++improved;++cases;
 }
 for(size_t phase=0;phase<4800;phase+=240) {
  for(size_t offset:{0u,160u,480u,960u,1440u}) {
   const auto moderate=simulate(true,160,480,1056,offset,960,phase);moderateGaps+=moderate.gaps;
   require(moderate.fallbacks<=1 && (!moderate.gaps || moderate.fallbacks==1),"Moderate-load fallback contract failed");
   require(!moderate.trimmed,"Moderate load discarded PCM");
  }
  const auto b=simulate(true,160,480,1056,0,1920,phase);
  require(b.fallbacks<=1 && (b.gaps==0 || b.fallbacks==1),"Underrun did not permanently fall back");
  require(!b.trimmed && b.packets>300,"Stress recovery lost PCM or failed to resume");
  overloadGaps+=b.gaps;fallbacks+=b.fallbacks;
 }
 require(fallbacks>0,"Stress test did not exercise gaming fallback");
 std::cout<<"PASS low-latency queue: "<<cases<<" normal-load schedules, "<<improved<<" earlier starts; exact packet order, stable fallback; 20 ms stress gaps="<<moderateGaps<<"; "<<fallbacks<<" overload fallbacks and "<<overloadGaps<<" 40 ms stress gaps (known tradeoff)\n";
 return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
