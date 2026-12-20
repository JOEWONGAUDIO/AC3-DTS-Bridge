#include "platform.h"
#include "i18n.h"
#include <windows.h>
#include <bcrypt.h>
#include <sddl.h>
#include <filesystem>
#include <vector>
#include <cstdio>

namespace ac3 {

std::wstring exePath() {
    std::wstring buffer(1024, L'\0');
    for (;;) {
        DWORD n = GetModuleFileNameW(nullptr, buffer.data(), DWORD(buffer.size()));
        if (n == 0) return L"";
        if (n < buffer.size() - 1) { buffer.resize(n); return buffer; }
        buffer.resize(buffer.size() * 2);
    }
}

std::wstring exeDirectory() {
    std::wstring path = exePath();
    size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : path.substr(0, slash);
}

std::wstring dataRoot() {
    wchar_t buffer[32768]{};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, DWORD(std::size(buffer)));
    std::wstring base = (n > 0 && n < std::size(buffer)) ? std::wstring(buffer, n) : L"";
    if (base.empty()) {
        wchar_t temp[32768]{};
        DWORD len = GetTempPathW(DWORD(std::size(temp)), temp);
        base = len ? std::wstring(temp, len) : L".";
    }
    return base + L"\\AC3-DTS Bridge";
}

std::wstring formatWin32Error(unsigned long code) {
    wchar_t* buffer = nullptr;
    DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, code, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT), reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
    std::wstring text = n && buffer ? std::wstring(buffer, n) : i18n::tf(L"错误 {0}", {std::to_wstring(code)});
    if (buffer) LocalFree(buffer);
    while (!text.empty() && (text.back() == L'\r' || text.back() == L'\n' || text.back() == L' ')) text.pop_back();
    return text;
}

std::wstring timestampNow() {
    SYSTEMTIME t{}; GetLocalTime(&t);
    TIME_ZONE_INFORMATION tz{}; DWORD zone = GetTimeZoneInformation(&tz);
    long bias = tz.Bias + (zone == TIME_ZONE_ID_DAYLIGHT ? tz.DaylightBias : (zone == TIME_ZONE_ID_STANDARD ? tz.StandardBias : 0));
    long offsetMinutes = -bias;
    wchar_t sign = offsetMinutes >= 0 ? L'+' : L'-';
    long absMinutes = offsetMinutes >= 0 ? offsetMinutes : -offsetMinutes;
    wchar_t buffer[64]{};
    std::swprintf(buffer, std::size(buffer), L"%04d-%02d-%02d %02d:%02d:%02d.%03d %c%02ld:%02ld",
        t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds,
        sign, absMinutes / 60, absMinutes % 60);
    return buffer;
}

std::wstring Diagnostics::root() { return dataRoot(); }

static void ensureDirectory(const std::wstring& path) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path), ec);
}

void Diagnostics::log(const std::wstring& message) {
    try {
        std::wstring logs = root() + L"\\logs";
        ensureDirectory(logs);
        std::wstring path = logs + L"\\WinUI.log";
        WIN32_FILE_ATTRIBUTE_DATA attr{};
        if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attr)) {
            unsigned long long size = (unsigned long long(attr.nFileSizeHigh) << 32) | attr.nFileSizeLow;
            if (size > 2000000ULL) MoveFileExW(path.c_str(), (path + L".previous").c_str(), MOVEFILE_REPLACE_EXISTING);
        }
        std::string line = json::wideToUtf8(timestampNow() + L" " + message + L"\r\n");
        HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(file, line.data(), DWORD(line.size()), &written, nullptr);
            CloseHandle(file);
        }
    } catch (...) {
    }
}

// ------------------------------- Settings -------------------------------

static bool readJsonNumber(const json::Json& object, const wchar_t* key, double& out, bool& present) {
    const json::Json* value = object.findCI(key);
    if (!value) { present = false; return true; }
    present = true;
    if (!value->isNumber() || !std::isfinite(value->number)) return false;
    out = value->number;
    return true;
}

static bool readJsonBool(const json::Json& object, const wchar_t* key, bool& out) {
    const json::Json* value = object.findCI(key);
    if (!value) return true;
    if (!value->isBool()) return false;
    out = value->boolean;
    return true;
}

static bool readJsonString(const json::Json& object, const wchar_t* key, std::wstring& out) {
    const json::Json* value = object.findCI(key);
    if (!value) return true;
    if (!value->isString()) return false;
    out = value->string;
    return true;
}

