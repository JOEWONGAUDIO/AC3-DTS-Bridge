#include "app.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace ac3 {

namespace {
unsigned long long clockMs() { return GetTickCount64(); }

Endpoint parseEndpoint(const json::Json& node) {
    Endpoint e;
    if (!node.isObject()) return e;
    e.id = node.getString(L"id");
    e.name = node.getString(L"name");
    e.problem = node.getString(L"problem");
    e.channels = int(node.getNumber(L"channels"));
    e.rate = int(node.getNumber(L"rate"));
    e.loopback = node.getBool(L"loopback");
    e.ac3 = node.getBool(L"ac3");
    e.dts = node.getBool(L"dts");
    const json::Json* mapping = node.find(L"mapping");
    if (mapping && mapping->isArray() && mapping->array.size() == 6) {
        for (int i = 0; i < 6; ++i)
            if (mapping->array[i].isNumber()) e.mapping[i] = int(mapping->array[i].number);
    }
    return e;
}
} // namespace

void App::handleUiEvent(UiEvent* event) {
    if (!event || shuttingDown_) return;
    if (event->type == UiEvent::Type::Connection) {
        onConnection(event->connected);
    } else if (event->type == UiEvent::Type::Error) {
        onError(event->error);
    } else {
        try {
            onMessage(event->message);
        } catch (const std::exception& ex) {
            syncing_ = false;
            std::wstring text = json::utf8ToWide(ex.what());
            Diagnostics::log(L"Engine message: " + text);
            showError(i18n::tf(L"引擎响应无法解析：{0}", {text}));
        }
    }
    dirty_ = true;
    if (graphicsReady_ && hwnd_ && !shuttingDown_) render();
}

void App::onConnection(bool value) {
    if (shuttingDown_) return;
    connected_ = value;
    if (!value) {
        if (stopping_) finishStop(false, i18n::tr(L"引擎已断开，无法切换编码格式"));
        active_ = false;
        pending_ = false;
        mixInitialized_ = false;
        for (int i = 0; i < 6; ++i) { target_[i] = -60; outputTarget_[i] = -60; }
    }
    dirty_ = true;
}

void App::onError(const std::wstring& message) {
    showError(message);
}

