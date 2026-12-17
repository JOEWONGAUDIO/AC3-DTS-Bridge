#pragma once
#include "latency.h"
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
namespace ac3dtsbridge {
// Milliseconds: collection span, post-collection wait, encode/mux, ready queue,
// and render-to-output. This is metadata only; no audio clock or PCM is changed.
using LatencyBreakdown=std::array<double,5>;
inline constexpr LatencyBreakdown invalidLatencyBreakdown() noexcept {
 return {-1.,-1.,-1.,-1.,-1.};
}
inline LatencyBreakdown splitPipelineLatency(uint64_t captureFirst,uint64_t captureLast,
 uint64_t encodeBegin,uint64_t encodedReady,uint64_t renderNow,uint64_t clockQpc,
 uint64_t clockPosition,uint64_t clockFrequency,uint64_t outputFrame) noexcept {
 if(!captureFirst || !captureLast || !encodeBegin || !encodedReady || !renderNow ||
    captureFirst>captureLast || captureLast>encodeBegin || encodeBegin>encodedReady || encodedReady>renderNow)
  return invalidLatencyBreakdown();
 const double headline=pipelineLatencyMs(captureFirst,clockQpc,clockPosition,clockFrequency,outputFrame);
 if(!std::isfinite(headline) || headline<0.)return invalidLatencyBreakdown();
 LatencyBreakdown result{double(captureLast-captureFirst)/10000.,double(encodeBegin-captureLast)/10000.,
  double(encodedReady-encodeBegin)/10000.,double(renderNow-encodedReady)/10000.,0.};
 const double elapsed=result[0]+result[1]+result[2]+result[3];
 // Use the exact existing headline calculation, rather than introducing a
 // different output-time formula or changing the displayed measurement scope.
 result[4]=headline-elapsed;
 // A sub-QPC-tick roundoff at an exact zero lead is not a negative time stage.
 constexpr double roundoffMs=1e-8;
 if(result[4]<-roundoffMs)return invalidLatencyBreakdown();
 if(result[4]<0.)result[4]=0.;
 for(double stage:result)if(!std::isfinite(stage) || stage<0. || stage>2000.)return invalidLatencyBreakdown();
 return result;
}

// One render-thread writer; readers never block that writer. Atomic payloads
// avoid data races, and a single SC order makes the version check coherent.
class LatencyBreakdownSnapshot {
 static_assert(std::atomic<uint64_t>::is_always_lock_free);
 static_assert(std::atomic<double>::is_always_lock_free);
 std::atomic<uint64_t> sequence_{0};
 std::array<std::atomic<double>,5> values_{};
public:
 LatencyBreakdownSnapshot() noexcept {for(auto& value:values_)value.store(-1.,std::memory_order_relaxed);}
 LatencyBreakdownSnapshot(const LatencyBreakdownSnapshot&)=delete;
 LatencyBreakdownSnapshot& operator=(const LatencyBreakdownSnapshot&)=delete;
 void publish(const LatencyBreakdown& values) noexcept {
  sequence_.fetch_add(1,std::memory_order_seq_cst);
  for(std::size_t i=0;i<values.size();++i)values_[i].store(values[i],std::memory_order_seq_cst);
  sequence_.fetch_add(1,std::memory_order_seq_cst);
 }
 LatencyBreakdown read() const noexcept {
  for(unsigned attempt=0;attempt<4;++attempt) {
   const auto before=sequence_.load(std::memory_order_seq_cst);
   if(before&1)continue;
   LatencyBreakdown result{};
   for(std::size_t i=0;i<result.size();++i)result[i]=values_[i].load(std::memory_order_seq_cst);
   const auto after=sequence_.load(std::memory_order_seq_cst);
   if(before==after)return result;
  }
  return invalidLatencyBreakdown();
 }
};
}
