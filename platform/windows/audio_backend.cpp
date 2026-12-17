#include "audio_backend.h"
#include "audio_format.h"
#include "encoder_wake.h"
#include "core/encoder/live_encoder.h"
#include "core/streaming/ring.h"
#include "core/streaming/burst_cursor.h"
#include "core/streaming/buffering.h"
#include "core/streaming/latency.h"
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <mmreg.h>
#include <avrt.h>
#include <ks.h>
#include <ksmedia.h>
#include <functiondiscoverykeys_devpkey.h>
#include <propvarutil.h>
#include <sddl.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <cstdio>
#include <memory>
#include <span>
#include <stdexcept>
#include <thread>
#include <vector>
using Microsoft::WRL::ComPtr;
namespace ac3dtsbridge::windows {
namespace {
void check(HRESULT hr,const char* operation) {
 if(FAILED(hr)) {char code[24];std::snprintf(code,sizeof(code)," (0x%08lX)",static_cast<unsigned long>(hr));throw std::runtime_error(std::string(operation)+code);}
}
struct Apartment {
 HRESULT result=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
 Apartment(){check(result,"COM initialization");}
 ~Apartment(){if(SUCCEEDED(result)) CoUninitialize();}
};
struct Event {
 HANDLE handle=CreateEventW(nullptr,FALSE,FALSE,nullptr);
 Event(){if(!handle) throw std::runtime_error("Cannot create WASAPI event");}
 ~Event(){CloseHandle(handle);}
};
struct Priority {
 DWORD index=0;HANDLE handle=AvSetMmThreadCharacteristicsW(L"Pro Audio",&index);
 ~Priority(){if(handle) AvRevertMmThreadCharacteristics(handle);}
};
struct TaskMem {WAVEFORMATEX* pointer=nullptr;~TaskMem(){CoTaskMemFree(pointer);}};
struct ClientStop {
 IAudioClient* client;bool started=false;
 ~ClientStop(){if(started) client->Stop();}
};
ComPtr<IMMDeviceEnumerator> enumerator() {
 ComPtr<IMMDeviceEnumerator> result;check(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(result.GetAddressOf())),"MMDevice enumeration");return result;
}
ComPtr<IAudioClient> activate(IMMDevice* device) {
 ComPtr<IAudioClient> result;check(device->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(result.GetAddressOf())),"Activate WASAPI");return result;
}
WAVEFORMATEXTENSIBLE_IEC61937 carrier(const std::string& codec) {
 WAVEFORMATEXTENSIBLE_IEC61937 result{};
 auto& f=result.FormatExt.Format;
 f.wFormatTag=WAVE_FORMAT_EXTENSIBLE;f.nChannels=2;f.nSamplesPerSec=48000;
 f.wBitsPerSample=16;f.nBlockAlign=4;f.nAvgBytesPerSec=192000;
 f.cbSize=static_cast<WORD>(sizeof(result)-sizeof(WAVEFORMATEX));
 result.FormatExt.Samples.wValidBitsPerSample=16;result.FormatExt.dwChannelMask=SPEAKER_FRONT_LEFT|SPEAKER_FRONT_RIGHT;
 result.FormatExt.SubFormat=codec=="ac3"?KSDATAFORMAT_SUBTYPE_IEC61937_DOLBY_DIGITAL:KSDATAFORMAT_SUBTYPE_IEC61937_DTS;
 result.dwEncodedSamplesPerSec=48000;result.dwEncodedChannelCount=6;
 result.dwAverageBytesPerSec=static_cast<DWORD>(codecSpec(codec).bitrate/8);return result;
}
// Legacy S/PDIF drivers may only accept the original 18-byte WAVEFORMATEX.
WAVEFORMATEX legacyCarrier(const std::string& codec) {
 WAVEFORMATEX f{};f.wFormatTag=codec=="ac3"?WAVE_FORMAT_DOLBY_AC3_SPDIF:WAVE_FORMAT_DTS;
 f.nChannels=2;f.nSamplesPerSec=48000;f.nAvgBytesPerSec=192000;f.nBlockAlign=4;f.wBitsPerSample=16;return f;
}
bool supported(IAudioClient* client,const std::string& codec) {
 auto f=carrier(codec);if(client->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE,&f.FormatExt.Format,nullptr)==S_OK) return true;
 auto legacy=legacyCarrier(codec);return client->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE,&legacy,nullptr)==S_OK;
}
struct PcmFormat {
 int channels,rate,bits,validBits,bytesPerFrame;bool floating;uint32_t mask;
};
PcmFormat parsePcm(const WAVEFORMATEX& format) {
 PcmFormat f{format.nChannels,int(format.nSamplesPerSec),format.wBitsPerSample,format.wBitsPerSample,format.nBlockAlign,false,0};
 WORD tag=format.wFormatTag;
 if(tag==WAVE_FORMAT_EXTENSIBLE && format.cbSize>=22) {
  auto& ext=reinterpret_cast<const WAVEFORMATEXTENSIBLE&>(format);f.mask=ext.dwChannelMask;f.validBits=ext.Samples.wValidBitsPerSample;
  if(IsEqualGUID(ext.SubFormat,KSDATAFORMAT_SUBTYPE_IEEE_FLOAT)) tag=WAVE_FORMAT_IEEE_FLOAT;
  else if(IsEqualGUID(ext.SubFormat,KSDATAFORMAT_SUBTYPE_PCM)) tag=WAVE_FORMAT_PCM;
 }
 f.floating=tag==WAVE_FORMAT_IEEE_FLOAT;
 if(f.validBits==0)f.validBits=f.bits;
 if(f.validBits<1 || f.validBits>f.bits || f.channels<1 || f.channels>32 || f.rate!=48000 || f.bytesPerFrame!=f.channels*f.bits/8 ||
    !((f.floating && f.bits==32) || (tag==WAVE_FORMAT_PCM && (f.bits==16 || f.bits==24 || f.bits==32))))
  throw std::runtime_error("Input must expose 48 kHz Float32 or PCM16/24/32 (1-32 channels)");
 return f;
}
Endpoint describe(IMMDevice* device,bool loopback,bool output) {
 Endpoint e;e.loopback=loopback;
 LPWSTR id=nullptr;check(device->GetId(&id),"Read endpoint identity");e.id=id;CoTaskMemFree(id);
 ComPtr<IPropertyStore> store;
 if(SUCCEEDED(device->OpenPropertyStore(STGM_READ,store.GetAddressOf()))) {
  PROPVARIANT name;PropVariantInit(&name);
  if(SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName,&name)) && name.vt==VT_LPWSTR) e.name=name.pwszVal;
  PropVariantClear(&name);
 }
 if(e.name.empty()) e.name=e.id;
 if(loopback) e.name+=L" · Loopback";
 try {
  auto client=activate(device);TaskMem mix;check(client->GetMixFormat(&mix.pointer),"Read mix format");
  e.channels=mix.pointer->nChannels;e.rate=static_cast<int>(mix.pointer->nSamplesPerSec);
  if(output) {e.ac3=supported(client.Get(),"ac3");e.dts=supported(client.Get(),"dts");if(!e.ac3 && !e.dts)e.problem="No AC-3/DTS exclusive compressed format";}
  else {auto f=parsePcm(*mix.pointer);e.mapping=speakerMapping(f.mask,f.channels);}
 } catch(const std::exception& ex) {e.problem=ex.what();}
 return e;
}
struct Frame {std::array<float,6> samples{};uint64_t captureQpc=0;};
struct Burst {
 std::array<uint8_t,6144> bytes{};
 uint64_t captureQpc=0,captureEndQpc=0,encodeBeginQpc=0,encodedReadyQpc=0;
};
struct Pipeline {
 SpscRing<Frame,StreamBuffering::pcmCapacity> pcm;
 SpscRing<Burst,StreamBuffering::burstCapacity> bursts;
 const size_t captureFrames;
 StreamBuffering buffering{};
 std::atomic<size_t> targetBursts{0};
 // Monotonic source-frame accounting spans PCM, encoder work and ready bursts.
 // Render does not inspect another thread's PCM ring cursor to decide prefill.
 std::atomic<uint64_t> acceptedPcmFrames{0},trimmedPcmFrames{0};
 std::atomic<bool> stop{false},outputReady{false};
 std::atomic<uint64_t> playedCarrierFrames{0};
 Stats& stats;
 EncoderWake encoderWake;
 const bool ac3;
 LARGE_INTEGER qpcFrequency{};
 Pipeline(Stats& s,size_t inputFrames,bool useAc3):captureFrames(inputFrames),stats(s),encoderWake(true),ac3(useAc3){QueryPerformanceFrequency(&qpcFrequency);}
 uint64_t time100ns()const noexcept {
  LARGE_INTEGER now{};
  if(qpcFrequency.QuadPart<=0 || !QueryPerformanceCounter(&now) || now.QuadPart<=0)return 0;
  return static_cast<uint64_t>(double(now.QuadPart)*10000000.0/double(qpcFrequency.QuadPart));
 }
 bool cancelled() const{return stop.load() || stats.cancel.load();}
 void fail(const std::string& message){stats.setError(message);stop.store(true);encoderWake.notify();}
};
void updatePeak(std::atomic<float>& target,float value) {
 auto old=target.load(std::memory_order_relaxed);
 while(old<value && !target.compare_exchange_weak(old,value,std::memory_order_relaxed)){}
}
Burst silenceBurst(const SessionConfig& config) {
 auto encoder=makeEncoder(config.codec);const auto& spec=codecSpec(config.codec);
 if(!encoder->open({48000,6,spec.bitrate})) throw std::runtime_error("Silence encoder initialization failed");
 std::vector<float> samples(static_cast<size_t>(encoder->capabilities().framesPerPacket)*6,0.f);
 std::array<uint8_t,8192> packet{};EncodedPacket encoded{packet};Burst silence;IecMux mux(spec);
 for(int attempt=0;attempt<2 && !encoded.size;++attempt)
  if(!encoder->encode({samples,samples.size()/6},encoded))throw std::runtime_error("Silence encoder failed");
 if(!encoded.size || mux.wrap(std::span(packet).first(encoded.size),silence.bytes)!=spec.burstBytes)
  throw std::runtime_error("Silence IEC burst generation failed");
 return silence;
}
void encodeLoop(const SessionConfig& config,Pipeline& p) noexcept {
 try {
  Priority priority;
  const auto& spec=codecSpec(config.codec);auto encoder=makeEncoder(config.codec);
  if(!encoder->open({48000,6,spec.bitrate})) throw std::runtime_error("Selected encoder initialization failed");
  const int frames=encoder->capabilities().framesPerPacket;
  if(frames<=0 || frames>1536) throw std::runtime_error("Unexpected encoder frame size");
  std::vector<Frame> input(frames);std::vector<float> samples(static_cast<size_t>(frames)*6);
  std::array<uint8_t,8192> packet{};EncodedPacket encoded{packet};IecMux mux(spec);Burst burst;
  while(!p.targetBursts.load(std::memory_order_acquire) && !p.cancelled())p.encoderWake.wait();
  if(p.cancelled())return;
  const auto buffering=p.buffering;
  while(!p.cancelled()) {
   // Consumer alone discards old PCM; queue stays bounded when clocks drift.
   auto count=p.pcm.count();p.stats.queuedFrames.store(static_cast<int>(count));
   if(auto trim=buffering.trimFrames(count)) {
    p.trimmedPcmFrames.fetch_add(trim,std::memory_order_release);
    p.pcm.discard(trim);p.stats.trimmedFrames.fetch_add(trim);
   }
   if(p.bursts.count()>=p.targetBursts.load(std::memory_order_acquire) || !p.pcm.read(input)) {p.encoderWake.wait();continue;}
   const auto encodeBegin=p.time100ns();
   for(int i=0;i<frames;++i)std::copy(input[i].samples.begin(),input[i].samples.end(),samples.begin()+static_cast<size_t>(i)*6);
   if(!encoder->encode({samples,static_cast<size_t>(frames)},encoded))throw std::runtime_error("Encode failed");
   if(!encoded.size)continue;
   burst.captureQpc=input.front().captureQpc;
   // Discontinuous or untrusted PCM cannot produce a trustworthy latency value.
   for(int i=0;burst.captureQpc && i<frames;++i) {
    const auto expected=burst.captureQpc+(uint64_t(i)*10000000ULL)/48000;
    const auto actual=input[i].captureQpc;
    if(!actual || (actual>expected?actual-expected:expected-actual)>10000)burst.captureQpc=0;
   }
   if(mux.wrap(std::span(packet).first(encoded.size),burst.bytes)!=spec.burstBytes)throw std::runtime_error("Unexpected IEC burst length");
   burst.captureEndQpc=burst.captureQpc?input.back().captureQpc:0;
   burst.encodeBeginQpc=encodeBegin;burst.encodedReadyQpc=p.time100ns();
   if(!p.bursts.write(std::span<const Burst>(&burst,1)))throw std::runtime_error("Carrier queue overflow");
   p.stats.packets.fetch_add(1);
  }
 } catch(const std::exception& ex){p.fail(ex.what());}
}
void renderLoop(const SessionConfig& config,Pipeline& p) noexcept {
 try {
  Apartment apartment;auto devices=enumerator();ComPtr<IMMDevice> device;
  check(devices->GetDevice(config.outputId.c_str(),device.GetAddressOf()),"Find exact output endpoint");
  auto client=activate(device.Get());auto extended=carrier(config.codec);auto legacy=legacyCarrier(config.codec);
  WAVEFORMATEX* format=&extended.FormatExt.Format;
  if(client->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE,format,nullptr)!=S_OK) {
   format=&legacy;
   if(client->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE,format,nullptr)!=S_OK)throw std::runtime_error("Output driver rejects selected compressed format; PCM fallback is disabled");
  }
  REFERENCE_TIME normal=0,minimum=0;check(client->GetDevicePeriod(&normal,&minimum),"Get output device period");
  const auto burstBytes=codecSpec(config.codec).burstBytes;
  REFERENCE_TIME period=minimum>0?minimum:(normal>0?normal:100000);
  DWORD flags=AUDCLNT_STREAMFLAGS_EVENTCALLBACK;
  auto hr=client->Initialize(AUDCLNT_SHAREMODE_EXCLUSIVE,flags,period,period,format,nullptr);
  if(hr==AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED) {
   UINT32 aligned=0;check(client->GetBufferSize(&aligned),"Get aligned output buffer");
   period=(10000000LL*aligned+24000)/48000;client.Reset();client=activate(device.Get());
   hr=client->Initialize(AUDCLNT_SHAREMODE_EXCLUSIVE,flags,period,period,format,nullptr);
  }
  check(hr,"Initialize exclusive compressed output");
  Event event;ClientStop stopper{client.Get()};check(client->SetEventHandle(event.handle),"Set output event");
  UINT32 frames=0;check(client->GetBufferSize(&frames),"Get output buffer size");
  if(!frames || frames>48000)throw std::runtime_error("Invalid output buffer size");
  ComPtr<IAudioRenderClient> render;check(client->GetService(IID_PPV_ARGS(render.GetAddressOf())),"Get render service");
  ComPtr<IAudioClock> clock;UINT64 clockFrequency=0;
  // Telemetry failure must never stop audio or alter the buffering policy.
  if(SUCCEEDED(client->GetService(IID_PPV_ARGS(clock.GetAddressOf()))))
   if(FAILED(clock->GetFrequency(&clockFrequency)))clockFrequency=0;
  const size_t codecFrames=static_cast<size_t>(burstBytes)/4;
  const auto stableBuffering=StreamBuffering::forDevice(codecFrames,frames,p.captureFrames,config.codec=="ac3");
  const bool gaming=config.ac3Gaming && !config.loopback && clockFrequency &&
   StreamBuffering::supportsAc3Gaming(codecFrames,frames,p.captureFrames,p.stats.capturePeriodFramesAtOpen.load());
  p.buffering=gaming?StreamBuffering::forDevice(codecFrames,frames,p.captureFrames,true,p.stats.capturePeriodFramesAtOpen.load(),true):stableBuffering;
  p.stats.ac3GamingActive.store(gaming);p.stats.ac3GamingFallback.store(config.ac3Gaming && !gaming?1:0);
  p.stats.outputBufferFrames.store(frames);p.stats.targetBursts.store(static_cast<int>(p.buffering.targetBursts));
  p.stats.primeSourceFrames.store(static_cast<int>(p.buffering.primeSourceFrames));
  p.targetBursts.store(p.buffering.targetBursts,std::memory_order_release);p.encoderWake.notify();
  Burst silence=silenceBurst(config),current=silence;BurstCursor cursor(static_cast<size_t>(burstBytes));bool primed=false,played=false;
  uint64_t takenPcmFrames=0,submittedOutputFrames=0;
  auto fill=[&](uint8_t* destination,size_t bytes) {
   const size_t totalBytes=bytes;UINT64 position=0,qpc=0;
   const bool clockValid=stopper.started && clock && clockFrequency && clock->GetPosition(&position,&qpc)==S_OK;
   if(clockValid)p.playedCarrierFrames.store(static_cast<uint64_t>(double(position)*48000.0/double(clockFrequency)),std::memory_order_release);
   while(bytes) {
    if(cursor.atBoundary()) {
     if(!primed) {
      const auto ready=p.bursts.count();
      // Load accepted before trimmed: a racing discard/publication can delay
      // fractional prefill, but cannot turn a subtraction into a huge count.
      const auto accepted=p.acceptedPcmFrames.load(std::memory_order_acquire);
      const auto trimmed=p.trimmedPcmFrames.load(std::memory_order_acquire);
      const auto& prefill=p.stats.ac3GamingActive.load()?p.buffering:stableBuffering;
      const auto pendingFrames=StreamBuffering::pendingFrames(accepted,trimmed,takenPcmFrames);
      double oldestAge=-1.;Burst head;
      if(p.stats.ac3GamingActive.load() && clockValid && ready>=prefill.primeBurstFloor && p.bursts.peek(head))
       oldestAge=pipelineLatencyMs(head.captureQpc,qpc,position,clockFrequency,submittedOutputFrames+(totalBytes-bytes)/4);
      if(p.stats.ac3GamingActive.load()?prefill.canPrimeGaming(ready,pendingFrames,oldestAge):prefill.canPrime(ready,pendingFrames))primed=true;
     }
     if(primed && p.bursts.read(std::span<Burst>(&current,1))) {
      const auto renderNow=p.time100ns();
      p.encoderWake.notify();
      played=true;takenPcmFrames+=static_cast<size_t>(burstBytes)/4;
      const double latency=clockValid?pipelineLatencyMs(current.captureQpc,qpc,position,clockFrequency,submittedOutputFrames+(totalBytes-bytes)/4):-1.;
      p.stats.latencyBreakdown.publish(splitPipelineLatency(current.captureQpc,current.captureEndQpc,
       current.encodeBeginQpc,current.encodedReadyQpc,renderNow,qpc,position,clockValid?clockFrequency:0,
       submittedOutputFrames+(totalBytes-bytes)/4));
      p.stats.latencyMs.store(latency,std::memory_order_relaxed);
      p.stats.latencyUpdatedTick.store(GetTickCount64(),std::memory_order_release);
     }
     else {
      current=silence;primed=false;p.stats.latencyMs.store(-1.);
      if(played) {
       p.stats.underruns.fetch_add(1);
       if(p.stats.ac3GamingActive.exchange(false)) {
        p.stats.ac3GamingFallback.store(2);
        p.targetBursts.store(stableBuffering.targetBursts,std::memory_order_release);
        p.stats.targetBursts.store(static_cast<int>(stableBuffering.targetBursts));
        p.stats.primeSourceFrames.store(static_cast<int>(stableBuffering.primeSourceFrames));
        p.encoderWake.notify();
       }
      }
     }
    }
    auto count=cursor.copy(std::span<uint8_t>(destination,bytes),current.bytes);
    destination+=count;bytes-=count;
   }
  };
  BYTE* data=nullptr;check(render->GetBuffer(frames,&data),"Prime output buffer");fill(data,static_cast<size_t>(frames)*4);check(render->ReleaseBuffer(frames,0),"Release priming buffer");
  submittedOutputFrames+=frames;
  if(p.cancelled())return;
  Priority priority;check(client->Start(),"Start exclusive output");stopper.started=true;
  auto last=std::chrono::steady_clock::now();
  while(!p.cancelled()) {
   auto wait=WaitForSingleObject(event.handle,50);
   if(wait==WAIT_TIMEOUT) {if(std::chrono::steady_clock::now()-last>std::chrono::seconds(2))throw std::runtime_error("Output callback timeout");continue;}
   if(wait!=WAIT_OBJECT_0)throw std::runtime_error("Output event failed");
   check(render->GetBuffer(frames,&data),"Acquire output buffer");fill(data,static_cast<size_t>(frames)*4);check(render->ReleaseBuffer(frames,0),"Release output buffer");
   submittedOutputFrames+=frames;
   last=std::chrono::steady_clock::now();p.outputReady.store(true);
  }
 } catch(const std::exception& ex){p.fail(ex.what());}
}
void once(const SessionConfig& config,Stats& stats) {
 if(stats.cancel.load())return;
 Apartment apartment;auto devices=enumerator();ComPtr<IMMDevice> device;
 check(devices->GetDevice(config.inputId.c_str(),device.GetAddressOf()),"Find exact input endpoint");
 ComPtr<IMMEndpoint> endpoint;check(device.As(&endpoint),"Read input endpoint flow");EDataFlow flow=eAll;check(endpoint->GetDataFlow(&flow),"Read input flow");
 if(flow!=(config.loopback?eRender:eCapture))throw std::runtime_error("Input endpoint direction changed");
 auto client=activate(device.Get());TaskMem mix;check(client->GetMixFormat(&mix.pointer),"Get input format");auto f=parsePcm(*mix.pointer);
 if(!config.monitorOnly) {
  if(f.channels<6)throw std::runtime_error("Real 5.1 encoding requires at least six input channels");
  for(int c:config.mapping)if(c<0 || c>=f.channels)throw std::runtime_error("Channel mapping exceeds available input channels");
 }
 UINT32 captureFrames=0;
 DWORD flags=AUDCLNT_STREAMFLAGS_EVENTCALLBACK|(config.loopback?AUDCLNT_STREAMFLAGS_LOOPBACK:0);
 check(client->Initialize(AUDCLNT_SHAREMODE_SHARED,flags,0,0,mix.pointer,nullptr),"Initialize shared input");
 check(client->GetBufferSize(&captureFrames),"Get capture buffer size");
 // Observation only: the shared engine period is a mutable snapshot, not a
 // replacement for endpoint capacity or a reason to shrink safety margins.
 stats.capturePeriodFramesAtOpen.store(0);stats.capturePacketMaxFrames.store(0);
 if(!config.monitorOnly) {
  ComPtr<IAudioClient3> modern;TaskMem currentFormat;UINT32 sharedPeriod=0;
  if(SUCCEEDED(client.As(&modern)) && SUCCEEDED(modern->GetCurrentSharedModeEnginePeriod(&currentFormat.pointer,&sharedPeriod)) && currentFormat.pointer) {
   try {
    const auto current=parsePcm(*currentFormat.pointer);
    if(current.channels==f.channels && current.bits==f.bits && current.validBits==f.validBits &&
       current.floating==f.floating && current.mask==f.mask && sharedPeriod>0 && sharedPeriod<=48000)
     stats.capturePeriodFramesAtOpen.store(static_cast<int>(sharedPeriod));
   }catch(const std::exception&){} // Optional diagnostics never stop audio.
  }
 }
 auto p=std::make_unique<Pipeline>(stats,captureFrames,!config.monitorOnly);
 stats.captureBufferFrames.store(captureFrames);
 std::thread encoder,output;
 struct Join {
  Pipeline& p;std::thread& a;std::thread& b;
  ~Join(){p.stop.store(true);p.encoderWake.notify();if(a.joinable())a.join();if(b.joinable())b.join();}
 } join{*p,encoder,output};
 Event event;ClientStop stopper{client.Get()};check(client->SetEventHandle(event.handle),"Set capture event");
 ComPtr<IAudioCaptureClient> capture;check(client->GetService(IID_PPV_ARGS(capture.GetAddressOf())),"Get capture service");
 std::array<Frame,256> batch{};
 ChannelMixer mixer(stats.mix.load());
 if(stats.cancel.load())return;
 if(!config.monitorOnly) {
  encoder=std::thread(encodeLoop,std::cref(config),std::ref(*p));output=std::thread(renderLoop,std::cref(config),std::ref(*p));
  auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
  while(!p->outputReady.load() && !p->cancelled() && std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(std::chrono::milliseconds(5));
  if(!p->outputReady.load()) {if(p->cancelled()) {if(stats.cancel.load())return;throw std::runtime_error(stats.getError());}throw std::runtime_error("Output initialization timeout");}
 }
 if(stats.cancel.load())return;
 if(stats.ac3GamingActive.load()) {
  // Keep valid encoded silence on the wire before capturing real audio. Starting
  // earlier with less prefill must not remove the receiver's format warmup.
  const size_t codecFrames=static_cast<size_t>(codecSpec(config.codec).burstBytes)/4;
  const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(1);
  while(p->playedCarrierFrames.load(std::memory_order_acquire)<3*codecFrames && !p->cancelled() && std::chrono::steady_clock::now()<deadline)
   std::this_thread::sleep_for(std::chrono::milliseconds(1));
  if(p->cancelled()) {if(stats.cancel.load())return;throw std::runtime_error(stats.getError());}
  // At login the receiver/HDMI handshake can delay the first output callbacks.
  // Do not permanently downgrade to the stable profile on this warmup timeout;
  // keep the requested low-latency profile and let the GUI retry once if needed.
 }
 Priority priority;check(client->Start(),"Start input capture");stopper.started=true;stats.state.store(config.monitorOnly?2:3);
 auto lastInput=std::chrono::steady_clock::now();
 while(!p->cancelled()) {
  auto wait=WaitForSingleObject(event.handle,50);
  if(wait!=WAIT_OBJECT_0 && wait!=WAIT_TIMEOUT)throw std::runtime_error("Input event failed");
  // Even loopback may produce no packets while every source is silent. Querying
  // the next packet still detects endpoint invalidation without a false timeout.
  UINT32 available=0;check(capture->GetNextPacketSize(&available),"Query input packet");
  if(!config.loopback && !available && std::chrono::steady_clock::now()-lastInput>std::chrono::seconds(2))throw std::runtime_error("Input packet timeout");
  while(available && !p->cancelled()) {
   lastInput=std::chrono::steady_clock::now();
   BYTE* data=nullptr;UINT32 count=0;DWORD packetFlags=0;UINT64 captureQpc=0;
   check(capture->GetBuffer(&data,&count,&packetFlags,nullptr,&captureQpc),"Acquire capture packet");
   {
    auto old=stats.capturePacketMaxFrames.load(std::memory_order_relaxed);
    while(count<=48000 && old<static_cast<int>(count) && !stats.capturePacketMaxFrames.compare_exchange_weak(old,static_cast<int>(count),std::memory_order_relaxed)){}
   }
   if(packetFlags&AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR)captureQpc=0;
   if(packetFlags&AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)stats.inputDrops.fetch_add(1);
   for(UINT32 start=0;start<count;) {
    auto n=std::min<UINT32>(256,count-start);
    mixer.update(stats.mix.load());
    for(UINT32 i=0;i<n;++i) {
     std::array<float,6> input{};
     for(int c=0;c<6;++c) {
     auto mapped=config.mapping[c];float sample=0;
     if(!(packetFlags&AUDCLNT_BUFFERFLAGS_SILENT) && data && mapped>=0 && mapped<f.channels)
      sample=pcmSample(data+static_cast<size_t>(start+i)*f.bytesPerFrame+mapped*(f.bits/8),f.bits,f.validBits,f.floating);
      input[c]=sample;updatePeak(stats.peaks[c],std::abs(sample));
     }
     const auto mixed=mixer.process(input);batch[i].samples=mixed.samples;
     batch[i].captureQpc=captureQpc?captureQpc+(uint64_t(start+i)*10000000ULL)/48000:0;
     if(!config.monitorOnly) {
      for(int c=0;c<6;++c)updatePeak(stats.outputPeaks[c],mixed.peaks[c]);
      if(mixed.clips)stats.outputClips.fetch_or(mixed.clips,std::memory_order_relaxed);
     }
    }
    if(!config.monitorOnly) {
     if(p->pcm.write(std::span<const Frame>(batch.data(),n))) {p->acceptedPcmFrames.fetch_add(n,std::memory_order_release);p->encoderWake.notify();}
     else stats.inputDrops.fetch_add(n);
    }
    start+=n;
   }
   check(capture->ReleaseBuffer(count),"Release capture packet");check(capture->GetNextPacketSize(&available),"Query next capture packet");
  }
  // Notice an input mix-format change instead of silently consuming a new layout.
 }
 if(!stats.cancel.load())throw std::runtime_error(stats.getError().empty()?"Audio session interrupted":stats.getError());
}
}
void Stats::setError(const std::string& value){std::lock_guard guard(mutex);error=value;}
std::string Stats::getError()const{std::lock_guard guard(mutex);return error;}
double Stats::currentLatencyMs()const noexcept {
 const auto updated=latencyUpdatedTick.load(std::memory_order_acquire);
 if(state.load()!=3 || !updated || GetTickCount64()-updated>1000)return -1.;
 return latencyMs.load(std::memory_order_relaxed);
}
LatencyBreakdown Stats::currentLatencyBreakdown()const noexcept {
 const auto parts=latencyBreakdown.read();double sum=0;
 for(auto part:parts){if(part<0 || !std::isfinite(part))return invalidLatencyBreakdown();sum+=part;}
 const double total=currentLatencyMs();
 return total>=0 && std::abs(sum-total)<.1?parts:invalidLatencyBreakdown();
}
std::wstring currentUserSid() {
 HANDLE token=nullptr;if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))throw std::runtime_error("Read user token failed");
 DWORD bytes=0;GetTokenInformation(token,TokenUser,nullptr,0,&bytes);std::vector<uint8_t> storage(bytes);
 if(!GetTokenInformation(token,TokenUser,storage.data(),bytes,&bytes)){CloseHandle(token);throw std::runtime_error("Read user identity failed");}CloseHandle(token);
 LPWSTR sid=nullptr;if(!ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(storage.data())->User.Sid,&sid))throw std::runtime_error("Format user identity failed");
 std::wstring result=sid;LocalFree(sid);return result;
}
Devices enumerateDevices() {
 Apartment apartment;Devices result;auto manager=enumerator();
 for(auto flow:{eCapture,eRender}) {
  ComPtr<IMMDeviceCollection> collection;check(manager->EnumAudioEndpoints(flow,DEVICE_STATE_ACTIVE,collection.GetAddressOf()),"Enumerate active endpoints");
  UINT count=0;check(collection->GetCount(&count),"Endpoint count");
  for(UINT i=0;i<count;++i) {
   ComPtr<IMMDevice> device;if(FAILED(collection->Item(i,device.GetAddressOf())))continue;
   try {if(flow==eCapture)result.inputs.push_back(describe(device.Get(),false,false));
   else {result.outputs.push_back(describe(device.Get(),false,true));result.inputs.push_back(describe(device.Get(),true,false));}}catch(const std::exception&){}
  }
 }
 return result;
}
void runSession(const SessionConfig& config,Stats& stats) noexcept {
 try {
  stats.packets.store(0);stats.inputDrops.store(0);stats.underruns.store(0);stats.trimmedFrames.store(0);
  stats.outputBufferFrames.store(0);stats.captureBufferFrames.store(0);stats.targetBursts.store(0);
  stats.latencyMs.store(-1.);stats.latencyUpdatedTick.store(0);
  stats.latencyBreakdown.publish(invalidLatencyBreakdown());
  stats.ac3GamingRequested.store(config.ac3Gaming && !config.monitorOnly);
  stats.ac3GamingActive.store(false);stats.ac3GamingFallback.store(0);
  stats.capturePeriodFramesAtOpen.store(0);stats.capturePacketMaxFrames.store(0);stats.primeSourceFrames.store(0);
  int attempt=0;
  do {
   if(stats.cancel.load())break;
   try {stats.latencyMs.store(-1.);stats.latencyUpdatedTick.store(0);once(config,stats);break;}
   catch(const std::exception& ex) {
    if(stats.cancel.load())break;
    stats.setError(ex.what());
    if(!config.reconnect || attempt++>=3)throw;
    stats.state.store(5);
    for(int n=0;n<20 && !stats.cancel.load();++n)std::this_thread::sleep_for(std::chrono::milliseconds(50));
    if(stats.cancel.load())break;stats.state.store(1);stats.setError("");
   }
  }while(!stats.cancel.load());
  stats.state.store(0);
 }catch(const std::exception& ex){stats.setError(ex.what());stats.state.store(4);}
 stats.queuedFrames.store(0);stats.active.store(false);
 stats.ac3GamingActive.store(false);
 stats.latencyMs.store(-1.);stats.latencyUpdatedTick.store(0);
 for(auto& p:stats.peaks)p.store(0);
 for(auto& p:stats.outputPeaks)p.store(0);
}
}
