#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <stdexcept>
namespace ac3dtsbridge {
struct StreamBuffering {
 static constexpr std::size_t burstCapacity=256,pcmCapacity=262144;
 std::size_t targetBursts,pcmRetainFrames,pcmHighFrames;
 std::size_t primeBurstFloor,primeSourceFrames;
 bool strictPrime=false;
 static bool supportsAc3Gaming(std::size_t codecFrames,std::size_t outputFrames,std::size_t captureFrames,std::size_t capturePeriod) noexcept {
  return (codecFrames==1536 || codecFrames==512) && outputFrames>0 && outputFrames<=480 && captureFrames>0 && captureFrames<=1536 && capturePeriod>0 && capturePeriod<=480 && capturePeriod<=captureFrames;
 }
 static StreamBuffering forDevice(std::size_t codecFrames,std::size_t outputFrames,std::size_t captureFrames,bool ac3Prefill=false,std::size_t ac3GamePeriod=0,bool lowLatency=false) {
  if(!codecFrames || !outputFrames || outputFrames>48000 || !captureFrames || captureFrames>48000)
   throw std::invalid_argument("Unsupported audio buffer dimensions");
  // An exclusive event consumes a whole device buffer at once, regardless of
  // codec frame size. Also cover an input callback or 20 ms of scheduling jitter.
  const auto reserve=std::max<std::size_t>(960,captureFrames);
  auto bursts=std::max<std::size_t>(2,(outputFrames+reserve+codecFrames-1)/codecFrames);
  // Opt-in low-latency steady state: keep only the bursts needed to cover the
  // next render event (at least one), instead of pre-encoding jitter headroom.
  // Underruns fall back to the stable depth at runtime.
  if(lowLatency && supportsAc3Gaming(codecFrames,outputFrames,captureFrames,ac3GamePeriod))
   bursts=std::max<std::size_t>(1,(outputFrames+codecFrames-1)/codecFrames);
  if(bursts>burstCapacity)throw std::invalid_argument("Output buffer exceeds carrier queue");
  // Do not mistake a normal capture packet for clock drift. Time-based limits
  // avoid giving DTS only one third of AC-3's PCM headroom.
  const auto retain=std::max({codecFrames*2,captureFrames*2,outputFrames+captureFrames,std::size_t(2400)});
  const auto floor=ac3Prefill?(outputFrames+codecFrames-1)/codecFrames:bursts;
  // AC-3 can start without waiting for every queued PCM sample to become an
  // encoded burst. Already encoded bursts must cover the entire render event.
  // Keep the jitter reserve, a capture packet and one encoder poll (1 ms).
  // Never require more source audio than the existing full-burst prefill.
  auto prime=ac3Prefill?std::min(bursts*codecFrames,floor*codecFrames+reserve+captureFrames+48):bursts*codecFrames;
  // Opt-in low-latency profile: reduce startup/recovery source prefill (and,
  // with lowLatency, the steady-state burst queue depth). PCM retention is
  // unchanged. The render path falls back to the stable profile after the
  // first underrun in this session.
  bool strict=false;
  if(ac3Prefill && supportsAc3Gaming(codecFrames,outputFrames,captureFrames,ac3GamePeriod)) {
   const auto gamingPrime=floor*codecFrames+ac3GamePeriod+outputFrames+144+48;
   if(lowLatency) {prime=gamingPrime;strict=true;}
   else prime=std::min(prime,gamingPrime);
  }
  return {bursts,retain,retain+std::max({std::size_t(2400),captureFrames,outputFrames}),floor,prime,strict};
 }
 bool canPrime(std::size_t readyBursts,std::uint64_t pendingSourceFrames)const noexcept {
  return readyBursts>=targetBursts || (readyBursts>=primeBurstFloor && pendingSourceFrames>=primeSourceFrames);
 }
 bool canPrimeGaming(std::size_t readyBursts,std::uint64_t pendingSourceFrames,double oldestPacketAgeMs)const noexcept {
  // A timestamp guard can establish elapsed reserve even when the next capture
  // packet has not yet published another whole batch of source-frame counts.
  // With the reduced steady-state queue, always wait for that lead time so the
  // encoder starts with capture headroom instead of underrunning immediately.
  if(strictPrime)
   return readyBursts>=primeBurstFloor && std::isfinite(oldestPacketAgeMs) && oldestPacketAgeMs>=double(primeSourceFrames)/48.;
  return canPrime(readyBursts,pendingSourceFrames) || (readyBursts>=primeBurstFloor &&
   std::isfinite(oldestPacketAgeMs) && oldestPacketAgeMs>=double(primeSourceFrames)/48.);
 }
 static std::uint64_t pendingFrames(std::uint64_t accepted,std::uint64_t trimmed,std::uint64_t taken)noexcept {
  if(accepted<trimmed)return 0;
  const auto remaining=accepted-trimmed;
  return remaining>taken?remaining-taken:0;
 }
 std::size_t trimFrames(std::size_t queued)const noexcept {
  return queued>pcmHighFrames?queued-pcmRetainFrames:0;
 }
};
}