void App::onMessage(const json::Json& message) {
    if (shuttingDown_) return;
    const json::Json* type = message.find(L"type");
    if (type && type->isString()) {
        if (type->string == L"devices") {
            const json::Json* inputs = message.find(L"inputs");
            const json::Json* outputs = message.find(L"outputs");
            std::vector<Endpoint> newInputs, newOutputs;
            if (inputs && inputs->isArray()) for (const auto& node : inputs->array) newInputs.push_back(parseEndpoint(node));
            if (outputs && outputs->isArray()) for (const auto& node : outputs->array) newOutputs.push_back(parseEndpoint(node));
            syncing_ = true;
            inputs_ = std::move(newInputs);
            outputs_ = std::move(newOutputs);
            selectedInput_ = -1;
            selectedOutput_ = -1;
            for (int i = 0; i < int(inputs_.size()); ++i)
                if (inputs_[i].id == settings_.inputId && inputs_[i].loopback == settings_.loopback) { selectedInput_ = i; break; }
            for (int i = 0; i < int(outputs_.size()); ++i)
                if (outputs_[i].id == settings_.outputId) { selectedOutput_ = i; break; }
            syncing_ = false;
            if (!settings_.inputId.empty() && selectedInput_ < 0) showError(i18n::tr(L"保存的输入设备当前不可用，请重新选择；不会自动切换设备。"));
            if (!settings_.outputId.empty() && selectedOutput_ < 0) showError(i18n::tr(L"保存的输出设备当前不可用，请重新选择。"));
        } else if (type->string == L"info") {
            engineInfo_ = json::utf8ToWide(json::serialize(message));
            const json::Json* version = message.find(L"ac3GameQueueVersion");
            engineSupportsAc3Game_ = version && version->isNumber() && version->number >= 1;
            Diagnostics::log(L"Engine runtime: " + engineInfo_);
        }
        return;
    }
    const json::Json* stateNode = message.find(L"state");
    if (stateNode) {
        if (!stateNode->isNumber()) throw std::runtime_error("state must be a number");
        runtimeStats_ = json::utf8ToWide(json::serialize(message));
        lastStateTick_ = clockMs();
        state_ = int(stateNode->number);
        active_ = message.getBool(L"active");
        const json::Json* delay = message.find(L"latencyMs");
        latencyMs_ = (delay && delay->isNumber() && std::isfinite(delay->number) && delay->number >= 0) ? delay->number : -1.0;
        ac3GamingRequested_ = message.getBool(L"ac3GamingRequested");
        ac3GamingActive_ = message.getBool(L"ac3GamingActive");
        bool stoppedNow = stopping_ && !active_;
        mode_ = message.getString(L"mode");
        const json::Json* codecProp = message.find(L"codec");
        if (codecProp && codecProp->isString() && (codecProp->string == L"ac3" || codecProp->string == L"dts")) {
            currentCodec_ = codecProp->string;
            if (active_ && mode_ == L"start" && !transitioning_) settings_.codec = currentCodec_;
        }
        dtsAvailable_ = message.getBool(L"dtsAvailable");
        ac3Available_ = message.getBool(L"ac3Available");
        const json::Json* peaks = message.find(L"peaks");
        if (peaks && peaks->isArray() && peaks->array.size() == 6) {
            for (int i = 0; i < 6; ++i)
                if (peaks->array[i].isNumber()) target_[i] = peaks->array[i].number;
        }
        const json::Json* outputPeaks = message.find(L"outputPeaks");
        if (outputPeaks && outputPeaks->isArray() && outputPeaks->array.size() == 6) {
            for (int i = 0; i < 6; ++i)
                if (outputPeaks->array[i].isNumber()) outputTarget_[i] = outputPeaks->array[i].number;
        }
        const json::Json* clips = message.find(L"outputClips");
        if (clips && clips->isNumber() && clips->number >= 0) outputClips_ = unsigned(clips->number);
        if (!mixInitialized_) {
            const json::Json* gains = message.find(L"gainDb");
            bool validGains = gains && gains->isArray() && gains->array.size() == 6;
            if (validGains) for (int i = 0; i < 6; ++i) if (!gains->array[i].isNumber() || !std::isfinite(gains->array[i].number)) validGains = false;
            if (active_ && validGains) {
                for (int i = 0; i < 6; ++i) settings_.gainDb[i] = gains->array[i].number;
                const json::Json* solo = message.find(L"soloMask");
                soloMask_ = (solo && solo->isNumber() && solo->number >= 0) ? unsigned(solo->number) : 0u;
                for (int i = 0; i < 6; ++i) solo_[i] = (soloMask_ & (1u << i)) != 0;
            } else {
                mixDirty_ = true;
            }
            mixInitialized_ = true;
        }
        if (active_ || state_ == 4) pending_ = false;
        if (active_) autoAttempted_ = true;
        std::wstring error = message.getString(L"error");
        if (!error.empty()) showError(error);
        if (stoppedNow) finishStop(true, L"");
    } else if (const json::Json* error = message.find(L"error")) {
        pending_ = false;
        showError(error->isString() && !error->string.empty() ? error->string : std::wstring(i18n::tr(L"引擎请求失败")));
    }
    if (autoEncode_ && !autoAttempted_ && canStart()) {
        autoAttempted_ = true;
        autoStartTick_ = clockMs();
        autoLowLatencyRetry_ = false;
        autoLowLatencyRetryPending_ = false;
        startSession(false);
    }
}

bool App::canUseCodec(const std::wstring& codec) const {
    if (!connected_ || selectedInput_ < 0 || selectedInput_ >= int(inputs_.size())) return false;
    if (selectedOutput_ < 0 || selectedOutput_ >= int(outputs_.size())) return false;
    const Endpoint& input = inputs_[selectedInput_];
    const Endpoint& output = outputs_[selectedOutput_];
    if (input.rate != 48000 || input.channels < 6 || !input.problem.empty()) return false;
    if (input.loopback && input.id == output.id) return false;
    for (int i = 0; i < 6; ++i) if (settings_.mapping[i] >= input.channels || settings_.mapping[i] < 0) return false;
    if (codec == L"ac3") return ac3Available_ && output.ac3;
    return dtsAvailable_ && output.dts;
}

bool App::canStart() const {
    if (active_ || pending_ || transitioning_) return false;
    if (!canUseCodec(settings_.codec)) return false;
    if (settings_.ac3Gaming && engineInfo_.empty()) return false;
    return true;
}

void App::showError(const std::wstring& message) {
    if (shuttingDown_ || message == lastError_) return;
    lastError_ = message;
    errorVisible_ = true;
    dirty_ = true;
}

