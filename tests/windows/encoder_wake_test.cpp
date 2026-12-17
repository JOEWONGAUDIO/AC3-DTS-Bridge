#include "platform/windows/encoder_wake.h"
#include "core/streaming/ring.h"
#include <array>
#include <atomic>
#include <iostream>
#include <vector>
using ac3dtsbridge::SpscRing;
using ac3dtsbridge::windows::EncoderWake;
void require(bool value,const char* text){if(!value)throw std::runtime_error(text);}
int main(){try{
 EncoderWake wake(true);
 // Notifications before wait and multiple coalesced notifications must work.
 wake.notify();wake.notify();require(wake.wait(),"Preposted notification did not signal");
 require(!wake.wait(),"Auto-reset notifications did not coalesce");
 EncoderWake crossThread(true);std::atomic<bool> entered{false},signalled{false};
 const auto crossDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
 std::thread waitingThread([&]{entered=true;while(std::chrono::steady_clock::now()<crossDeadline)if(crossThread.wait()){signalled=true;break;}});
 while(!entered.load())std::this_thread::yield();crossThread.notify();waitingThread.join();
 require(signalled.load(),"Cross-thread notification timed out");
 constexpr uint32_t quantum=1536,packets=120,total=quantum*packets;
 SpscRing<uint32_t,8192> pcm;SpscRing<uint32_t,4> bursts;
 std::atomic<bool> failed{false};std::atomic<uint32_t> encoded{0};
 const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
 auto expired=[&]{return failed.load() || std::chrono::steady_clock::now()>deadline;};
 std::thread encoder([&]{try{
  std::array<uint32_t,quantum> block{};
  for(uint32_t n=0;n<packets && !expired();) {
   if(bursts.count()>=2 || !pcm.read(block)){wake.wait();continue;}
   for(uint32_t i=0;i<quantum;++i)require(block[i]==n*quantum+i,"PCM lost or reordered");
   require(bursts.write(std::span<const uint32_t>(&n,1)),"Packet queue overflow");++n;encoded.store(n);
  }
 }catch(...){failed=true;wake.notify();}});
 std::thread producer([&]{
  std::array<uint32_t,480> block{};
  for(uint32_t pos=0;pos<total && !expired();) {
   const auto n=std::min<uint32_t>(480,total-pos);for(uint32_t i=0;i<n;++i)block[i]=pos+i;
   if(pcm.write(std::span(block).first(n))){pos+=n;wake.notify();}else std::this_thread::yield();
  }
 });
 // Start with the output full, then free space without requiring new PCM.
 while(encoded.load()<2 && !expired())std::this_thread::yield();
 std::this_thread::sleep_for(std::chrono::milliseconds(20));
 uint32_t received=0;
 while(received<packets && !expired()) {
  uint32_t n=0;
  if(bursts.read(std::span<uint32_t>(&n,1))){if(n!=received)failed=true;++received;wake.notify();}
  else std::this_thread::yield();
 }
 producer.join();encoder.join();
 require(!failed && received==packets && encoded.load()==packets && pcm.count()==0,"Wakeup stream timed out or lost work");
 // Cancellation wakes a blocked consumer; the event lives until after join.
 std::atomic<bool> waiting{false},cancel{false};
 std::thread idle([&]{waiting=true;while(!cancel.load())wake.wait();});
 while(!waiting.load())std::this_thread::yield();cancel=true;wake.notify();idle.join();
 std::cout<<"PASS AC3 event: pre-notify/coalescing, 120 exact PCM packets, output-space wake, bounded queues and cancellation\n";
 return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
