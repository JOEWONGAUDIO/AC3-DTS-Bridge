#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>
#include "core/audio/channel_mix.h"
#include "core/streaming/latency_breakdown.h"
namespace ac3dtsbridge::windows {
struct Endpoint {
 std::wstring id, name;
 bool loopback=false, ac3=false, dts=false;
 int channels=0, rate=0;
 std::array<int,6> mapping{0,1,2,3,4,5};
 std::string problem;
};
struct Devices {std::vector<Endpoint> inputs,outputs;};
Devices enumerateDevices();
std::wstring currentUserSid();
struct SessionConfig {
 std::wstring inputId,outputId;
 std::string codec="ac3";
 bool loopback=false,monitorOnly=false,reconnect=true;
 bool ac3Gaming=false;
 std::array<int,6> mapping{0,1,2,3,4,5};
};
struct Stats {
 std::atomic<bool> cancel{false},active{false};
 // 0 stopped, 1 starting, 2 monitoring, 3 running, 4 error, 5 reconnecting.
 std::atomic<int> state{0};
 std::array<std::atomic<float>,6> peaks{};
 std::array<std::atomic<float>,6> outputPeaks{};
 MixControls mix;
 std::atomic<unsigned> outputClips{0};
 std::atomic<uint64_t> packets{0},inputDrops{0},underruns{0},trimmedFrames{0};
 std::atomic<int> queuedFrames{0};
 std::atomic<double> latencyMs{-1.};
 std::atomic<uint64_t> latencyUpdatedTick{0};
 LatencyBreakdownSnapshot latencyBreakdown;
 std::atomic<int> capturePeriodFramesAtOpen{0},capturePacketMaxFrames{0},primeSourceFrames{0};
 std::atomic<int> outputBufferFrames{0},captureBufferFrames{0},targetBursts{0};
 std::atomic<bool> ac3GamingRequested{false},ac3GamingActive{false};
 // 0 not requested/active; 1 unsupported timing; 2 underrun; 3 no warmup clock.
 std::atomic<int> ac3GamingFallback{0};
 mutable std::mutex mutex;
 std::string error;
 void setError(const std::string& value);
 std::string getError() const;
 double currentLatencyMs() const noexcept;
 LatencyBreakdown currentLatencyBreakdown() const noexcept;
};
void runSession(const SessionConfig& config,Stats& stats) noexcept;
}
