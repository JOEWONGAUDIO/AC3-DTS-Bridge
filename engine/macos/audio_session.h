#pragma once
#include "core/streaming/ring.h"
#include <array>
#include <atomic>
#include <string>
#include <mutex>
namespace ac3dtsbridge {
struct LiveStats {
 std::atomic<bool> cancel{false},active{false};
 std::atomic<int> state{0}; // stopped, starting, monitoring, running, error, recovering
 std::array<std::atomic<float>,6> peaks{};
 std::atomic<uint64_t> inputDrops{0},underruns{0},trimmedFrames{0},packets{0};
 std::atomic<int> queuedFrames{0};
 std::mutex errorMutex; std::string error;
 void setError(const std::string& text) {std::lock_guard lock(errorMutex); error=text;}
 std::string getError() {std::lock_guard lock(errorMutex); return error;}
};
struct SessionConfig {
 std::string inputUid,outputUid,codec="ac3";
 std::array<int,6> mapping{0,1,2,3,4,5}; bool monitorOnly=false,reconnect=true;
};
void runSession(const SessionConfig& config,LiveStats& stats);
}
