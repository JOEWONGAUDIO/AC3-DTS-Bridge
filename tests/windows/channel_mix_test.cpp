#include "core/audio/channel_mix.h"
#include <iostream>
#include <limits>
using namespace ac3dtsbridge;
void check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
int main(){try{
 MixControls controls;std::array<float,6> input{.2f,-.3f,.4f,.25f,-.5f,.6f};
 ChannelMixer unity(controls.load());check(unity.process(input).samples==input,"Unity gain changed PCM");
 std::array<double,6> db{6,-6,0,12,-12,0};controls.set(db,0);ChannelMixer gain(controls.load());const auto out=gain.process(input);
 for(unsigned c=0;c<6;++c)check(std::abs(out.peaks[c]-std::abs(input[c])*std::pow(10.,db[c]/20.))<1e-6,"Wrong dB gain");
 for(unsigned c=0;c<6;++c){controls.set({},1u<<c);ChannelMixer solo(controls.load());const auto frame=solo.process(input);for(unsigned k=0;k<6;++k)check(frame.samples[k]==(c==k?input[k]:0.f),"Solo leaked another channel or changed routing");}
 controls.set({6,0,0,0,0,0},0);ChannelMixer loud(controls.load());const auto clipped=loud.process({.8f,0,0,0,0,0});
 check(clipped.clips==1 && clipped.samples[0]==1 && clipped.peaks[0]>1.5f,"Pre-clip output metering or clipping failed");
 std::atomic<unsigned> latch{8};latch.fetch_or(clipped.clips);latch.fetch_or(loud.process({}).clips);check(latch.load()==9,"Clip latch cleared on silence");latch.fetch_and(~1u);check(latch.load()==8,"Clip reset cleared another channel");latch.fetch_and(~8u);check(!latch,"Clip clear failed");
 controls.set({},0);ChannelMixer ramp(controls.load());controls.set({-12,0,0,0,0,0},2);ramp.update(controls.load());
 float previous=.2f;for(int i=0;i<240;++i){auto next=ramp.process(input);check(next.samples[0]<=previous && next.samples[0]>=0,"Gain/solo ramp clicked or overshot");previous=next.samples[0];}check(ramp.process(input).samples[0]==0,"Solo ramp did not reach mute");
 const auto clean=unity.process({std::numeric_limits<float>::quiet_NaN(),0,0,0,0,0});check(clean.samples[0]==0,"Non-finite PCM escaped mixer");
 const auto saved=controls.load();bool rejected=false;try{controls.set({13,0,0,0,0,0},0);}catch(const std::invalid_argument&){rejected=true;}check(rejected && controls.load()==saved,"Invalid gains changed live state");
 std::cout<<"PASS: unity PCM, six-channel dB gain, per-speaker solo, 5 ms ramp, pre-clip peaks, clip hold/reset and invalid-control safety\n";
 return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