Settings Settings::load(const std::wstring& path) {
    Settings s;
    s.filePath = path.empty() ? (dataRoot() + L"\\windows-settings.json") : path;
    HANDLE file = CreateFileW(s.filePath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        DWORD err = GetLastError();
        if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) return s;
        s.writable = false;
        s.loadError = i18n::tf(L"配置无法读取，已保留原文件：{0}", {formatWin32Error(err)});
        return s;
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 || size.QuadPart > 4 * 1024 * 1024) {
        CloseHandle(file);
        s.writable = false;
        s.loadError = i18n::tf(L"配置无法读取，已保留原文件：{0}", {i18n::tr(L"文件过大或无法读取")});
        return s;
    }
    std::string bytes(static_cast<size_t>(size.QuadPart), '\0');
    DWORD read = 0;
    if (!bytes.empty() && (!ReadFile(file, bytes.data(), DWORD(bytes.size()), &read, nullptr) || read != bytes.size())) {
        DWORD err = GetLastError();
        CloseHandle(file);
        s.writable = false;
        s.loadError = i18n::tf(L"配置无法读取，已保留原文件：{0}", {formatWin32Error(err)});
        return s;
    }
    CloseHandle(file);
    if (bytes.size() >= 3 && (unsigned char)bytes[0] == 0xEF && (unsigned char)bytes[1] == 0xBB && (unsigned char)bytes[2] == 0xBF)
        bytes.erase(0, 3);
    try {
        json::Json root = json::parse(bytes);
        if (!root.isObject()) throw std::runtime_error("not an object");
        double schema = 2; bool present = false;
        if (!readJsonNumber(root, L"schemaVersion", schema, present)) throw std::runtime_error("schemaVersion");
        if (!present) schema = 2;
        if (schema != 2) throw std::runtime_error("unsupported schema");
        Settings parsed;
        parsed.schemaVersion = 2;
        parsed.filePath = s.filePath;
        if (!readJsonString(root, L"codec", parsed.codec)) throw std::runtime_error("codec");
        if (!readJsonString(root, L"inputId", parsed.inputId)) throw std::runtime_error("inputId");
        if (!readJsonString(root, L"outputId", parsed.outputId)) throw std::runtime_error("outputId");
        const json::Json* language = root.findCI(L"language");
        if (language && language->isString() && i18n::isValidSetting(language->string)) parsed.language = language->string;
        if (!readJsonBool(root, L"loopback", parsed.loopback)) throw std::runtime_error("loopback");
        if (!readJsonBool(root, L"autoEncode", parsed.autoEncode)) throw std::runtime_error("autoEncode");
        if (!readJsonBool(root, L"minimizeOnLogin", parsed.minimizeOnLogin)) throw std::runtime_error("minimizeOnLogin");
        if (!readJsonBool(root, L"ac3Gaming", parsed.ac3Gaming)) throw std::runtime_error("ac3Gaming");
        if (!readJsonBool(root, L"outputMeter", parsed.outputMeter)) throw std::runtime_error("outputMeter");
        if (!readJsonBool(root, L"reconnect", parsed.reconnect)) throw std::runtime_error("reconnect");
        const json::Json* gain = root.findCI(L"gainDb");
        if (gain) {
            if (!gain->isArray() || gain->array.size() != 6) throw std::runtime_error("gainDb");
            for (int i = 0; i < 6; ++i) {
                if (!gain->array[i].isNumber() || !std::isfinite(gain->array[i].number)) throw std::runtime_error("gainDb");
                parsed.gainDb[i] = gain->array[i].number;
            }
        }
        const json::Json* mapping = root.findCI(L"mapping");
        if (mapping) {
            if (!mapping->isArray() || mapping->array.size() != 6) throw std::runtime_error("mapping");
            for (int i = 0; i < 6; ++i) {
                const auto& value = mapping->array[i];
                if (!value.isNumber() || !std::isfinite(value.number) || std::floor(value.number) != value.number) throw std::runtime_error("mapping");
                parsed.mapping[i] = int(value.number);
            }
        }
        parsed.validate();
        parsed.writable = true;
        return parsed;
    } catch (const std::exception& ex) {
        Settings invalid;
        invalid.filePath = s.filePath;
        invalid.writable = false;
        invalid.loadError = i18n::tf(L"配置无法读取，已保留原文件：{0}", {json::utf8ToWide(ex.what())});
        return invalid;
    }
}

