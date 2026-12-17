#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <span>
namespace ac3dtsbridge::macos {
// One IO thread owns cursor state. Storage is immutable and preallocated by control thread.
class CarrierCursor {
 std::span<const uint8_t> program_, silence_;
 std::size_t position_=0, silencePosition_=0;
 bool swapWords_;
public:
 CarrierCursor(std::span<const uint8_t> program,std::span<const uint8_t> silence,bool swapWords)
  :program_(program),silence_(silence),swapWords_(swapWords) {}
 bool fill(std::span<uint8_t> output) noexcept {
  if(output.empty() || output.size()%4 || program_.empty() || program_.size()%6144 || silence_.size()!=6144) return false;
  for(std::size_t offset=0;offset<output.size();) {
   bool main=position_<program_.size();
   auto source=main?program_:silence_;
   auto& cursor=main?position_:silencePosition_;
   auto n=std::min(output.size()-offset,source.size()-cursor);
   if(swapWords_) for(std::size_t i=0;i<n;i+=2) {
    output[offset+i]=source[cursor+i+1]; output[offset+i+1]=source[cursor+i];
   } else std::memcpy(output.data()+offset,source.data()+cursor,n);
   cursor+=n; offset+=n;
   if(!main && cursor==silence_.size()) cursor=0;
  }
  return true;
 }
 bool complete() const noexcept {return position_==program_.size();}
};
}
