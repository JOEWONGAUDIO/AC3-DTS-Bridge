#include "core/encoder/live_encoder.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <vector>
int main(){using namespace ac3dtsbridge;auto e=makeEncoder("dts");
 if(!e->open({48000,6,1411200}))return 1;
 std::vector<float> pcm(512*6);std::array<uint8_t,8192> bytes{};EncodedPacket p{bytes};std::vector<double> ms;int count=0;
 for(int n=0;n<12000;++n){for(int i=0;i<512;++i)for(int c=0;c<6;++c)
  pcm[i*6+c]=float(.125*std::sin(2*3.141592653589793*(c==3?120:220+c*110)*(n*512+i)/48000));
  auto start=std::chrono::steady_clock::now();if(!e->encode({pcm,512},p))return 2;
  const double t=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
  if(n>=100)ms.push_back(t);if(p.size)++count;
 }
 if(count!=11999)return 3;double sum=0;for(auto v:ms)sum+=v;std::sort(ms.begin(),ms.end());
 std::cout<<"{\"input_frames\":12000,\"output_packets_before_drain\":"<<count<<",\"source_seconds\":128,\"mean_ms\":"<<sum/ms.size()
  <<",\"p50_ms\":"<<ms[size_t(.50*(ms.size()-1))]<<",\"p95_ms\":"<<ms[size_t(.95*(ms.size()-1))]
  <<",\"p99_ms\":"<<ms[size_t(.99*(ms.size()-1))]<<",\"max_ms\":"<<ms.back()<<",\"frame_budget_ms\":10.666666667}\n";
 return 0;
}
