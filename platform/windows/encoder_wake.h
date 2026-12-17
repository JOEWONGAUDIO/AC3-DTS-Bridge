#pragma once
#include <windows.h>
#include <chrono>
#include <stdexcept>
#include <thread>
namespace ac3dtsbridge::windows {
// Single-consumer notification. Queue predicates remain authoritative;
// auto-reset notifications may coalesce, but are never reset by the consumer.
class EncoderWake {
 HANDLE event_=nullptr;
public:
 explicit EncoderWake(bool enabled) {
  if(enabled) {event_=CreateEventW(nullptr,FALSE,FALSE,nullptr);if(!event_)throw std::runtime_error("Create AC3 encoder event failed");}
 }
 ~EncoderWake(){if(event_)CloseHandle(event_);}
 EncoderWake(const EncoderWake&)=delete;
 EncoderWake& operator=(const EncoderWake&)=delete;
 void notify() noexcept {if(event_)SetEvent(event_);}
 bool wait() const {
  if(!event_) {std::this_thread::sleep_for(std::chrono::milliseconds(1));return false;}
  const auto result=WaitForSingleObject(event_,10);
  if(result!=WAIT_OBJECT_0 && result!=WAIT_TIMEOUT)throw std::runtime_error("AC3 encoder event wait failed");
  return result==WAIT_OBJECT_0;
 }
};
}
