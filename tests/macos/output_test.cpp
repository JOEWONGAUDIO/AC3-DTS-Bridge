#include "platform/macos/output/transaction.h"
#include "platform/macos/output/carrier_cursor.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace ac3dtsbridge::macos;
void require(bool ok) {if(!ok) throw std::runtime_error("Output lifecycle/carrier test failed");}
struct Fake:OutputOperations {
 std::vector<std::string> calls; std::string fail; bool detachFailure=false; bool owned=false,changed=false,created=false,running=false;
 void step(const char* s) {calls.emplace_back(s); if(fail==s) throw std::runtime_error(s);}
 void prepare() override {step("prepare");} void acquire() override {owned=true; step("acquire");}
 void configure() override {changed=true; step("configure");} void createIo() override {created=true; step("create");}
 void start() override {running=true; step("start");} void wait() override {step("wait");}
 void stop() override {running=false; step("stop");}
 void destroyIo() override {step("destroy"); if(detachFailure) throw std::runtime_error("detach"); created=false; running=false;}
 void restore() override {step("restore"); changed=false;} void release() override {step("release"); owned=false;}
 bool called(const char* s) {return std::find(calls.begin(),calls.end(),s)!=calls.end();}
};
int main() {
 Fake success; require(runOutputTransaction(success).ok());
 require(success.calls==std::vector<std::string>{"prepare","acquire","configure","create","start","wait","stop","destroy","restore","release"});
 for(auto point:{"prepare","acquire","configure","create","start","wait","stop","destroy","restore","release"}) {
  Fake f; f.fail=point; auto r=runOutputTransaction(f); require(!r.ok());
  if(f.fail!="destroy" && f.fail!="restore" && f.fail!="release") require(!f.owned && !f.changed && !f.created && !f.running);
  if(f.fail=="prepare") require(f.calls.size()==1);
  else if(f.fail=="acquire") {require(f.called("release")); require(!f.called("restore"));}
  else if(f.fail=="destroy") {require(!f.called("restore") && !f.called("release")); require(!r.cleanupErrors.empty());}
  else {
   require(f.called("restore") && f.called("release"));
   if(f.fail=="start" || f.fail=="wait" || f.fail=="stop") require(f.called("stop") && f.called("destroy"));
  }
 }
 Fake doubleFail; doubleFail.fail="wait"; doubleFail.detachFailure=true;
 auto failed=runOutputTransaction(doubleFail); require(!failed.error.empty() && !failed.cleanupErrors.empty());
 require(!doubleFail.called("restore") && !doubleFail.called("release"));
 std::vector<uint8_t> program(6144*2),silence(6144);
 for(std::size_t i=0;i<program.size();++i) program[i]=uint8_t(i%251);
 for(std::size_t i=0;i<silence.size();++i) silence[i]=uint8_t((i+7)%239);
 for(bool swap:{false,true}) {
  CarrierCursor cursor(program,silence,swap); std::vector<uint8_t> observed;
  for(int size:{4,2048,4096,12288,32768}) {
   std::vector<uint8_t> out(size); require(cursor.fill(out)); observed.insert(observed.end(),out.begin(),out.end());
  }
  require(cursor.complete());
  for(std::size_t i=0;i<observed.size();++i) {
   auto sourceIndex=swap?(i^std::size_t(1)):i;
   auto expected=sourceIndex<program.size()?program[sourceIndex]:silence[(sourceIndex-program.size())%silence.size()];
   require(observed[i]==expected);
  }
 }
 CarrierCursor invalid(program,silence,false); std::array<uint8_t,3> bad{1,2,3};
 require(!invalid.fill(bad)); require(bad==std::array<uint8_t,3>{1,2,3}); require(!invalid.complete());
 CarrierCursor empty({},silence,false); std::array<uint8_t,4> four{}; require(!empty.fill(four));
 std::cout << "PASS: partial-failure rollback, detach failure, endian conversion, arbitrary IO boundaries and encoded silence continuation\n";
}
