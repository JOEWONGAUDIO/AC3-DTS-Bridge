#include "transaction.h"
#include <exception>
namespace ac3dtsbridge::macos {
OutputResult runOutputTransaction(OutputOperations& o) {
 OutputResult result;
 bool acquireAttempted=false, changed=false, ioAttempted=false, startAttempted=false;
 try {
  o.prepare();
  acquireAttempted=true; o.acquire();
  changed=true; o.configure(); // Mark BEFORE a setter: failure may follow a partial/asynchronous change.
  ioAttempted=true; o.createIo();
  startAttempted=true; o.start();
  o.wait(); result.submitted=true;
 } catch(const std::exception& e) {result.error=e.what();}
 catch(...) {result.error="Unknown output error";}
 auto cleanup=[&](const char* context,auto operation) {
  try {operation(); return true;}
  catch(const std::exception& e) {result.cleanupErrors.push_back(std::string(context)+": "+e.what());}
  catch(...) {result.cleanupErrors.push_back(std::string(context)+": unknown error");}
  return false;
 };
 if(startAttempted) cleanup("Stop IO",[&]{o.stop();});
 bool detached=!ioAttempted || cleanup("Destroy IO",[&]{o.destroyIo();});
 // Never restore formats or release exclusivity with an IO callback still registered.
 if(detached) {
  if(changed) cleanup("Restore formats",[&]{o.restore();});
  if(acquireAttempted) cleanup("Release ownership",[&]{o.release();});
 } else result.cleanupErrors.push_back("IO not detached; formats/ownership retained until process termination");
 return result;
}
}
