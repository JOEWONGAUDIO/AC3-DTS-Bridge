#include "core/encoder/live_encoder.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libavutil/samplefmt.h>
}

namespace {
constexpr double pi=3.14159265358979323846;
void require(bool ok,const char* message) {if(!ok) throw std::runtime_error(message);}
void check(int rc,const char* context) {
 if(rc<0) {
  char error[AV_ERROR_MAX_STRING_SIZE]; av_strerror(rc,error,sizeof(error));
  throw std::runtime_error(std::string(context)+": "+error);
 }
}
// ETSI TS 102 114 RATE table, kept independent of the FFmpeg encoder under test.
constexpr std::array<int,29> kDtsRates{32000,56000,64000,96000,112000,128000,192000,224000,256000,
 320000,384000,448000,512000,576000,640000,768000,896000,1024000,1152000,1280000,1344000,
 1408000,1411200,1472000,1536000,1920000,2048000,3072000,3840000};
int rateIndexFor(int bitrate) {
 for(int i=0;i<static_cast<int>(kDtsRates.size());++i) if(kDtsRates[i]>=bitrate) return i;
 throw std::runtime_error("Bitrate outside the DTS RATE table");
}
int sfreqCodeFor(int sampleRate) {
 switch(sampleRate) {
  case 8000:return 1; case 16000:return 2; case 32000:return 3; case 11025:return 6;
  case 22050:return 7; case 44100:return 8; case 12000:return 11; case 24000:return 12;
  case 48000:return 13; default: throw std::runtime_error("Unsupported DTS sample rate");
 }
}
struct DtsHeader {unsigned sync1=0,sync2=0,frameType=0,deficit=0,crc=0,nblks=0,fsize=0,amode=0,sfreq=0,rate=0;};
struct BitReader {
 const uint8_t* data; size_t bytes; size_t pos=0;
 unsigned read(int bits) {
  unsigned value=0;
  for(int i=0;i<bits;++i) {
   require(pos<bytes*8,"DTS header truncated");
   value=(value<<1)|((data[pos>>3]>>(7-(pos&7)))&1u);
   ++pos;
  }
  return value;
 }
};
DtsHeader parseHeader(const uint8_t* data,size_t bytes) {
 BitReader reader{data,bytes}; DtsHeader header;
 header.sync1=reader.read(16); header.sync2=reader.read(16);
 header.frameType=reader.read(1); header.deficit=reader.read(5); header.crc=reader.read(1);
 header.nblks=reader.read(7); header.fsize=reader.read(14); header.amode=reader.read(6);
 header.sfreq=reader.read(4); header.rate=reader.read(5);
 return header;
}
int minimumFrameBits(int channels) {
 const bool lfe=channels==3 || channels==6;
 const int fullband=channels-(lfe?1:0);
 return 132+(493+28*32)*fullband+(lfe?72:0);
}
struct FrameBudget {int rateIndex; int frameBits; bool fits;};
FrameBudget expectedBudget(int sampleRate,int bitrate,int channels) {
 const int index=rateIndexFor(bitrate);
 const int64_t requiredBits=(int64_t(bitrate)*512+sampleRate-1)/sampleRate;
 int64_t frameBits=((requiredBits+31)/32)*32;
 const int64_t declaredBits=int64_t(kDtsRates[index])*512;
 // The encoder may only transmit frames whose actual rate fits declared RATE.
 if(frameBits*sampleRate>declaredBits) frameBits=(declaredBits/sampleRate/32)*32;
 const bool fits=frameBits>=minimumFrameBits(channels) && frameBits<=16384*8;
 return {index,static_cast<int>(frameBits),fits};
}
AVChannelLayout layoutFor(int channels) {
 switch(channels) {
  case 1:return AV_CHANNEL_LAYOUT_MONO;
  case 2:return AV_CHANNEL_LAYOUT_STEREO;
  case 4:return AV_CHANNEL_LAYOUT_2_2;
  case 5:return AV_CHANNEL_LAYOUT_5POINT0;
  case 6:return AV_CHANNEL_LAYOUT_5POINT1;
  default:throw std::runtime_error("Unsupported DTS test channel count");
 }
}
double readSample(const AVFrame* frame,int channel,int index) {
 const auto format=static_cast<AVSampleFormat>(frame->format);
 const bool planar=av_sample_fmt_is_planar(format);
 const auto packed=av_get_packed_sample_fmt(format);
 const uint8_t* data=frame->extended_data[planar?channel:0];
 const size_t at=planar?index:size_t(index)*frame->ch_layout.nb_channels+channel;
 switch(packed) {
  case AV_SAMPLE_FMT_FLT:return reinterpret_cast<const float*>(data)[at];
  case AV_SAMPLE_FMT_DBL:return reinterpret_cast<const double*>(data)[at];
  case AV_SAMPLE_FMT_S32:return double(reinterpret_cast<const int32_t*>(data)[at])/2147483648.0;
  case AV_SAMPLE_FMT_S16:return reinterpret_cast<const int16_t*>(data)[at]/32768.0;
  default:throw std::runtime_error("Unhandled decoded sample format");
 }
}
void fillSignal(AVFrame* frame,int frames,int channels,int sampleRate,int frameNumber) {
 int32_t* samples=reinterpret_cast<int32_t*>(frame->data[0]);
 uint32_t noise=0x12345678u+uint32_t(frameNumber)*977u;
 for(int i=0;i<frames;++i) {
  const double t=double(frameNumber*frames+i)/sampleRate;
  for(int c=0;c<channels;++c) {
   noise=noise*1664525u+1013904223u;
   const double white=(double((noise>>8)&0xffffffu)/double(0x1000000u))-0.5;
   double value=0.18*std::sin(2*pi*(180.0+90.0*c)*t)+
                0.10*std::sin(2*pi*(3100.0+310.0*c)*t)+0.05*white;
   value=std::clamp(value,-0.9,0.9);
   samples[i*channels+c]=static_cast<int32_t>(value*2147483647.0);
  }
 }
}
struct Decoder {
 AVCodecContext* context=nullptr; AVFrame* frame=nullptr;
 Decoder() {
  const auto* codec=avcodec_find_decoder(AV_CODEC_ID_DTS);
  require(codec!=nullptr,"Required DTS decoder unavailable");
  context=avcodec_alloc_context3(codec); frame=av_frame_alloc();
  require(context!=nullptr && frame!=nullptr,"DTS decoder allocation failed");
  check(avcodec_open2(context,codec,nullptr),"DTS decoder open");
 }
 ~Decoder() {av_frame_free(&frame); avcodec_free_context(&context);}
 void decodeAndCheck(const uint8_t* data,int size,int expectedSamples) {
  AVPacket* packet=av_packet_alloc(); require(packet!=nullptr,"DTS decoder packet allocation failed");
  check(av_new_packet(packet,size),"DTS decoder packet buffer");
  std::memcpy(packet->data,data,static_cast<size_t>(size));
  const int sendResult=avcodec_send_packet(context,packet);
  av_packet_free(&packet);
  check(sendResult,"DTS decoder send");
  int received=0;
  for(;;) {
   const int rc=avcodec_receive_frame(context,frame);
   if(rc==AVERROR(EAGAIN) || rc==AVERROR_EOF) break;
   check(rc,"DTS decoder receive");
   require(frame->nb_samples==expectedSamples,"Decoded DTS frame duration mismatch");
   const int channels=frame->ch_layout.nb_channels;
   require(channels>0,"Decoded DTS frame has no channels");
   double maxAbs=0;
   for(int c=0;c<channels;++c) for(int i=0;i<frame->nb_samples;++i) {
    const double value=readSample(frame,c,i);
    require(std::isfinite(value),"DTS decoder produced a non-finite sample");
    maxAbs=std::max(maxAbs,std::abs(value));
   }
   require(maxAbs>1e-3,"Quantized DTS frame decoded without audio energy");
   ++received; av_frame_unref(frame);
  }
  require(received==1,"DTS decoder did not produce exactly one frame");
 }
};
void encodeConfig(int sampleRate,int bitrate,int channels) {
 const auto expected=expectedBudget(sampleRate,bitrate,channels);
 const auto* codec=avcodec_find_encoder(AV_CODEC_ID_DTS);
 require(codec!=nullptr,"DTS encoder unavailable in runtime FFmpeg");
 AVCodecContext* context=avcodec_alloc_context3(codec);
 require(context!=nullptr,"DTS encoder context allocation failed");
 context->sample_rate=sampleRate; context->bit_rate=bitrate; context->sample_fmt=AV_SAMPLE_FMT_S32;
 AVChannelLayout layout=layoutFor(channels);
 check(av_channel_layout_copy(&context->ch_layout,&layout),"DTS encoder channel layout");
 if(codec->capabilities & AV_CODEC_CAP_EXPERIMENTAL) context->strict_std_compliance=FF_COMPLIANCE_EXPERIMENTAL;
 const int openResult=avcodec_open2(context,codec,nullptr);
 if(!expected.fits) {
  require(openResult<0,"Encoder accepted a frame budget outside DTS min/max bounds");
  avcodec_free_context(&context); return;
 }
 check(openResult,"DTS encoder open");
 require(context->frame_size==512,"Unexpected DTS frame quantum");
 const int frameSize=context->frame_size;
 const int expectedBytes=expected.frameBits/8;
 require(expected.frameBits%8==0,"DTS frame budget is not byte aligned");
 AVFrame* frame=av_frame_alloc(); AVPacket* packet=av_packet_alloc();
 require(frame!=nullptr && packet!=nullptr,"DTS test frame/packet allocation failed");
 frame->format=context->sample_fmt; frame->sample_rate=sampleRate; frame->nb_samples=frameSize;
 check(av_channel_layout_copy(&frame->ch_layout,&layout),"DTS frame channel layout");
 check(av_frame_get_buffer(frame,0),"DTS frame buffer allocation");
 Decoder decoder;
 constexpr int kFrames=2;
 int emitted=0;
 for(int n=0;n<kFrames;++n) {
  check(av_frame_make_writable(frame),"DTS frame make writable");
  fillSignal(frame,frameSize,channels,sampleRate,n);
  frame->pts=int64_t(n)*frameSize;
  check(avcodec_send_frame(context,frame),"DTS encoder send");
  for(;;) {
   const int rc=avcodec_receive_packet(context,packet);
   if(rc==AVERROR(EAGAIN) || rc==AVERROR_EOF) break;
   check(rc,"DTS encoder receive");
   ++emitted;
   require(packet->size==expectedBytes,"Encoded DTS frame size differs from aligned frame budget");
   const auto* bytes=static_cast<const uint8_t*>(packet->data);
   const size_t packetBytes=static_cast<size_t>(packet->size);
   const DtsHeader header=parseHeader(bytes,packetBytes);
   require(header.sync1==0x7ffe && header.sync2==0x8001,"DTS sync words invalid");
   require(header.frameType==1 && header.deficit==31 && header.crc==0,"Unexpected DTS frame flags");
   require(header.nblks==15,"Unexpected DTS block count");
   require(header.fsize==packetBytes-1,"DTS FSIZE does not match transmitted frame bytes");
   require(static_cast<int>(header.sfreq)==sfreqCodeFor(sampleRate),"DTS SFREQ code mismatch");
   require(static_cast<int>(header.rate)==expected.rateIndex,"DTS RATE index does not match configured rate");
   require(static_cast<int>(header.rate)<static_cast<int>(kDtsRates.size()),"DTS RATE index is not a defined rate");
   const uint64_t frameSamples=uint64_t(header.nblks+1)*32;
   require(frameSamples==512,"Unexpected DTS frame duration from NBLKS");
   const uint64_t declaredRate=static_cast<uint64_t>(kDtsRates[header.rate]);
   require(uint64_t(packetBytes)*8*static_cast<uint64_t>(sampleRate)<=declaredRate*frameSamples,
    "Actual DTS frame rate exceeds the declared RATE");
   decoder.decodeAndCheck(bytes,packet->size,frameSize);
   av_packet_unref(packet);
  }
 }
 require(emitted==kFrames,"DTS encoder did not emit one packet per submitted frame");
 av_packet_free(&packet); av_frame_free(&frame); avcodec_free_context(&context);
}
void productionIecContract() {
 using namespace ac3dtsbridge;
 const auto& spec=codecSpec("dts");
 require(spec.bitrate==1411200 && spec.burstBytes==2048,"Unexpected production DTS spec");
 auto encoder=makeEncoder("dts");
 require(encoder->open({48000,6,spec.bitrate}),"Production DTS encoder open failed");
 require(encoder->capabilities().framesPerPacket==512,"Unexpected production DTS frame quantum");
 IecMux mux(spec);
 constexpr int frames=512, channels=6;
 std::vector<float> pcm(frames*channels);
 for(int i=0;i<frames;++i) {
  const double t=double(i)/48000;
  for(int c=0;c<channels;++c) {
   pcm[i*channels+c]=float(0.18*std::sin(2*pi*(180.0+90.0*c)*t)+
                            0.10*std::sin(2*pi*(3100.0+310.0*c)*t));
  }
 }
 std::array<uint8_t,8192> packet{},burst{};
 EncodedPacket encoded{packet};
 require(encoder->encode({pcm,frames},encoded) && encoded.size>0,"Production DTS encode failed");
 require(encoded.size==1880,"Production DTS frame must use 1880 bytes to fit RATE 1.4112 Mb/s");
 const uint8_t* bytes=packet.data();
 const size_t packetBytes=encoded.size;
 const DtsHeader header=parseHeader(bytes,packetBytes);
 require(header.rate==22 && kDtsRates[22]==1411200,"Production DTS RATE must remain 1.4112 Mb/s index 22");
 require(header.fsize==packetBytes-1 && header.sfreq==13 && header.nblks==15,"Production DTS header fields changed");
 require(uint64_t(packetBytes)*8*48000<=uint64_t(kDtsRates[header.rate])*512,
  "Production DTS actual rate exceeds declared RATE");
 const int burstLength=mux.wrap(std::span(packet).first(encoded.size),burst);
 require(burstLength==spec.burstBytes,"Production DTS IEC burst size changed");
 auto le16=[](const uint8_t* p){return unsigned(p[0]|(unsigned(p[1])<<8));};
 require(le16(burst.data())==0xf872 && le16(burst.data()+2)==0x4e1f,"IEC syncwords invalid");
 require((le16(burst.data()+4)&31)==11,"IEC DTS data type incorrect");
 require(le16(burst.data()+6)==packetBytes*8,"IEC payload bit length must equal actual frame bits");
 require(packetBytes+8<=static_cast<size_t>(burstLength),"IEC burst cannot hold the DTS frame");
 for(int i=8+static_cast<int>(packetBytes);i<burstLength;++i) require(burst[i]==0,"IEC padding is not zero");
 std::array<uint8_t,8192> recovered{};
 for(size_t i=0;i<packetBytes;i+=2) {recovered[i]=burst[8+i+1]; recovered[i+1]=burst[8+i];}
 require(std::memcmp(recovered.data(),bytes,packetBytes)==0,"IEC word swap corrupted the DTS packet");
 Decoder decoder; decoder.decodeAndCheck(bytes,static_cast<int>(packetBytes),frames);
}
void rateMatrix() {
 struct Case {int sampleRate,bitrate,channels;};
 // Cover the 48 kHz 5.1 production rate, other table entries, alignment edges,
 // non-table requested rates and minimum-budget rejection with fewer channels.
 const std::array<Case,50> cases{{
  {48000,768000,6},{48000,896000,6},{48000,1024000,6},{48000,1152000,6},
  {48000,1280000,6},{48000,1344000,6},{48000,1408000,6},{48000,1411000,6},
  {48000,1411199,6},{48000,1411200,6},{48000,1411201,6},{48000,1412000,6},
  {48000,1472000,6},{48000,1536000,6},{48000,1920000,6},{48000,2048000,6},
  {48000,3072000,6},{48000,3840000,6},{48000,670000,6},{48000,640000,6},
  {44100,640000,6},{44100,768000,6},{44100,896000,6},{44100,1024000,6},
  {44100,1152000,6},{44100,1280000,6},{44100,1344000,6},{44100,1408000,6},
  {44100,1411200,6},{44100,1472000,6},{44100,1536000,6},{44100,1920000,6},
  {44100,2048000,6},{44100,3072000,6},{44100,3840000,6},
  {32000,640000,6},{32000,1411200,6},{32000,1536000,6},{32000,3840000,6},
  {48000,256000,2},{48000,320000,2},{48000,384000,2},{48000,1411200,2},{48000,1536000,2},
  {48000,128000,1},{48000,192000,1},{48000,512000,1},
  {48000,640000,5},{48000,768000,5},{48000,512000,4}
 }};
 for(const auto& c:cases) {
  try {encodeConfig(c.sampleRate,c.bitrate,c.channels);}
  catch(const std::exception& e) {
   throw std::runtime_error("case "+std::to_string(c.sampleRate)+" Hz/"+std::to_string(c.bitrate)+" bps/"+
                            std::to_string(c.channels)+" ch: "+e.what());
  }
 }
 std::cout<<"PASS: DTS Core RATE/frame budget consistency for "<<cases.size()
          <<" sample-rate/bitrate/layout cases, header parsing, decode and min-budget rejection\n";
}
}
int main() {
 try {
  rateMatrix();
  productionIecContract();
  std::cout<<"PASS: production DTS 48 kHz 5.1 RATE=22 frame 1880 bytes, IEC 61937 capacity/padding and decode\n";
  return 0;
 } catch(const std::exception& e) {
  std::cerr<<"FAIL: "<<e.what()<<'\n'; return 1;
 }
}
