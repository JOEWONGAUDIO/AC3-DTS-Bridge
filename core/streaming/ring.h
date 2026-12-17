#pragma once
#include <array>
#include <cstdint>
#include <atomic>
#include <span>
#include <algorithm>
#include <type_traits>
namespace ac3dtsbridge {
template<class T,std::size_t Capacity> class SpscRing {
 static_assert(Capacity && !(Capacity&(Capacity-1)));
 static_assert(std::is_trivially_copyable_v<T>);
 static_assert(std::atomic<uint64_t>::is_always_lock_free);
 std::array<T,Capacity> data_{};
 alignas(64) std::atomic<uint64_t> head_{0};
 alignas(64) std::atomic<uint64_t> tail_{0};
public:
 // Call from the producer or consumer only; this is not a coherent third-party snapshot.
 std::size_t count() const noexcept {return head_.load(std::memory_order_acquire)-tail_.load(std::memory_order_acquire);}
 bool write(std::span<const T> src) noexcept {
  auto h=head_.load(std::memory_order_relaxed), t=tail_.load(std::memory_order_acquire);
  if(src.size()>Capacity-(h-t)) return false;
  for(std::size_t i=0;i<src.size();++i) data_[(h+i)&(Capacity-1)]=src[i];
  head_.store(h+src.size(),std::memory_order_release); return true;
 }
 bool read(std::span<T> dst) noexcept {
  auto t=tail_.load(std::memory_order_relaxed), h=head_.load(std::memory_order_acquire);
  if(dst.size()>h-t) return false;
  for(std::size_t i=0;i<dst.size();++i) dst[i]=data_[(t+i)&(Capacity-1)];
  tail_.store(t+dst.size(),std::memory_order_release); return true;
 }
 // Consumer only. The producer cannot reuse this slot until tail advances.
 bool peek(T& value) const noexcept {
  const auto t=tail_.load(std::memory_order_relaxed),h=head_.load(std::memory_order_acquire);
  if(t==h)return false;
  value=data_[t&(Capacity-1)];return true;
 }
 void discard(std::size_t n) noexcept {
  auto t=tail_.load(std::memory_order_relaxed),h=head_.load(std::memory_order_acquire);
  tail_.store(t+std::min<std::size_t>(n,h-t),std::memory_order_release);
 }
};
}
