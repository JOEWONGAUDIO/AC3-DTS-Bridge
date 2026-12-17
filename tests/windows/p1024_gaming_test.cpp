#include "core/encoder/live_encoder.h"
#include <array>
#include <vector>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace ac3dtsbridge;
void require(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main(){try{
 auto e=makeEncoder("dts");require(e->open({48000,6,codecSpec("dts").bitrate}),"Open");
 std::vector<float> pcm(512*6,0.f);std::array<uint8_t,8192> bytes{};EncodedPacket p{bytes};
 for(int n=0;n<8;++n){for(int i=0;i<512;++i)pcm[i*6+3]=float(.12*std::sin((n*512+i)*.01));
  require(e->encode({pcm,512},p),"Encode");require(bool(p.size)==(n!=0),"One-frame lookahead contract");}
 int drained=0;while(true){require(e->drain(p),"Drain");if(!p.size)break;require(++drained<=4,"Unbounded drain");}
 require(drained==4,"Missing last input packet or filter tail");require(!e->encode({pcm,512},p),"Encode after EOS");
 e->flush();std::fill(pcm.begin(),pcm.end(),0.f);require(e->encode({pcm,512},p)&&!p.size,"Flush pending reset");
 require(e->encode({pcm,512},p)&&p.size,"Flush silence packet");std::vector<uint8_t> reset(bytes.begin(),bytes.begin()+p.size);
 auto fresh=makeEncoder("dts");require(fresh->open({48000,6,codecSpec("dts").bitrate}),"Fresh open");
 require(fresh->encode({pcm,512},p)&&!p.size,"Fresh pending");require(fresh->encode({pcm,512},p)&&p.size,"Fresh packet");
 require(reset==std::vector<uint8_t>(bytes.begin(),bytes.begin()+p.size),"History leaked across reset");
 auto ac3=makeEncoder("ac3");require(ac3->open({48000,6,640000}),"AC3 open");pcm.resize(1536*6);
 require(ac3->encode({pcm,1536},p)&&p.size,"AC3 acquired unintended lookahead");
 std::cout<<"PASS one-frame lookahead, pending/tail drain, EOS, reset bit identity, immediate AC3\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
