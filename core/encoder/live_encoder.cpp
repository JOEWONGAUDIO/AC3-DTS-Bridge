#include "live_encoder.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <limits>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
}
namespace ac3dtsbridge {
namespace {
const CodecSpec specs[]={{"ac3","AC-3",AV_CODEC_ID_AC3,640000,6144},{"dts","DTS Core",AV_CODEC_ID_DTS,1411200,2048}};
void check(int rc) {if(rc<0) {char error[AV_ERROR_MAX_STRING_SIZE]; av_strerror(rc,error,sizeof(error)); throw std::runtime_error(error);}}
class FfmpegEncoder:public IAudioEncoder {
 const CodecSpec& spec_; AVCodecContext* ctx_=nullptr; AVFrame* frame_=nullptr; AVPacket* pkt_=nullptr; int64_t pts_=0;
 void close() {av_packet_free(&pkt_); av_frame_free(&frame_); avcodec_free_context(&ctx_);}
public:
 explicit FfmpegEncoder(const CodecSpec& spec):spec_(spec) {} ~FfmpegEncoder() override {close();}
 bool open(const EncoderConfig& c) override {
  close(); pts_=0;
  if(c.sampleRate!=48000 || c.channels!=6 || c.bitrate!=spec_.bitrate) return false;
  auto* encoder=avcodec_find_encoder(static_cast<AVCodecID>(spec_.ffmpegId)); if(!encoder) return false;
  ctx_=avcodec_alloc_context3(encoder); if(!ctx_) return false;
  ctx_->sample_rate=48000; ctx_->bit_rate=spec_.bitrate; ctx_->time_base={1,48000};
  const void* supported=nullptr; int formatCount=0;
  check(avcodec_get_supported_config(ctx_,encoder,AV_CODEC_CONFIG_SAMPLE_FORMAT,0,&supported,&formatCount));
  const auto* formats=static_cast<const AVSampleFormat*>(supported);
  ctx_->sample_fmt=AV_SAMPLE_FMT_NONE;
  for(int i=0;formats && i<formatCount;++i) if(formats[i]==AV_SAMPLE_FMT_FLTP || formats[i]==AV_SAMPLE_FMT_S32) {
   ctx_->sample_fmt=formats[i]; break;
  }
  if(ctx_->sample_fmt==AV_SAMPLE_FMT_NONE) {close(); return false;}
  AVChannelLayout layout=AV_CHANNEL_LAYOUT_5POINT1; check(av_channel_layout_copy(&ctx_->ch_layout,&layout));
  if(encoder->capabilities&AV_CODEC_CAP_EXPERIMENTAL) ctx_->strict_std_compliance=FF_COMPLIANCE_EXPERIMENTAL;
  check(avcodec_open2(ctx_,encoder,nullptr));
  frame_=av_frame_alloc(); pkt_=av_packet_alloc(); if(!frame_ || !pkt_) {close(); return false;}
  frame_->format=ctx_->sample_fmt; frame_->sample_rate=48000; frame_->nb_samples=ctx_->frame_size;
  check(av_channel_layout_copy(&frame_->ch_layout,&layout)); check(av_frame_get_buffer(frame_,0)); return true;
 }
 bool encode(const AudioFrame& input,EncodedPacket& out) override {
  out.size=0;
  if(!ctx_ || !frame_ || !pkt_ || input.frames!=static_cast<std::size_t>(ctx_->frame_size) || input.samples.size()!=input.frames*6) return false;
  check(av_frame_make_writable(frame_));
  for(std::size_t i=0;i<input.frames;++i) for(int c=0;c<6;++c) {
   float sample=input.samples[i*6+c]; if(!std::isfinite(sample)) sample=0; sample=std::clamp(sample,-1.0f,1.0f);
   if(ctx_->sample_fmt==AV_SAMPLE_FMT_FLTP) reinterpret_cast<float*>(frame_->data[c])[i]=sample;
   else reinterpret_cast<int32_t*>(frame_->data[0])[i*6+c]=static_cast<int32_t>(double(sample)*2147483647.0);
  }
  frame_->pts=pts_; pts_+=ctx_->frame_size; check(avcodec_send_frame(ctx_,frame_));
  int rc=avcodec_receive_packet(ctx_,pkt_); if(rc==AVERROR(EAGAIN)) return true; check(rc);
  if(static_cast<std::size_t>(pkt_->size)>out.storage.size()) {av_packet_unref(pkt_); return false;}
  out.size=pkt_->size; std::memcpy(out.storage.data(),pkt_->data,out.size); av_packet_unref(pkt_); return true;
 }
 void flush() override {
  // These audio encoders do not advertise AV_CODEC_CAP_ENCODER_FLUSH. Reopen to
  // discard codec/filter history rather than silently retaining it with reset PTS.
  if(ctx_ && !open({48000,6,spec_.bitrate})) throw std::runtime_error("Cannot reset encoder");
 }
 CodecCapabilities capabilities() const override {return {codecAvailable(spec_.id),ctx_?ctx_->frame_size:0};}
};
}
const CodecSpec& codecSpec(const std::string& id) {for(const auto& s:specs) if(id==s.id) return s; throw std::runtime_error("Unsupported codec");}
bool codecAvailable(const std::string& id) {return avcodec_find_encoder(static_cast<AVCodecID>(codecSpec(id).ffmpegId));}
std::unique_ptr<IAudioEncoder> makeEncoder(const std::string& id) {return std::make_unique<FfmpegEncoder>(codecSpec(id));}
struct IecMux::Impl {
 AVFormatContext* mux=nullptr; AVIOContext* io=nullptr; std::span<uint8_t> destination; int count=0;
 static int write(void* context,const uint8_t* data,int n) {
  auto& self=*static_cast<Impl*>(context);
  if(n<0 || static_cast<std::size_t>(n)>self.destination.size()-static_cast<std::size_t>(self.count)) return AVERROR(ENOSPC);
  std::memcpy(self.destination.data()+self.count,data,n); self.count+=n; return n;
 }
 ~Impl() {if(mux) {mux->pb=nullptr; avformat_free_context(mux);} if(io) {av_freep(&io->buffer); avio_context_free(&io);}}
};
IecMux::IecMux(const CodecSpec& spec):impl_(std::make_unique<Impl>()) {
 auto& s=*impl_; check(avformat_alloc_output_context2(&s.mux,nullptr,"spdif",nullptr));
 auto* stream=avformat_new_stream(s.mux,nullptr); if(!stream) throw std::bad_alloc();
 stream->codecpar->codec_type=AVMEDIA_TYPE_AUDIO; stream->codecpar->codec_id=static_cast<AVCodecID>(spec.ffmpegId);
 stream->codecpar->sample_rate=48000; stream->codecpar->bit_rate=spec.bitrate;
 AVChannelLayout layout=AV_CHANNEL_LAYOUT_5POINT1; check(av_channel_layout_copy(&stream->codecpar->ch_layout,&layout));
 auto* buffer=static_cast<uint8_t*>(av_malloc(8192)); if(!buffer) throw std::bad_alloc();
 s.io=avio_alloc_context(buffer,8192,1,&s,nullptr,Impl::write,nullptr); if(!s.io) {av_free(buffer); throw std::bad_alloc();}
 s.mux->pb=s.io; s.mux->flags|=AVFMT_FLAG_CUSTOM_IO; check(avformat_write_header(s.mux,nullptr));
}
IecMux::~IecMux()=default;
int IecMux::wrap(std::span<const uint8_t> packet,std::span<uint8_t> burst) {
 if(packet.empty() || packet.size()>static_cast<std::size_t>(std::numeric_limits<int>::max()) || burst.empty())
  throw std::runtime_error("Invalid IEC packet/output storage");
 auto& s=*impl_; s.destination=burst; s.count=0;
 AVPacket p{}; p.data=const_cast<uint8_t*>(packet.data()); p.size=static_cast<int>(packet.size()); p.stream_index=0;
 check(av_write_frame(s.mux,&p)); avio_flush(s.io); check(s.io->error); return s.count;
}
}