void Settings::validate() const {
    bool mappingValid = true;
    for (int i = 0; i < 6; ++i) {
        if (mapping[i] < 0 || mapping[i] >= 32) mappingValid = false;
        for (int j = 0; j < i; ++j) if (mapping[i] == mapping[j]) mappingValid = false;
    }
    bool gainsValid = true;
    for (double value : gainDb)
        if (!std::isfinite(value) || value < -12.0 || value > 12.0) gainsValid = false;
    if (schemaVersion != 2 || (codec != L"ac3" && codec != L"dts") || !mappingValid || !gainsValid)
        throw AppError(i18n::tr(L"配置版本、编码格式或声道映射无效"));
}

void Settings::save() {
    if (!writable) return;
    validate();
    json::Json root = json::Json::makeObject();
    root.set(L"schemaVersion", json::Json::makeNumber(schemaVersion));
    root.set(L"codec", json::Json::makeString(codec));
    root.set(L"inputId", json::Json::makeString(inputId));
    root.set(L"outputId", json::Json::makeString(outputId));
    root.set(L"language", json::Json::makeString(i18n::normalizeSetting(language)));
    root.set(L"loopback", json::Json::makeBool(loopback));
    root.set(L"autoEncode", json::Json::makeBool(autoEncode));
    root.set(L"minimizeOnLogin", json::Json::makeBool(minimizeOnLogin));
    root.set(L"ac3Gaming", json::Json::makeBool(ac3Gaming));
    json::Json gains = json::Json::makeArray();
    for (double value : gainDb) gains.push(json::Json::makeNumber(value));
    root.set(L"gainDb", std::move(gains));
    root.set(L"outputMeter", json::Json::makeBool(outputMeter));
    root.set(L"reconnect", json::Json::makeBool(reconnect));
    json::Json mappingJson = json::Json::makeArray();
    for (int value : mapping) mappingJson.push(json::Json::makeNumber(value));
    root.set(L"mapping", std::move(mappingJson));

    std::string bytes = json::serialize(root);
    size_t slash = filePath.find_last_of(L"\\/");
    if (slash != std::wstring::npos) ensureDirectory(filePath.substr(0, slash));
    std::wstring temp = filePath + L".tmp";
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) throw AppError(formatWin32Error(GetLastError()));
    DWORD written = 0;
    BOOL ok = WriteFile(file, bytes.data(), DWORD(bytes.size()), &written, nullptr);
    DWORD err = ok ? 0 : GetLastError();
    CloseHandle(file);
    if (!ok || written != bytes.size()) {
        DeleteFileW(temp.c_str());
        throw AppError(formatWin32Error(err));
    }
    if (!MoveFileExW(temp.c_str(), filePath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        err = GetLastError();
        DeleteFileW(temp.c_str());
        throw AppError(formatWin32Error(err));
    }
}

StartupPolicy StartupPolicy::resolve(const Settings& settings, bool login, bool smoke) {
    StartupPolicy policy;
    policy.minimized = !smoke && login && settings.minimizeOnLogin;
    policy.autoEncode = !smoke && (settings.autoEncode || (login && settings.minimizeOnLogin));
    return policy;
}

// ----------------------------- Login startup -----------------------------

static const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t* kRunName = L"AC3-DTS Bridge";

bool LoginStartup::enabled() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_READ, &key) != ERROR_SUCCESS) return false;
    DWORD type = 0, bytes = 0;
    LONG rc = RegQueryValueExW(key, kRunName, nullptr, &type, nullptr, &bytes);
    if (rc != ERROR_SUCCESS || type != REG_SZ || bytes < 2) { RegCloseKey(key); return false; }
    std::vector<wchar_t> data(bytes / sizeof(wchar_t) + 1, L'\0');
    rc = RegQueryValueExW(key, kRunName, nullptr, &type, reinterpret_cast<BYTE*>(data.data()), &bytes);
    RegCloseKey(key);
    if (rc != ERROR_SUCCESS || type != REG_SZ) return false;
    std::wstring value(data.data());
    bool nonEmpty = false;
    for (wchar_t c : value) if (c != L' ' && c != L'\t' && c != L'\r' && c != L'\n') { nonEmpty = true; break; }
    return nonEmpty;
}

