#pragma once
#include <cmath>
#include <cstdint>
namespace ac3dtsbridge {
// WASAPI capture and audio-clock timestamps share QPC in 100 ns units.
// Measures the first PCM sample to its IEC packet's scheduled output boundary.
// Decoder/receiver/speaker delays are deliberately outside this observation.
inline double pipelineLatencyMs(uint64_t captureQpc,uint64_t clockQpc,uint64_t clockPosition,
 uint64_t clockFrequency,uint64_t outputFrame) noexcept {
 if(!captureQpc || !clockQpc || !clockFrequency)return -1.;
 const double offset=double(outputFrame)/48000.-double(clockPosition)/double(clockFrequency);
 if(!std::isfinite(offset) || offset<-.002 || offset>2.)return -1.;
 const double result=(double(clockQpc)-double(captureQpc))/10000.+offset*1000.;
 return std::isfinite(result) && result>=0. && result<=2000. ? result : -1.;
}
}
