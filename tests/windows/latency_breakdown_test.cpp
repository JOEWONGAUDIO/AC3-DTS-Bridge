#include "core/streaming/latency_breakdown.h"
#include <atomic>
#include <chrono>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <thread>
using namespace ac3dtsbridge;
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
bool invalid(const LatencyBreakdown& parts){return parts==invalidLatencyBreakdown();}
void close(double actual,double expected){require(std::abs(actual-expected)<1e-7,"Latency stage differs");}
int main(){try{
 const auto normal=splitPipelineLatency(10000000,10320000,10400000,10410000,10700000,10700000,48000,48000,48480);
 const LatencyBreakdown expected{32.,8.,1.,29.,10.};
 for(std::size_t i=0;i<expected.size();++i)close(normal[i],expected[i]);
 close(std::accumulate(normal.begin(),normal.end(),0.),pipelineLatencyMs(10000000,10700000,48000,48000,48480));
 require(splitPipelineLatency(10000000,10320000,10400000,10410000,10700000,10700000,192000,192000,48480)==normal,"Device frequency units changed stages");
 // The associated clock sample can be older than the render read itself.
 const auto olderClock=splitPipelineLatency(10000000,10320000,10400000,10410000,10700000,10650000,47760,48000,48480);
 for(std::size_t i=0;i<expected.size();++i)close(olderClock[i],expected[i]);
 require(invalid(splitPipelineLatency(0,10320000,10400000,10410000,10700000,10700000,48000,48000,48480)),"Missing capture time accepted");
 require(invalid(splitPipelineLatency(10000000,9999999,10400000,10410000,10700000,10700000,48000,48000,48480)),"Reversed capture accepted");
 require(invalid(splitPipelineLatency(10000000,10320000,10319999,10410000,10700000,10700000,48000,48000,48480)),"Early encoding accepted");
 require(invalid(splitPipelineLatency(10000000,10320000,10400000,10399999,10700000,10700000,48000,48000,48480)),"Early ready time accepted");
 require(invalid(splitPipelineLatency(10000000,10320000,10400000,10410000,10409999,10700000,48000,48000,48480)),"Early render time accepted");
 require(invalid(splitPipelineLatency(10000000,10320000,10400000,10410000,10700000,0,48000,48000,48480)),"Missing output clock accepted");
 require(invalid(splitPipelineLatency(10000000,10320000,10400000,10410000,10700000,10700000,48000,0,48480)),"Missing frequency accepted");
 require(invalid(splitPipelineLatency(10000000,10320000,10400000,10410000,10850000,10700000,48000,48000,48480)),"Past scheduled output accepted");
 require(invalid(splitPipelineLatency(10000000,10320000,10400000,10410000,30700000,30700000,48000,48000,48480)),"Over-two-second result accepted");
 // Real AC3 sample span is (1536-1)/48k, not an invented complete 32 ms.
 const auto sampleSpan=splitPipelineLatency(10000000,10319791,10400000,10410000,10700000,10700000,48000,48000,48480);
 close(sampleSpan[0],31.9791);close(std::accumulate(sampleSpan.begin(),sampleSpan.end(),0.),80.);
 const auto zeroLead=splitPipelineLatency(10000000,10319791,10400000,10410000,10800000,10800000,48000,48000,48000);
 close(zeroLead[4],0.);close(std::accumulate(zeroLead.begin(),zeroLead.end(),0.),80.);
 LatencyBreakdownSnapshot snapshot;require(invalid(snapshot.read()),"Initial snapshot not invalid");
 snapshot.publish(normal);require(snapshot.read()==normal,"Snapshot failed round trip");
 snapshot.publish(invalidLatencyBreakdown());require(invalid(snapshot.read()),"Snapshot failed reset");
 std::atomic<bool> start{false},done{false};std::atomic<unsigned> mixed{0};
 std::thread writer([&]{while(!start.load())std::this_thread::yield();
  for(unsigned n=0;n<50000;++n){const double base=double(n%11)*10.;snapshot.publish({base+.125,base+.25,base+.5,base+1.,base+2.});if(n%31==0)std::this_thread::yield();}
  done=true;
 });
 start=true;std::size_t reads=0,accepted=0;
 while(!done.load() || reads<10000) {
  const auto value=snapshot.read();++reads;if(invalid(value))continue;++accepted;
  const double base=value[0]-.125;
  if(value[1]!=base+.25 || value[2]!=base+.5 || value[3]!=base+1. || value[4]!=base+2.)++mixed;
 }
 writer.join();const auto final=snapshot.read();require(!invalid(final),"Final snapshot disappeared");
 require(!mixed.load(),"Concurrent snapshot mixed generations");
 std::cout<<"PASS latency breakdown: 80 ms stages and sum, frequency units, invalid clocks, zero lead, initial/reset and "<<reads<<" concurrent reads / "<<accepted<<" accepted snapshots\n";
 return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