void LoginStartup::set(bool enable) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        throw AppError(i18n::tr(L"无法写入当前用户登录启动设置"));
    LONG rc = ERROR_SUCCESS;
    if (enable) {
        std::wstring command = L"\"" + exePath() + L"\" --login";
        rc = RegSetValueExW(key, kRunName, 0, REG_SZ, reinterpret_cast<const BYTE*>(command.c_str()),
            DWORD((command.size() + 1) * sizeof(wchar_t)));
    } else {
        rc = RegDeleteValueW(key, kRunName);
        if (rc == ERROR_FILE_NOT_FOUND) rc = ERROR_SUCCESS;
    }
    RegCloseKey(key);
    if (rc != ERROR_SUCCESS) throw AppError(i18n::tr(L"无法写入当前用户登录启动设置"));
}

// ------------------------------ Pipe client ------------------------------

static std::vector<BYTE> currentUserSid() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) throw AppError(i18n::tr(L"无法取得用户 SID"));
    DWORD bytes = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &bytes);
    std::vector<BYTE> storage(bytes);
    if (!bytes || !GetTokenInformation(token, TokenUser, storage.data(), bytes, &bytes)) {
        CloseHandle(token);
        throw AppError(i18n::tr(L"无法取得用户 SID"));
    }
    CloseHandle(token);
    auto* user = reinterpret_cast<TOKEN_USER*>(storage.data());
    DWORD sidBytes = GetLengthSid(user->User.Sid);
    std::vector<BYTE> sid(sidBytes);
    CopySid(sidBytes, sid.data(), user->User.Sid);
    return sid;
}

std::wstring PipeClient::userKey() {
    static std::wstring cached;
    if (!cached.empty()) return cached;
    auto sid = currentUserSid();
    LPWSTR text = nullptr;
    if (!ConvertSidToStringSidW(sid.data(), &text)) throw AppError(i18n::tr(L"无法取得用户 SID"));
    std::string utf8 = json::wideToUtf8(text);
    LocalFree(text);
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    unsigned char digest[32]{};
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0 ||
        BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) != 0 ||
        BCryptHashData(hash, reinterpret_cast<PUCHAR>(utf8.data()), ULONG(utf8.size()), 0) != 0 ||
        BCryptFinishHash(hash, digest, 32, 0) != 0) {
        if (hash) BCryptDestroyHash(hash);
        if (alg) BCryptCloseAlgorithmProvider(alg, 0);
        throw AppError(i18n::tr(L"无法计算用户标识"));
    }
    BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg, 0);
    const wchar_t* hex = L"0123456789abcdef";
    std::wstring key;
    for (int i = 0; i < 8; ++i) {
        key.push_back(hex[digest[i] >> 4]);
        key.push_back(hex[digest[i] & 0xF]);
    }
    cached = key;
    return cached;
}

std::wstring PipeClient::defaultName() { return L"AC3DTSBridge.windows.v2." + userKey(); }
std::wstring defaultPipeName() { return PipeClient::defaultName(); }

PipeClient::PipeClient(std::wstring pipeName) : name_(pipeName.empty() ? defaultName() : std::move(pipeName)) {}
PipeClient::~PipeClient() { dispose(); }

void PipeClient::setName(const std::wstring& name) {
    if (!started_ && !name.empty()) name_ = name;
}

void PipeClient::start() {
    if (started_) return;
    started_ = true;
    worker_ = std::thread([this] { run(); });
}

void PipeClient::dispose() {
    stop_.store(true, std::memory_order_release);
    waitCv_.notify_all();
    void* raw = handle_.load(std::memory_order_acquire);
    if (raw) CancelIoEx(static_cast<HANDLE>(raw), nullptr);
    if (worker_.joinable()) worker_.join();
    void* leftover = handle_.exchange(nullptr);
    if (leftover) CloseHandle(static_cast<HANDLE>(leftover));
}

void PipeClient::log(const std::wstring& message) {
    if (onLog) onLog(message);
    else Diagnostics::log(message);
}

void PipeClient::postError(const std::wstring& message) {
    log(message);
    if (onError) onError(message);
}

