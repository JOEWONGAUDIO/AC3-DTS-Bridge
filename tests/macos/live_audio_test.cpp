#include "core/encoder/live_encoder.h"
#include "core/streaming/ring.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <initializer_list>
#include <limits>
#include <stdexcept>
#include <thread>
#include <vector>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/samplefmt.h>
}
namespace {
void require(bool ok,const char* message) {if(!ok) throw std::runtime_error(message);}
void check(int rc,const char* context) {if(rc<0) throw std::runtime_error(std::string(context)+": "+std::to_string(rc));}
unsigned le16(const uint8_t* p) {return p[0]|(unsigned(p[1])<<8);}
constexpr std::array<AVChannel,6> speakers{AV_CHAN_FRONT_LEFT,AV_CHAN_FRONT_RIGHT,AV_CHAN_FRONT_CENTER,
 AV_CHAN_LOW_FREQUENCY,AV_CHAN_SIDE_LEFT,AV_CHAN_SIDE_RIGHT};
struct Decoder {
 AVCodecContext* context=nullptr; AVPacket* packet=av_packet_alloc(); AVFrame* frame=av_frame_alloc();
 explicit Decoder(AVCodecID id,bool bitexact=false) {
  const auto* codec=avcodec_find_decoder(id); require(codec,"Required decoder unavailable");
  context=avcodec_alloc_context3(codec); require(context && packet && frame,"Decoder allocation failed");
  if(bitexact)context->flags|=AV_CODEC_FLAG_BITEXACT;
  check(avcodec_open2(context,codec,nullptr),"Decoder open");
 }
 ~Decoder() {av_frame_free(&frame); av_packet_free(&packet); avcodec_free_context(&context);}
 float sample(int channel,int at) const {
  auto format=static_cast<AVSampleFormat>(frame->format); bool planar=av_sample_fmt_is_planar(format);
  auto packed=av_get_packed_sample_fmt(format); auto* data=frame->extended_data[planar?channel:0];
  auto index=planar?at:at*frame->ch_layout.nb_channels+channel;
  switch(packed) {
   case AV_SAMPLE_FMT_FLT:return reinterpret_cast<const float*>(data)[index];
   case AV_SAMPLE_FMT_DBL:return static_cast<float>(reinterpret_cast<const double*>(data)[index]);
   case AV_SAMPLE_FMT_S32:return static_cast<float>(double(reinterpret_cast<const int32_t*>(data)[index])/2147483648.0);
   case AV_SAMPLE_FMT_S16:return reinterpret_cast<const int16_t*>(data)[index]/32768.0f;
   default:throw std::runtime_error("Unhandled decoder sample representation");
  }
 }
};
void encoderTest(const char* name) {
 using namespace ac3dtsbridge;
 const auto& spec=codecSpec(name); require(codecAvailable(name),"Requested runtime encoder missing");
 auto encoder=makeEncoder(name); require(encoder->open({48000,6,spec.bitrate}),"Encoder open failed");
 int frames=encoder->capabilities().framesPerPacket;
 require(frames==(spec.ffmpegId==AV_CODEC_ID_AC3?1536:512),"Unexpected codec frame quantum");
 IecMux mux(spec); Decoder decoder(static_cast<AVCodecID>(spec.ffmpegId));
 std::vector<float> pcm(frames*6); std::array<uint8_t,8192> encodedBytes{},burst{};
 int submitted=0,decoded=0;
 std::array<double,6> energy{};
 auto receive=[&] {
  for(;;) {
   int rc=avcodec_receive_frame(decoder.context,decoder.frame);
   if(rc==AVERROR(EAGAIN) || rc==AVERROR_EOF) break;
   check(rc,"Decode frame");
   require(decoder.frame->sample_rate==48000 && decoder.frame->ch_layout.nb_channels==6 && decoder.frame->nb_samples==frames,"Decoded format/quantum mismatch");
   int section=decoded/16, within=decoded%16; require(section<6,"Unexpected decoded frame count");
   for(int c=0;c<6;++c) {
    int index=av_channel_layout_index_from_channel(&decoder.frame->ch_layout,speakers[c]);
    require(index>=0,"Canonical decoded speaker absent");
    for(int i=0;i<frames;++i) {
     float value=decoder.sample(index,i); require(std::isfinite(value),"Decoder produced a non-finite sample");
     if(within>=4) energy[c]+=double(value)*value;
    }
   }
   if(within==15) {
    require(energy[section]>0.1,"Expected isolated channel did not contain energy");
    for(int c=0;c<6;++c) if(c!=section) require(energy[c]<energy[section]*0.005,"Decoded channel mapping/isolation mismatch");
    energy.fill(0);
   }
   ++decoded; av_frame_unref(decoder.frame);
  }
 };
 for(int speaker=0;speaker<6;++speaker) for(int f=0;f<16;++f) {
  std::fill(pcm.begin(),pcm.end(),0);
  double hz=speaker==3?80.0:440.0;
  for(int i=0;i<frames;++i) pcm[i*6+speaker]=float(0.12*std::sin(2.0*3.141592653589793*hz*(f*frames+i)/48000));
  EncodedPacket out{encodedBytes,0};
  require(encoder->encode({pcm,static_cast<std::size_t>(frames)},out),"Encode failed");
  require(out.size>0,"C2/AC3 must emit immediately without P1024 lookahead");
  int length=mux.wrap({encodedBytes.data(),out.size},burst);
  require(length==spec.burstBytes,"Unexpected IEC burst size");
  require(le16(burst.data())==0xf872 && le16(burst.data()+2)==0x4e1f,"IEC syncwords invalid");
  require((le16(burst.data()+4)&31)==unsigned(spec.ffmpegId==AV_CODEC_ID_AC3?1:11),"IEC data type incorrect");
  require(le16(burst.data()+6)==out.size*8,"IEC payload bit length incorrect");
  require(out.size+8<=static_cast<std::size_t>(length),"Codec packet does not fit its IEC burst");
  check(av_new_packet(decoder.packet,static_cast<int>(out.size)),"Decoder packet allocation");
  for(std::size_t i=0;i<out.size;i+=2) {
   decoder.packet->data[i]=burst[8+i+1]; decoder.packet->data[i+1]=burst[8+i];
  }
  require(std::memcmp(decoder.packet->data,encodedBytes.data(),out.size)==0,"IEC word endian conversion corrupted the codec packet");
  for(int i=8+static_cast<int>(out.size);i<length;++i) require(burst[i]==0,"IEC padding is not zero");
  check(avcodec_send_packet(decoder.context,decoder.packet),"Decoder send"); av_packet_unref(decoder.packet);
  ++submitted; receive();
 }
 check(avcodec_send_packet(decoder.context,nullptr),"Decoder flush"); receive();
 require(decoded==submitted && decoded==96,"Decoded frame count mismatch");
 // Tiny buffers and malformed dimensions must fail without writing past storage.
 std::array<uint8_t,1> tiny{0xa5}; EncodedPacket tooSmall{tiny,123};
 require(!encoder->encode({pcm,static_cast<std::size_t>(frames)},tooSmall) && !tooSmall.size && tiny[0]==0xa5,"Small output buffer handling failed");
 encoder->flush();
 std::fill(pcm.begin(),pcm.end(),0); pcm[0]=std::numeric_limits<float>::quiet_NaN(); pcm[1]=std::numeric_limits<float>::infinity();
 EncodedPacket reset{encodedBytes,0}; require(encoder->encode({pcm,static_cast<std::size_t>(frames)},reset),"Encoder reset failed");
 if(!reset.size)require(encoder->encode({pcm,static_cast<std::size_t>(frames)},reset) && reset.size,"Encoder reset/sanitization failed");
 Decoder resetDecoder(static_cast<AVCodecID>(spec.ffmpegId));
 check(av_new_packet(resetDecoder.packet,static_cast<int>(reset.size)),"Reset decoder packet");
 std::memcpy(resetDecoder.packet->data,encodedBytes.data(),reset.size);
 check(avcodec_send_packet(resetDecoder.context,resetDecoder.packet),"Reset decoder send");
 check(avcodec_receive_frame(resetDecoder.context,resetDecoder.frame),"Reset decoder receive");
 for(int c=0;c<resetDecoder.frame->ch_layout.nb_channels;++c) for(int i=0;i<resetDecoder.frame->nb_samples;++i)
  require(std::isfinite(resetDecoder.sample(c,i)),"Non-finite source sample escaped sanitization");
 require(!encoder->open({44100,6,spec.bitrate}),"Invalid encoder rate accepted");
 EncodedPacket invalid{encodedBytes,0}; require(!encoder->encode({{},0},invalid),"Closed/failed encoder remained usable");
 std::cout << "PASS " << name << ": 96 six-channel IEC bursts decoded, mapping/isolation, reset, bounds\n";
}
struct ToneLevel {double gainDb,amplitude,rms,peak,phase;};
ToneLevel toneLevel(const char* name,int source,int destination,double hz,bool bitexact=false,double amplitude=.05) {
 using namespace ac3dtsbridge;
 const auto& spec=codecSpec(name);auto encoder=makeEncoder(name);
 require(encoder->open({48000,6,spec.bitrate}),"Level-test encoder failed");
 const size_t frames=encoder->capabilities().framesPerPacket;
 std::vector<float> pcm(frames*6);std::array<uint8_t,8192> packet{},burst{};
 EncodedPacket encoded{packet};IecMux mux(spec);Decoder decoder(static_cast<AVCodecID>(spec.ffmpegId),bitexact);
 double energy=0,sine=0,cosine=0,peak=0;size_t observed=0,position=0;
 constexpr double pi=3.141592653589793;
 for(size_t n=0;n<(48000*3+frames-1)/frames;++n) {
  std::fill(pcm.begin(),pcm.end(),0.f);
  for(size_t i=0;i<frames;++i)pcm[i*6+source]=float(amplitude*std::sin(2*pi*hz*(n*frames+i)/48000));
  require(encoder->encode({pcm,frames},encoded) && encoded.size,"Level-test encode failed");
  require(mux.wrap(std::span(packet).first(encoded.size),burst)==spec.burstBytes,"Level-test IEC failed");
  check(av_new_packet(decoder.packet,static_cast<int>(encoded.size)),"Level-test packet");
  for(size_t i=0;i<encoded.size;i+=2){decoder.packet->data[i]=burst[9+i];decoder.packet->data[i+1]=burst[8+i];}
  check(avcodec_send_packet(decoder.context,decoder.packet),"Level-test send");av_packet_unref(decoder.packet);
  check(avcodec_receive_frame(decoder.context,decoder.frame),"Level-test decode");
  const int index=av_channel_layout_index_from_channel(&decoder.frame->ch_layout,speakers[destination]);
  require(index>=0,"Level-test speaker missing");
  for(int i=0;i<decoder.frame->nb_samples;++i,++position)if(position>=24000) {
   const double value=decoder.sample(index,i),angle=2*pi*hz*position/48000;
   require(std::isfinite(value),"Non-finite level-test sample");
   energy+=value*value;peak=std::max(peak,std::abs(value));sine+=value*std::sin(angle);cosine+=value*std::cos(angle);++observed;
  }
  av_frame_unref(decoder.frame);
 }
 const double fundamental=2*std::hypot(sine,cosine)/observed;
 return {20*std::log10(std::max(fundamental,1e-15)/amplitude),fundamental,std::sqrt(energy/observed),peak,std::atan2(cosine,sine)};
}
double c2LfeExpected(double hz,bool fixed) {
 // Archived C2 -18 dBFS single-tone results. The fixed decoder's synthesis
 // response differs; do not require it to be flat or add playback gain.
 const double frequencies[]={20,30,40,50,60,80,100,120};
 const double floating[]={.090,.184,.260,.324,.323,.054,-.711,-2.097};
 const double bitexact[]={.249,.543,.898,1.319,1.754,2.590,3.234,3.553};
 for(int i=0;i<8;++i)if(hz==frequencies[i])return fixed?bitexact[i]:floating[i];
 throw std::runtime_error("Missing C2 frequency reference");
}
void bassLevels(bool c2=false) {
 for(const char* codec:{"ac3","dts"}) {
  for(int channel:{0,1,2,3,4,5})for(double hz:{20.,40.,80.,100.,120.}) {
   const auto level=toneLevel(codec,channel,channel,hz);
   std::cout<<codec<<" channel="<<channel<<" Hz="<<hz<<" gain="<<level.gainDb<<" dB rms="<<level.rms<<'\n';
   if(std::strcmp(codec,"ac3")==0 || channel!=3)require(std::abs(level.gainDb)<.2,"Full-band/AC-3 bass level changed");
   else if(c2)require(std::abs(level.gainDb-c2LfeExpected(hz,false))<.35,"C2 floating LFE response changed");
   else {
    // The legacy floating decoder itself has an additional LFE roll-off;
    // require the corrected analysis passband without EQ for that decoder.
    const double minimum=hz<=40?-.9:hz<=80?-3.:hz<=100?-4.8:-6.8;
    require(level.gainDb>minimum && level.gainDb<.5,"DTS LFE has excess attenuation or boost (history regression)");
   }
  }
  const auto leak=toneLevel(codec,5,3,40.);
  std::cout<<codec<<" SR->LFE 40Hz leakage="<<leak.gainDb<<" dB rms="<<leak.rms<<'\n';
  require(leak.gainDb<-60 && leak.rms<.00005,"Surround bass contaminated silent LFE");
  for(int source:{0,1,2,4}) {
   const auto other=toneLevel(codec,source,3,40.);
   require(other.gainDb<-60 && other.rms<.00005,"Full-band bass contaminated silent LFE");
  }
 }
 for(double hz:{20.,30.,40.,50.,60.,80.,100.,120.}) {
  const auto level=toneLevel("dts",3,3,hz,true);
  std::cout<<"dts bitexact LFE Hz="<<hz<<" gain="<<level.gainDb<<" dB rms="<<level.rms<<'\n';
  if(c2)require(std::abs(level.gainDb-c2LfeExpected(hz,true))<.35,"C2 fixed-decoder LFE response changed");
  else require(std::abs(level.gainDb)<.3,"DTS LFE no longer matches the flat AC-3 bass passband");
 }
 for(double amplitude:(c2?std::initializer_list<double>{.125892541,.5}:std::initializer_list<double>{.5,.85}))for(double hz:{20.,80.,120.}) {
  const auto level=toneLevel("dts",3,3,hz,!c2,amplitude);
  const auto expected=c2?c2LfeExpected(hz,false):0.;
  require(std::abs(level.gainDb-expected)<(c2?.35:.3) && level.peak<.95,"High-level LFE clipped or changed gain");
 }
 for(double hz:{630.,670.,710.,790.,830.,870.}) {
  const auto level=toneLevel("dts",3,3,hz,true);
  require(level.rms<.0001,"LFE decimation aliased high-frequency input into the bass passband");
 }
 for(const char* codec:{"ac3","dts"})for(double hz:{20.,40.,80.,100.,120.}) {
  const bool fixed=std::strcmp(codec,"dts")==0;
  const auto main=toneLevel(codec,0,0,hz,fixed),lfe=toneLevel(codec,3,3,hz,fixed);
  const auto phase=std::remainder(lfe.phase-main.phase,2*3.141592653589793)*180/3.141592653589793;
  std::cout<<codec<<" LFE/main relative phase Hz="<<hz<<" degrees="<<phase<<'\n';
  require(std::abs(phase)<1.,"LFE/main phase alignment changed in the bass passband");
 }
 if(c2)std::cout<<"PASS: archived C2 floating/fixed LFE responses, all-channel isolation, -18/-6 dBFS floating headroom, alias rejection and phase alignment; hot-input decoder clipping remains a known limit\n";
 else std::cout<<"PASS: 20-120 Hz flat LFE within 0.3 dB (fixed decoder), floating decoder response, all-channel isolation, high-level headroom and alias rejection\n";
}
void sustainedTest(const char* name) {
 using namespace ac3dtsbridge;
 const auto& spec=codecSpec(name);auto encoder=makeEncoder(name);
 require(encoder->open({48000,6,spec.bitrate}),"Sustained encoder open failed");
 const auto frames=static_cast<size_t>(encoder->capabilities().framesPerPacket);
 const size_t packets=48000*120/frames;
 std::vector<float> pcm(frames*6);std::array<uint8_t,8192> packet{},burst{};
 EncodedPacket encoded{packet};IecMux mux(spec);Decoder decoder(static_cast<AVCodecID>(spec.ffmpegId));
 size_t decodedFrames=0;double worstMs=0;
 const auto start=std::chrono::steady_clock::now();
 for(size_t n=0;n<packets;++n) {
  for(size_t i=0;i<frames;++i)for(size_t c=0;c<6;++c)
   pcm[i*6+c]=float(.08*std::sin(2*3.141592653589793*(c==3?80:220+110*c)*(n*frames+i)/48000));
  const auto before=std::chrono::steady_clock::now();
  require(encoder->encode({pcm,frames},encoded) && encoded.size,"Sustained encode lost a frame");
  require(mux.wrap(std::span(packet).first(encoded.size),burst)==spec.burstBytes,"Sustained IEC burst changed size");
  worstMs=std::max(worstMs,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-before).count());
  check(av_new_packet(decoder.packet,static_cast<int>(encoded.size)),"Sustained packet allocation");
  for(size_t i=0;i<encoded.size;i+=2){decoder.packet->data[i]=burst[9+i];decoder.packet->data[i+1]=burst[8+i];}
  check(avcodec_send_packet(decoder.context,decoder.packet),"Sustained decode send");av_packet_unref(decoder.packet);
  check(avcodec_receive_frame(decoder.context,decoder.frame),"Sustained decode receive");
  require(decoder.frame->nb_samples==frames && decoder.frame->ch_layout.nb_channels==6,"Sustained decoded duration changed");
  decodedFrames+=decoder.frame->nb_samples;av_frame_unref(decoder.frame);
 }
 require(decodedFrames==48000*120,"Sustained stream lost PCM duration");
 std::cout<<"PASS "<<name<<": 120 s six-channel encode/IEC/decode, "<<packets<<" packets, elapsed "
  <<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<" s, worst encode/mux "<<worstMs<<" ms\n";
}
void ringTest() {
 using ac3dtsbridge::SpscRing;
 auto ring=std::make_unique<SpscRing<uint32_t,4096>>();
 constexpr uint32_t total=500000; std::atomic<bool> failed{false};
 auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
 std::thread producer([&] {
  for(uint32_t i=0;i<total && !failed;) {
   std::array<uint32_t,13> block{}; auto n=std::min<uint32_t>(13,total-i);
   for(uint32_t j=0;j<n;++j) block[j]=i+j;
   while(!ring->write({block.data(),n})) {
    if(failed || std::chrono::steady_clock::now()>deadline) {failed=true; return;} std::this_thread::yield();
   }
   i+=n;
  }
 });
 std::thread consumer([&] {
  for(uint32_t i=0;i<total && !failed;) {
   std::array<uint32_t,13> block{}; auto n=std::min<uint32_t>(13,total-i);
   while(!ring->read({block.data(),n})) {
    if(failed || std::chrono::steady_clock::now()>deadline) {failed=true; return;} std::this_thread::yield();
   }
   for(uint32_t j=0;j<n;++j) if(block[j]!=i+j) {failed=true; return;}
   i+=n;
  }
 });
 producer.join(); consumer.join(); require(!failed && ring->count()==0,"SPSC stress lost/reordered data or timed out");
 SpscRing<float,64> frames; std::array<float,60> source{}; for(int i=0;i<60;++i) source[i]=float(i);
 require(frames.write(source),"Frame ring write failed");
 std::array<float,6> next{}; require(!frames.write(next) && frames.count()==60,"Overflow must reject a whole frame");
 frames.discard(18); require(frames.read(next) && next[0]==18 && next[5]==23,"Frame trim lost alignment");
 std::cout << "PASS SPSC: 500000 samples, wraparound/whole-frame overflow/trim\n";
}
}
int main(int argc,char** argv) {
 if(argc==2 && std::strcmp(argv[1],"--bass-levels")==0){try{bassLevels();return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
 if(argc==2 && std::strcmp(argv[1],"--bass-levels-c2")==0){try{bassLevels(true);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
 try {ringTest(); encoderTest("ac3"); encoderTest("dts"); sustainedTest("ac3"); sustainedTest("dts"); return 0;}
 catch(const std::exception& e) {std::cerr << "FAIL " << e.what() << '\n'; return 1;}
}
