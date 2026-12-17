#include "core/streaming/buffering.h"
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <stdexcept>
using ac3dtsbridge::StreamBuffering;
struct Result {uint64_t gaps=0,trimmed=0,playedFrames=0,firstAudioAt=0;};
// Model real capture packets and exclusive whole-buffer render events for two
// minutes, with a 3 ms encoder scheduling stall every 100 ms. Time is in samples.
Result simulate(size_t quantum,size_t input,size_t output,bool legacy=false,bool ac3Prefill=true,size_t stall=144,size_t stallPhase=0) {
 const auto policy=StreamBuffering::forDevice(quantum,output,input,!legacy && ac3Prefill && quantum==1536);
 const auto target=legacy?2:policy.targetBursts;
 size_t pcm=0,ready=0,current=0;bool primed=false,played=false,currentAudio=false;
 uint64_t captureAt=input,renderAt=output,encodeAt=48,accepted=0,taken=0;
 Result result;
 for(uint64_t now=0;now<48000*120;) {
  now=std::min({captureAt,renderAt,encodeAt});
  if(now==captureAt){pcm+=input;accepted+=input;captureAt+=input;}
  if(now==encodeAt) {
   encodeAt+=48;
   if((now+stallPhase)%4800>=stall) {
    const auto trim=legacy?(pcm>quantum*3?pcm-quantum*2:0):policy.trimFrames(pcm);
    pcm-=trim;result.trimmed+=trim;
    while(pcm>=quantum && ready<target){pcm-=quantum;++ready;}
   }
  }
  if(now==renderAt) {
   renderAt+=output;
   for(size_t remaining=output;remaining;) {
    if(!current) {
     const auto pending=StreamBuffering::pendingFrames(accepted,result.trimmed,taken);
     if(!primed && (legacy?ready>=target:policy.canPrime(ready,pending)))primed=true;
     currentAudio=primed && ready;
     if(currentAudio){--ready;taken+=quantum;if(!played)result.firstAudioAt=now;played=true;}
     else {primed=false;if(played)++result.gaps;}
     current=quantum;
    }
    const auto take=std::min(current,remaining);
    if(currentAudio)result.playedFrames+=take;
    current-=take;remaining-=take;
   }
  }
 }
 return result;
}
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main() {
 try {
  const auto oldDts=simulate(512,480,1536,true),oldAc3=simulate(1536,480,1536,true);
  require(oldDts.gaps>0,"Did not reproduce old two-burst DTS starvation");
  require(oldAc3.gaps==0 && oldAc3.trimmed==0,"AC-3 control unexpectedly fails");
  std::cout<<"REPRO old DTS: gaps="<<oldDts.gaps<<" trimmed="<<oldDts.trimmed<<"; AC-3 gaps="<<oldAc3.gaps<<'\n';
  const auto oldBatched=simulate(512,2400,480,true);
  require(oldBatched.trimmed>0,"Did not reproduce DTS capture-packet trimming");
  for(size_t quantum:{512u,1536u})for(size_t input:{480u,960u,1536u,2400u,4800u})for(size_t output:{240u,480u,960u,1536u,2400u,4800u}) {
   auto result=simulate(quantum,input,output);
   if(result.gaps || result.trimmed) {
    std::cerr<<"quantum="<<quantum<<" capture="<<input<<" render="<<output<<" gaps="<<result.gaps<<" trimmed="<<result.trimmed<<'\n';
    throw std::runtime_error("Steady real-time stream lost audio");
   }
   require(result.playedFrames>48000*119,"Unexpectedly large prefill latency");
  }
  const auto maximum=StreamBuffering::forDevice(512,48000,48000);
  require(maximum.targetBursts<=StreamBuffering::burstCapacity && maximum.pcmHighFrames<StreamBuffering::pcmCapacity,"Buffers exceed fixed storage");
  const auto policy=StreamBuffering::forDevice(512,1536,480);
  require(policy.trimFrames(policy.pcmHighFrames)==0,"Premature clock drift trim");
  require(policy.trimFrames(policy.pcmHighFrames+1)==policy.pcmHighFrames+1-policy.pcmRetainFrames,"Clock drift not bounded");
  const auto ac3=StreamBuffering::forDevice(1536,2400,480,true);
  require(ac3.targetBursts==3 && ac3.primeBurstFloor==2,"AC-3 queue safety/whole-event cover changed");
  require(!ac3.canPrime(1,UINT64_MAX),"Primed without enough encoded audio for one render event");
  require(!ac3.canPrime(2,ac3.primeSourceFrames-1),"Primed without source-frame reserve");
  require(ac3.canPrime(2,ac3.primeSourceFrames),"AC-3 source prefill not enabled");
  require(ac3.canPrime(3,0),"Delayed counter publication blocks original full-burst prefill");
  require(!policy.canPrime(policy.targetBursts-1,UINT64_MAX),"DTS prefill changed");
  require(StreamBuffering::pendingFrames(10,20,0)==0 && StreamBuffering::pendingFrames(100,20,90)==0,"Racing source counters underflow");
  require(StreamBuffering::pendingFrames(100,20,30)==50,"Dropped/consumed PCM counted as buffered audio");
  const auto before=simulate(1536,480,2400,false,false),after=simulate(1536,480,2400);
  require(after.firstAudioAt<before.firstAudioAt,"No AC-3 startup latency reduction");
  std::cout<<"AC-3 modeled first audio: "<<before.firstAudioAt/48.<<" -> "<<after.firstAudioAt/48.<<" ms (10 ms capture / 50 ms render)\n";
  size_t schedules=0;uint64_t baselineGaps=0;
  for(size_t stall:{144u,480u,960u})for(size_t phase:{0u,1200u,2400u,3600u})
  for(size_t quantum:{512u,1536u})for(size_t input:{480u,960u,1536u,2400u,4800u})for(size_t output:{240u,480u,960u,1536u,2400u,4800u}) {
   const auto baseline=simulate(quantum,input,output,false,false,stall,phase);
   const auto improved=simulate(quantum,input,output,false,true,stall,phase);
   if(improved.gaps>baseline.gaps || improved.trimmed>baseline.trimmed) {
    std::cerr<<"stall="<<stall<<" phase="<<phase<<" quantum="<<quantum<<" input="<<input<<" output="<<output<<" gaps="<<improved.gaps<<" trimmed="<<improved.trimmed<<'\n';
    throw std::runtime_error("Prefill optimization caused steady stream loss");
   }
   require(improved.firstAudioAt<=baseline.firstAudioAt,"Prefill optimization increased initial latency");
   if(quantum==512)require(improved.firstAudioAt==baseline.firstAudioAt && improved.playedFrames==baseline.playedFrames && improved.gaps==baseline.gaps && improved.trimmed==baseline.trimmed,"DTS schedule changed");
   baselineGaps+=baseline.gaps;
   ++schedules;
  }
  std::cout<<"PASS: "<<schedules<<" two-minute schedules; 3/10/20 ms encoder stalls at four phases; no additional gaps/trims; DTS unchanged; baseline stress gaps="<<baselineGaps<<'\n';
  std::cout<<"PASS: 60 two-minute AC-3/DTS schedules, 5-100 ms output, 10-100 ms input, 3 ms jitter; zero steady gaps/trims; bounded drift\n";
  return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