bool PipeClient::openPipe(unsigned long timeoutMs, void*& outHandle) {
    outHandle = nullptr;
    std::wstring path = L"\\\\.\\pipe\\" + name_;
    unsigned long long deadline = GetTickCount64() + timeoutMs;
    for (;;) {
        if (stop_.load()) return false;
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
            FILE_FLAG_OVERLAPPED, nullptr);
        if (h != INVALID_HANDLE_VALUE) { outHandle = h; return true; }
        if (GetTickCount64() >= deadline) return false;
        Sleep(25);
    }
}

void PipeClient::launchEngine() {
    unsigned long long now = GetTickCount64();
    if (lastLaunchTick_ && now - lastLaunchTick_ < 5000) return;
    lastLaunchTick_ = now;
    std::wstring dir = exeDirectory();
    std::wstring engine = dir + L"\\AC3DTSBridgeEngine.exe";
    if (GetFileAttributesW(engine.c_str()) == INVALID_FILE_ATTRIBUTES)
        throw AppError(i18n::tr(L"缺少 AC3DTSBridgeEngine.exe，请使用完整发布目录"));
    std::wstring command = L"\"" + engine + L"\" --serve";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(engine.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
            dir.c_str(), &si, &pi))
        throw AppError(i18n::tf(L"无法启动音频引擎：{0}", {formatWin32Error(GetLastError())}));
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
}

bool PipeClient::verifyServerUser(void* handlePtr) {
    HANDLE pipe = static_cast<HANDLE>(handlePtr);
    ULONG pid = 0;
    if (!GetNamedPipeServerProcessId(pipe, &pid) || pid == 0) throw AppError(i18n::tr(L"无法验证引擎进程"));
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) throw AppError(i18n::tr(L"无法验证引擎进程"));
    HANDLE token = nullptr;
    if (!OpenProcessToken(process, TOKEN_QUERY, &token)) { CloseHandle(process); throw AppError(i18n::tr(L"无法验证引擎用户")); }
    DWORD bytes = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &bytes);
    std::vector<BYTE> storage(bytes);
    bool ok = bytes && GetTokenInformation(token, TokenUser, storage.data(), bytes, &bytes);
    CloseHandle(token);
    CloseHandle(process);
    if (!ok) throw AppError(i18n::tr(L"无法验证引擎用户"));
    auto* serverUser = reinterpret_cast<TOKEN_USER*>(storage.data());
    auto current = currentUserSid();
    if (!EqualSid(serverUser->User.Sid, current.data())) throw AppError(i18n::tr(L"引擎不属于当前用户"));
    return true;
}

bool PipeClient::sendInternal(const std::string& utf8Line) {
    std::lock_guard<std::mutex> guard(writeMutex_);
    HANDLE pipe = static_cast<HANDLE>(handle_.load(std::memory_order_acquire));
    if (!pipe || !connected_.load(std::memory_order_acquire)) throw AppError(i18n::tr(L"引擎未连接"));
    HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!event) throw AppError(i18n::tf(L"引擎写入失败：{0}", {formatWin32Error(GetLastError())}));
    OVERLAPPED ov{};
    ov.hEvent = event;
    BOOL result = WriteFile(pipe, utf8Line.data(), DWORD(utf8Line.size()), nullptr, &ov);
    if (!result && GetLastError() != ERROR_IO_PENDING) {
        DWORD err = GetLastError();
        CloseHandle(event);
        throw AppError(i18n::tf(L"引擎写入失败：{0}", {formatWin32Error(err)}));
    }
    if (!result) {
        DWORD wait = WaitForSingleObject(event, 2000);
        if (wait != WAIT_OBJECT_0) {
            CancelIoEx(pipe, &ov);
            CloseHandle(event);
            throw AppError(i18n::tr(L"引擎写入超时"));
        }
    }
    DWORD written = 0;
    BOOL done = GetOverlappedResult(pipe, &ov, &written, FALSE);
    DWORD err = done ? 0 : GetLastError();
    CloseHandle(event);
    if (!done) throw AppError(i18n::tf(L"引擎写入失败：{0}", {formatWin32Error(err)}));
    if (written != utf8Line.size()) throw AppError(i18n::tr(L"引擎写入不完整"));
    return true;
}

void PipeClient::send(const std::wstring& command, const json::Json* payload) {
    json::Json root = payload && payload->isObject() ? *payload : json::Json::makeObject();
    root.set(L"version", json::Json::makeNumber(2));
    root.set(L"command", json::Json::makeString(command));
    sendInternal(json::serialize(root) + "\n");
}