void App::saveSettings() {
    try {
        settings_.save();
    } catch (const AppError& ex) {
        showError(i18n::tf(L"保存设置失败：{0}", {ex.message()}));
    } catch (const std::exception& ex) {
        showError(i18n::tf(L"保存设置失败：{0}", {json::utf8ToWide(ex.what())}));
    }
}

void App::command(const std::wstring& name, const json::Json* payload) {
    try {
        pipe_.send(name, payload);
    } catch (const AppError& ex) {
        pending_ = false;
        showError(ex.message());
        dirty_ = true;
    } catch (const std::exception& ex) {
        pending_ = false;
        showError(json::utf8ToWide(ex.what()));
        dirty_ = true;
    }
}

void App::sendMixer() {
    if (mixSending_) return;
    mixDirty_ = false;
    mixSending_ = true;
    try {
        json::Json payload = json::Json::makeObject();
        json::Json gains = json::Json::makeArray();
        for (int i = 0; i < 6; ++i) gains.push(json::Json::makeNumber(settings_.gainDb[i]));
        payload.set(L"gainDb", std::move(gains));
        payload.set(L"soloMask", json::Json::makeNumber(soloMask_));
        pipe_.send(L"mix", &payload);
    } catch (const AppError& ex) {
        showError(i18n::tf(L"声道控制失败：{0}", {ex.message()}));
    } catch (const std::exception& ex) {
        showError(i18n::tf(L"声道控制失败：{0}", {json::utf8ToWide(ex.what())}));
    }
    mixSending_ = false;
}

void App::startSession(bool monitor) {
    if (selectedInput_ < 0 || selectedInput_ >= int(inputs_.size())) return;
    if (!monitor && !canStart()) return;
    if (!monitor && settings_.ac3Gaming && !engineSupportsAc3Game_) {
        showError(i18n::tr(L"当前引擎不支持低延迟档，请从系统托盘退出旧版，再重新启动新版程序。"));
        return;
    }
    lastError_.clear();
    pending_ = true;
    requestedAt_ = clockMs();
    dirty_ = true;
    sendMixer();
    const Endpoint& input = inputs_[selectedInput_];
    json::Json payload = json::Json::makeObject();
    payload.set(L"inputId", json::Json::makeString(input.id));
    payload.set(L"outputId", json::Json::makeString(selectedOutput_ >= 0 && selectedOutput_ < int(outputs_.size()) ? outputs_[selectedOutput_].id : L""));
    payload.set(L"loopback", json::Json::makeBool(input.loopback));
    payload.set(L"codec", json::Json::makeString(settings_.codec));
    json::Json mapping = json::Json::makeArray();
    for (int i = 0; i < 6; ++i) mapping.push(json::Json::makeNumber(settings_.mapping[i]));
    payload.set(L"mapping", std::move(mapping));
    payload.set(L"reconnect", json::Json::makeBool(settings_.reconnect));
    payload.set(L"ac3Gaming", json::Json::makeBool(settings_.ac3Gaming));
    command(monitor ? L"monitor" : L"start", &payload);
}

void App::finishStop(bool ok, const std::wstring& error) {
    stopping_ = false;
    bool forCodec = stopForCodec_;
    bool resume = stopResume_;
    std::wstring targetCodec = stopCodec_;
    stopForCodec_ = false;
    stopResume_ = false;
    if (forCodec) {
        if (ok) {
            settings_.codec = targetCodec;
            saveSettings();
            transitioning_ = false;
            pending_ = false;
            startSession(false);
        } else {
            pending_ = false;
            showError(i18n::tf(L"切换格式失败：{0}", {error}));
            transitioning_ = false;
            dirty_ = true;
        }
    } else {
        transitioning_ = false;
        pending_ = false;
        if (ok) {
            if (resume) startSession(false);
            else dirty_ = true;
        } else {
            pending_ = false;
            showError(error);
            dirty_ = true;
        }
    }
}

void App::selectCodec(const std::wstring& codec) {
    if (codec == settings_.codec || transitioning_ || pending_) return;
    autoAttempted_ = true;
    if (!active_) {
        settings_.codec = codec;
        saveSettings();
        dirty_ = true;
        return;
    }
    if (mode_ != L"start" || !canUseCodec(codec)) {
        showError(i18n::tr(L"当前输出设备不支持所选格式"));
        return;
    }
    transitioning_ = true;
    pending_ = true;
    stopping_ = true;
    stopForCodec_ = true;
    stopResume_ = false;
    stopCodec_ = codec;
    stopDeadline_ = clockMs() + 8000;
    dirty_ = true;
    try {
        pipe_.send(L"stop");
    } catch (const AppError& ex) {
        stopping_ = false;
        transitioning_ = false;
        pending_ = false;
        showError(i18n::tf(L"切换格式失败：{0}", {ex.message()}));
    } catch (const std::exception& ex) {
        stopping_ = false;
        transitioning_ = false;
        pending_ = false;
        showError(i18n::tf(L"切换格式失败：{0}", {json::utf8ToWide(ex.what())}));
    }
}

