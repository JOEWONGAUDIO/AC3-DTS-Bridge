#pragma once
// Native Windows platform helpers for the rewritten GUI: settings persistence,
// login startup, diagnostics logging and the per-user engine pipe client.
#include "json.h"
#include <array>
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>

namespace ac3 {

class AppError : public std::runtime_error {
public:
    explicit AppError(const std::wstring& message)
        : std::runtime_error(json::wideToUtf8(message)), wide(message) {}
    const std::wstring& message() const { return wide; }
private:
    std::wstring wide;
};

std::wstring exeDirectory();
std::wstring exePath();
std::wstring dataRoot();
std::wstring formatWin32Error(unsigned long code);
std::wstring timestampNow();
std::wstring defaultPipeName();

struct Diagnostics {
    static std::wstring root();
    static void log(const std::wstring& message);
};

struct Settings {
    int schemaVersion = 2;
    std::wstring codec = L"ac3";
    std::wstring inputId;
    std::wstring outputId;
    bool loopback = false;
    bool autoEncode = false;
    bool minimizeOnLogin = false;
    bool ac3Gaming = false;
    std::array<double, 6> gainDb{0, 0, 0, 0, 0, 0};
    bool outputMeter = false;
    bool reconnect = true;
    std::array<int, 6> mapping{0, 1, 2, 3, 4, 5};
    std::wstring language = L"system";
    bool writable = true;
    std::wstring loadError;
    std::wstring filePath;

    static Settings load(const std::wstring& path = L"");
    void validate() const;
    void save();
};

struct StartupPolicy {
    bool minimized = false;
    bool autoEncode = false;
    static StartupPolicy resolve(const Settings& settings, bool login, bool smoke);
};

struct LoginStartup {
    static bool enabled();
    static void set(bool enable);
};

// Thread-safe named-pipe client. Callbacks are invoked on the worker thread.
class PipeClient {
public:
    explicit PipeClient(std::wstring pipeName = L"");
    ~PipeClient();
    PipeClient(const PipeClient&) = delete;
    PipeClient& operator=(const PipeClient&) = delete;

    void setName(const std::wstring& name);
    void start();
    void send(const std::wstring& command, const json::Json* payload = nullptr);
    void dispose();
    bool connected() const { return connected_.load(std::memory_order_acquire); }
    static std::wstring userKey();
    static std::wstring defaultName();

    std::function<void(const json::Json&)> onMessage;
    std::function<void(bool)> onConnection;
    std::function<void(const std::wstring&)> onError;
    std::function<void(const std::wstring&)> onLog;

private:
    bool openPipe(unsigned long timeoutMs, void*& outHandle);
    void launchEngine();
    bool verifyServerUser(void* handle);
    void run();
    bool sendInternal(const std::string& utf8Line);
    void postError(const std::wstring& message);
    void log(const std::wstring& message);

    std::wstring name_;
    std::thread worker_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> connected_{false};
    std::atomic<void*> handle_{nullptr};
    std::mutex writeMutex_;
    std::mutex waitMutex_;
    std::condition_variable waitCv_;
    unsigned long long lastLaunchTick_ = 0;
    bool started_ = false;
};

} // namespace ac3
