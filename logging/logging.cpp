#include <stdexcept>
#include <chrono>
#include "logging.h"
#include "config/config.h"
#include <QDir>
#include <spdlog/spdlog.h>
#include <spdlog/async.h>
#include <spdlog/sinks/rotating_file_sink.h>
namespace ac3dtsbridge {
void initializeLogging(const char* fileName) {
 auto dir=QDir(dataDirectory()).filePath("logs");
 if(!QDir().mkpath(dir)) throw std::runtime_error("Cannot create log directory");
 spdlog::init_thread_pool(8192,1);
 auto logger=spdlog::rotating_logger_mt<spdlog::async_factory>("bridge",QDir(dir).filePath(fileName).toStdString(),5*1024*1024,3);
 spdlog::set_default_logger(logger);
 spdlog::flush_every(std::chrono::seconds(2));
}
}
