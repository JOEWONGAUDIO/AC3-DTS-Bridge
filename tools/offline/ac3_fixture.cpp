#include "fixture.h"
// Fixture generation/verification runs before any audio device is opened.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string_view>
#include <vector>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
}
namespace ac3dtsbridge::offline {
constexpr int samples=1536, rate=48000, framesPerSpeaker=8, frameCount=48;
// Canonical storage FL FR FC LFE SL SR; test order FL C FR SR SL LFE.
constexpr std::array<int,6> order{0,2,1,5,4,3};
constexpr std::array<AVChannel,6> channels{AV_CHAN_FRONT_LEFT,AV_CHAN_FRONT_RIGHT,AV_CHAN_FRONT_CENTER,
 AV_CHAN_LOW_FREQUENCY,AV_CHAN_SIDE_LEFT,AV_CHAN_SIDE_RIGHT};
void require(bool value,const char* message) {if(!value) throw std::runtime_error(message);}
void check(int value,const char* context) {
 if(value>=0) return;
 char message[AV_ERROR_MAX_STRING_SIZE]{}; av_strerror(value,message,sizeof(message));
 throw std::runtime_error(std::string(context)+": "+message);
}
struct State {
 AVCodecContext* codec{}; AVFrame* frame=av_frame_alloc(); AVPacket* packet=av_packet_alloc();
 AVFormatContext* mux{}; AVIOContext* io{};
 ~State() {
  if(mux) {mux->pb=nullptr; avformat_free_context(mux);}
  if(io) {av_freep(&io->buffer); avio_context_free(&io);}
  av_packet_free(&packet); av_frame_free(&frame); avcodec_free_context(&codec);
 }
};
int writeBytes(void* opaque,const uint8_t* bytes,int size) {
 auto& out=*static_cast<std::vector<uint8_t>*>(opaque);
 try {out.insert(out.end(),bytes,bytes+size); return size;}
 catch(...) {return AVERROR(ENOMEM);}
}
std::vector<uint8_t> generate(bool silence) {
 State s; require(s.frame && s.packet,"FFmpeg allocation failed");
 const auto* encoder=avcodec_find_encoder(AV_CODEC_ID_AC3); require(encoder,"AC-3 encoder unavailable");
 s.codec=avcodec_alloc_context3(encoder); require(s.codec,"Codec allocation failed");
 s.codec->sample_rate=rate; s.codec->bit_rate=640000; s.codec->sample_fmt=AV_SAMPLE_FMT_FLTP;
 s.codec->time_base={1,rate}; AVChannelLayout layout=AV_CHANNEL_LAYOUT_5POINT1;
 check(av_channel_layout_copy(&s.codec->ch_layout,&layout),"Encoder layout");
 check(avcodec_open2(s.codec,encoder,nullptr),"Open encoder");
 require(s.codec->frame_size==samples,"Unexpected AC-3 frame size");
 s.frame->format=AV_SAMPLE_FMT_FLTP; s.frame->sample_rate=rate; s.frame->nb_samples=samples;
 check(av_channel_layout_copy(&s.frame->ch_layout,&layout),"Frame layout");
 check(av_frame_get_buffer(s.frame,0),"Frame buffer");
 check(avformat_alloc_output_context2(&s.mux,nullptr,"spdif",nullptr),"Create SPDIF mux");
 require(s.mux,"SPDIF mux unavailable");
 auto* stream=avformat_new_stream(s.mux,nullptr); require(stream,"Stream allocation failed");
 stream->time_base=s.codec->time_base;
 check(avcodec_parameters_from_context(stream->codecpar,s.codec),"Mux codec parameters");
 std::vector<uint8_t> out; out.reserve(frameCount*burstBytes);
 auto* buffer=static_cast<uint8_t*>(av_malloc(burstBytes)); require(buffer,"IO allocation failed");
 s.io=avio_alloc_context(buffer,burstBytes,1,&out,nullptr,writeBytes,nullptr);
 if(!s.io) {av_free(buffer); throw std::runtime_error("IO context allocation failed");}
 s.mux->pb=s.io; s.mux->flags|=AVFMT_FLAG_CUSTOM_IO;
 check(avformat_write_header(s.mux,nullptr),"Write mux header");
 auto drain=[&] {
  for(;;) {
   int rc=avcodec_receive_packet(s.codec,s.packet);
   if(rc==AVERROR(EAGAIN) || rc==AVERROR_EOF) return;
   check(rc,"Receive AC-3 packet"); s.packet->stream_index=0;
   av_packet_rescale_ts(s.packet,s.codec->time_base,stream->time_base);
   check(av_write_frame(s.mux,s.packet),"Mux AC-3 packet"); av_packet_unref(s.packet);
  }
 };
 for(int f=0;f<frameCount;++f) {
  check(av_frame_make_writable(s.frame),"Writable frame");
  for(int c=0;c<6;++c) std::memset(s.frame->data[c],0,samples*sizeof(float));
  int active=order[f/framesPerSpeaker];
  auto* plane=reinterpret_cast<float*>(s.frame->data[active]);
  double hz=active==3?80.0:440.0;
  for(int i=0;i<samples;++i) plane[i]=static_cast<float>((silence?0.0:0.063)*std::sin(2.0*3.141592653589793*hz*(f*samples+i)/rate));
  s.frame->pts=static_cast<int64_t>(f)*samples;
  check(avcodec_send_frame(s.codec,s.frame),"Send test frame"); drain();
 }
 check(avcodec_send_frame(s.codec,nullptr),"Flush encoder"); drain();
 check(av_write_trailer(s.mux),"Mux trailer"); avio_flush(s.io); check(s.io->error,"Mux IO");
 require(out.size()==frameCount*burstBytes,"Unexpected IEC fixture length");
 return out;
}
unsigned le16(const uint8_t* p) {return unsigned(p[0])|(unsigned(p[1])<<8);}
void verify(const std::vector<uint8_t>& bytes) {
 require(bytes.size()==frameCount*burstBytes,"Wrong fixture length");
 State s; require(s.frame && s.packet,"FFmpeg allocation failed");
 auto* decoder=avcodec_find_decoder(AV_CODEC_ID_AC3); require(decoder,"AC-3 decoder unavailable");
 s.codec=avcodec_alloc_context3(decoder); require(s.codec,"Decoder allocation failed");
 check(avcodec_open2(s.codec,decoder,nullptr),"Open AC-3 decoder");
 int decoded=0; std::array<double,6> energy{};
 auto drain=[&] {
  for(;;) {
   int rc=avcodec_receive_frame(s.codec,s.frame);
   if(rc==AVERROR(EAGAIN) || rc==AVERROR_EOF) return;
   check(rc,"Decode AC-3");
   require(decoded<frameCount && s.frame->nb_samples==samples && s.frame->sample_rate==rate &&
           s.frame->format==AV_SAMPLE_FMT_FLTP && s.frame->ch_layout.nb_channels==6,"Unexpected decoded format");
   // Skip the first frame after each transition to exclude codec/filter history.
   if(decoded%framesPerSpeaker!=0) for(int c=0;c<6;++c) {
    int index=av_channel_layout_index_from_channel(&s.frame->ch_layout,channels[c]);
    require(index>=0,"Decoded channel layout changed");
    const auto* plane=reinterpret_cast<const float*>(s.frame->data[index]);
    for(int i=0;i<samples;++i) {
     require(std::isfinite(plane[i]),"Non-finite decoded sample"); energy[c]+=double(plane[i])*plane[i];
    }
   }
   if(decoded%framesPerSpeaker==framesPerSpeaker-1) {
    int active=order[decoded/framesPerSpeaker]; require(energy[active]>1.0,"Expected speaker signal absent");
    for(int c=0;c<6;++c) if(c!=active) require(energy[c]<energy[active]*0.001,"Speaker energy leaked or mapped incorrectly");
    energy.fill(0);
   }
   ++decoded; av_frame_unref(s.frame);
  }
 };
 for(int f=0;f<frameCount;++f) {
  const auto* b=bytes.data()+f*burstBytes;
  require(le16(b)==0xf872 && le16(b+2)==0x4e1f && (le16(b+4)&31)==1,"Invalid IEC 61937 AC-3 preamble/type");
  auto bits=le16(b+6); require(bits==20480,"Unexpected 640 kbps AC-3 payload length");
  int size=static_cast<int>(bits/8);
  check(av_new_packet(s.packet,size),"Allocate decoder packet");
  for(int i=0;i<size;i+=2) {s.packet->data[i]=b[8+i+1]; s.packet->data[i+1]=b[8+i];}
  require(s.packet->data[0]==0x0b && s.packet->data[1]==0x77,"AC-3 syncword invalid");
  for(int i=8+size;i<burstBytes;++i) require(b[i]==0,"IEC padding is not zero");
  check(avcodec_send_packet(s.codec,s.packet),"Submit AC-3 packet"); av_packet_unref(s.packet); drain();
 }
 check(avcodec_send_packet(s.codec,nullptr),"Flush decoder"); drain();
 require(decoded==frameCount,"Decoded fixture frame count mismatch");
}
std::vector<uint8_t> readFixture(const char* path) {
 std::ifstream in(path,std::ios::binary|std::ios::ate); require(bool(in),"Cannot open fixture");
 require(in.tellg()==frameCount*burstBytes,"Wrong input size"); in.seekg(0);
 std::vector<uint8_t> data(frameCount*burstBytes); in.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(data.size()));
 require(bool(in),"Cannot read complete fixture"); return data;
}
}
