#include "core/streaming/latency.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#include "platform/windows/audio_backend.h"
#endif
using ac3dtsbridge::pipelineLatencyMs;
void require(bool b){if(!b)throw std::runtime_error("Latency clock contract failed");}
int main(){try{
 // 30 ms already elapsed, 20 ms pending in the output clock.
 require(std::abs(pipelineLatencyMs(10000000,10300000,48000,48000,48960)-50.)<1e-8);
 // Device units can be bytes instead of frames; use the reported frequency.
 require(std::abs(pipelineLatencyMs(10000000,10300000,192000,192000,48960)-50.)<1e-8);
 // A split IEC packet begins 128 samples into this device buffer.
 require(std::abs(pipelineLatencyMs(10000000,10300000,48000,48000,49088)-(50.+128./48))<1e-8);
 require(pipelineLatencyMs(0,10300000,48000,48000,48960)<0);
 require(pipelineLatencyMs(10000000,10300000,48000,0,48960)<0);
 require(pipelineLatencyMs(11000000,10300000,48000,48000,48960)<0);
 require(pipelineLatencyMs(10000000,10300000,48000,48000,0)<0);
 require(pipelineLatencyMs(10000000,50000000,48000,48000,48960)<0);
#ifdef _WIN32
 ac3dtsbridge::windows::Stats stats;
 require(stats.currentLatencyMs()<0);
 stats.state.store(3);stats.latencyMs.store(42.);stats.latencyUpdatedTick.store(GetTickCount64());
 require(stats.currentLatencyMs()==42.);
 stats.latencyBreakdown.publish({1.,2.,3.,4.,32.});
 require(stats.currentLatencyBreakdown()[0]==1.);
 stats.latencyBreakdown.publish({1.,2.,3.,4.,33.});
 require(stats.currentLatencyBreakdown()[0]<0); // Mixed/headline-mismatched snapshot is unavailable.
 stats.latencyBreakdown.publish({1.,2.,3.,4.,32.});
 stats.state.store(0);require(stats.currentLatencyMs()<0);
 require(stats.currentLatencyBreakdown()[0]<0);
 stats.state.store(3);stats.latencyUpdatedTick.store(GetTickCount64()-2000);require(stats.currentLatencyMs()<0);
 require(stats.currentLatencyBreakdown()[0]<0);
 stats.latencyUpdatedTick.store(0);require(stats.currentLatencyMs()<0);
#endif
 std::cout<<"PASS correlated QPC, variable device units, partial-buffer offsets and invalid clocks\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