void App::toggleStart() {
    if (syncing_ || transitioning_ || pending_) return;
    autoAttempted_ = true;
    if (!active_) { startSession(false); return; }
    bool resume = mode_ == L"monitor";
    transitioning_ = true;
    pending_ = true;
    stopping_ = true;
    stopForCodec_ = false;
    stopResume_ = resume;
    stopDeadline_ = clockMs() + 8000;
    dirty_ = true;
    try {
        pipe_.send(L"stop");
    } catch (const AppError& ex) {
        pending_ = false;
        stopping_ = false;
        transitioning_ = false;
        if (resume) pending_ = false;
        showError(ex.message());
        dirty_ = true;
    }
}

void App::toggleMonitor() {
    if (active_) command(L"stop");
    else startSession(true);
}

void App::onGainChanged(int channel) {
    if (channel < 0 || channel >= 6) return;
    mixDirty_ = true;
    mixSavePending_ = true;
    mixChangedAt_ = clockMs();
    dirty_ = true;
}

void App::onSoloChanged(int channel) {
    if (channel < 0 || channel >= 6) return;
    if (solo_[channel]) {
        for (int i = 0; i < 6; ++i) if (i != channel) solo_[i] = false;
    }
    soloMask_ = 0;
    for (int i = 0; i < 6; ++i) if (solo_[i]) soloMask_ |= 1u << i;
    mixDirty_ = true;
    dirty_ = true;
}

void App::clearOutputClip(int channel) {
    if (channel < 0 || channel >= 6) return;
    json::Json payload = json::Json::makeObject();
    payload.set(L"mask", json::Json::makeNumber(double(1u << channel)));
    command(L"clear-clips", &payload);
}

void App::selectInput(int index) {
    if (syncing_ || index < 0 || index >= int(inputs_.size())) return;
    const Endpoint& input = inputs_[index];
    selectedInput_ = index;
    autoAttempted_ = true;
    settings_.inputId = input.id;
    settings_.loopback = input.loopback;
    bool mappingValid = true;
    for (int i = 0; i < 6; ++i) {
        if (input.mapping[i] < 0) mappingValid = false;
        for (int j = 0; j < i; ++j) if (input.mapping[i] == input.mapping[j]) mappingValid = false;
    }
    if (mappingValid) settings_.mapping = input.mapping;
    saveSettings();
    dirty_ = true;
}

void App::selectOutput(int index) {
    if (syncing_ || index < 0 || index >= int(outputs_.size())) return;
    selectedOutput_ = index;
    autoAttempted_ = true;
    settings_.outputId = outputs_[index].id;
    saveSettings();
    dirty_ = true;
}

void App::copyDiagnostics() {
    OSVERSIONINFOW vi{};
    vi.dwOSVersionInfoSize = sizeof(vi);
#pragma warning(push)
#pragma warning(disable : 4996)
    GetVersionExW(&vi);
#pragma warning(pop)
    wchar_t osText[128]{};
    std::swprintf(osText, std::size(osText), L"Microsoft Windows NT %lu.%lu.%lu.0",
        vi.dwMajorVersion, vi.dwMinorVersion, vi.dwBuildNumber);
    std::wstring text = L"AC3-DTS Bridge Windows " BRIDGE_VERSION L" C2\n" + std::wstring(osText) +
        L"\nState=" + std::to_wstring(state_) + L"; connected=" + (connected_ ? L"true" : L"false") +
        L"; input=" + settings_.inputId + L"; output=" + settings_.outputId + L"\n" + engineInfo_ + L"\n" + runtimeStats_;
    if (!OpenClipboard(hwnd_)) return;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (memory) {
        void* target = GlobalLock(memory);
        if (target) { std::memcpy(target, text.c_str(), bytes); GlobalUnlock(memory); }
        if (!SetClipboardData(CF_UNICODETEXT, memory)) GlobalFree(memory);
    }
    CloseClipboard();
}

void App::openPath(const std::wstring& path) {
    auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
    if (result <= 32) Diagnostics::log(L"Open path failed: " + path);
}

} // namespace ac3
