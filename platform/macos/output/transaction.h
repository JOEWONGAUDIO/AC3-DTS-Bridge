#pragma once
#include <string>
#include <vector>
namespace ac3dtsbridge::macos {
// Control-plane abstraction: permits real failure-injection tests without changing devices.
struct OutputOperations {
 virtual ~OutputOperations()=default;
 virtual void prepare()=0;
 virtual void acquire()=0;
 virtual void configure()=0;
 virtual void createIo()=0;
 virtual void start()=0;
 virtual void wait()=0;
 virtual void stop()=0;
 virtual void destroyIo()=0;
 virtual void restore()=0;
 virtual void release()=0;
};
struct OutputResult {
 bool submitted=false;
 std::string error;
 std::vector<std::string> cleanupErrors;
 bool ok() const {return submitted && error.empty() && cleanupErrors.empty();}
};
OutputResult runOutputTransaction(OutputOperations& operations);
}
