#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
namespace ac3dtsbridge {
// Preserve IEC burst boundaries even when a device's aligned buffer is smaller
// than a codec frame. Source storage must remain alive until the next boundary.
class BurstCursor {
 std::size_t bytes_,offset_=0;
public:
 explicit BurstCursor(std::size_t bytes):bytes_(bytes){if(!bytes)throw std::invalid_argument("Empty carrier burst");}
 bool atBoundary()const noexcept{return offset_==0;}
 std::size_t copy(std::span<uint8_t> destination,std::span<const uint8_t> burst) {
  if(burst.size()<bytes_)throw std::invalid_argument("Carrier storage too small");
  const auto count=std::min(destination.size(),bytes_-offset_);
  std::memcpy(destination.data(),burst.data()+offset_,count);offset_=(offset_+count)%bytes_;return count;
 }
};
}