void PipeClient::run() {
    while (!stop_.load()) {
        HANDLE pipe = nullptr;
        bool wasConnected = false;
        try {
            void* raw = nullptr;
            bool ok = openPipe(800, raw);
            if (!ok) {
                launchEngine();
                ok = openPipe(5000, raw);
                if (!ok) throw AppError(i18n::tr(L"连接引擎超时"));
            }
            pipe = static_cast<HANDLE>(raw);
            if (stop_.load()) { CloseHandle(pipe); pipe = nullptr; break; }
            verifyServerUser(pipe);
            handle_.store(pipe, std::memory_order_release);
            connected_.store(true, std::memory_order_release);
            wasConnected = true;
            if (onConnection) onConnection(true);
            // Handshake requests are serialized with subsequent UI commands by writeMutex_.
            sendInternal("{\"version\":2,\"command\":\"devices\"}\n");
            sendInternal("{\"version\":2,\"command\":\"info\"}\n");

            HANDLE readEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (!readEvent) throw AppError(i18n::tr(L"无法创建读取事件"));
            try {
                std::string line;
                line.reserve(4096);
                char buffer[4096];
                while (!stop_.load() && connected_.load()) {
                    ResetEvent(readEvent);
                    OVERLAPPED ov{};
                    ov.hEvent = readEvent;
                    DWORD count = 0;
                    BOOL result = ReadFile(pipe, buffer, sizeof(buffer), &count, &ov);
                    if (!result) {
                        DWORD err = GetLastError();
                        if (err == ERROR_IO_PENDING) {
                            DWORD wait = WaitForSingleObject(readEvent, 4000);
                            if (wait != WAIT_OBJECT_0) {
                                CancelIoEx(pipe, &ov);
                                GetOverlappedResult(pipe, &ov, &count, TRUE);
                                if (stop_.load()) break;
                                throw AppError(i18n::tr(L"等待引擎响应超时"));
                            }
                            if (!GetOverlappedResult(pipe, &ov, &count, FALSE)) {
                                DWORD readErr = GetLastError();
                                if (stop_.load() || readErr == ERROR_OPERATION_ABORTED || readErr == ERROR_BROKEN_PIPE) break;
                                throw AppError(i18n::tr(L"引擎已断开"));
                            }
                        } else {
                            if (stop_.load() || err == ERROR_OPERATION_ABORTED || err == ERROR_BROKEN_PIPE) break;
                            throw AppError(i18n::tf(L"读取引擎失败：{0}", {formatWin32Error(err)}));
                        }
                    }
                    if (count == 0) { if (stop_.load()) break; throw AppError(i18n::tr(L"引擎已断开")); }
                    for (DWORD i = 0; i < count; ++i) {
                        char c = buffer[i];
                        if (c == '\n') {
                            if (!line.empty() && line.back() == '\r') line.pop_back();
                            json::Json message;
                            try {
                                message = json::parse(line);
                            } catch (const std::exception& ex) {
                                throw AppError(i18n::tf(L"引擎响应无法解析：{0}", {json::utf8ToWide(ex.what())}));
                            }
                            line.clear();
                            const json::Json* version = message.find(L"version");
                            if (!message.isObject() || !version || !version->isNumber() || version->number != 2)
                                throw AppError(i18n::tr(L"引擎协议不兼容"));
                            if (onMessage) onMessage(message);
                        } else {
                            if (line.size() >= 65536) throw AppError(i18n::tr(L"引擎消息过大"));
                            line.push_back(c);
                        }
                    }
                }
            } catch (...) {
                CloseHandle(readEvent);
                throw;
            }
            CloseHandle(readEvent);
        } catch (const AppError& ex) {
            if (!stop_.load()) postError(ex.message());
        } catch (const std::exception& ex) {
            if (!stop_.load()) postError(json::utf8ToWide(ex.what()));
        }
        connected_.store(false, std::memory_order_release);
        void* old = handle_.exchange(nullptr);
        if (old) CloseHandle(static_cast<HANDLE>(old));
        if (pipe && pipe != old) CloseHandle(pipe);
        if (onConnection) onConnection(false);
        if (stop_.load()) break;
        std::unique_lock<std::mutex> lock(waitMutex_);
        waitCv_.wait_for(lock, std::chrono::seconds(1), [this] { return stop_.load(); });
    }
}

} // namespace ac3
