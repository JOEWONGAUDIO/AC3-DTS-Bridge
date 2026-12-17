#pragma once
#include "transaction.h"
#include <csignal>
#include <cstdint>
#include <span>
namespace ac3dtsbridge::macos {
struct LiveCarrierSource {
 virtual ~LiveCarrierSource()=default;
 virtual bool fill(std::span<uint8_t> bytes,bool swapWords) noexcept=0;
 virtual bool cancelled() const noexcept=0;
 virtual void pump()=0;
 virtual void started()=0;
};
// Source must outlive the transaction. A detach failure is fatal to its hosting engine.
OutputResult playLive(const std::string& uid,LiveCarrierSource& source);
OutputResult playOffline(const std::string& uid,std::span<const uint8_t> program,
 std::span<const uint8_t> silence,volatile std::sig_atomic_t& cancel);
}
