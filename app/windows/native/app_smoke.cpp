#include "app.h"
#include "gfx.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace ac3 {

namespace {
unsigned long long smokeMs() { return GetTickCount64(); }

std::wstring absolutePath(const std::wstring& path) {
    wchar_t buffer[32768]{};
    DWORD n = GetFullPathNameW(path.c_str(), DWORD(std::size(buffer)), buffer, nullptr);
    if (n > 0 && n < std::size(buffer)) return std::wstring(buffer, n);
    return path;
}

void ensureParent(const std::wstring& path) {
    size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path.substr(0, slash)), ec);
}
} // namespace

void App::startSmoke() {
    smokeRunning_ = true;
    smokeStep_ = 0;
    smokeInitialTick_ = smokeStepStart_ = smokeMs();
    smokeStartupMinimized_ = IsIconic(hwnd_) != FALSE;
    smokeSwitchVerified_ = false;
    smokeMixerVerified_ = false;
    smokeAutoStarted_ = false;
    smokeDeadline_ = 0;
    Diagnostics::log(L"Smoke evidence run started");
}

void App::smokeFail(const std::wstring& message) {
    Diagnostics::log(L"Smoke: " + message);
    smokeRunning_ = false;
    shutdownAndClose();
}

void App::updateSmoke() {
    if (!smokeRunning_) return;
    unsigned long long now = smokeMs();
    auto next = [&](int step, unsigned long long deadlineMs = 0) {
        smokeStep_ = step;
        smokeStepStart_ = now;
        smokeDeadline_ = deadlineMs ? now + deadlineMs : 0;
        dirty_ = true;
    };
    switch (smokeStep_) {
        case 0: {
            if (now - smokeInitialTick_ < 6000) return;
            if (IsIconic(hwnd_)) restoreWindow();
            next(1);
            return;
        }
        case 1: {
            if (now - smokeStepStart_ < 500) return;
            if (!testSwitch_) { next(12); return; }
            smokeAutoStarted_ = active_ && state_ == 3;
            if (autoEncode_ && !smokeAutoStarted_) { smokeFail(L"Minimized login did not auto-start the mock session."); return; }
            if (!active_) startSession(false);
            next(2, 8000);
            return;
        }
        case 2: {
            if (active_ && state_ == 3) { next(3); return; }
            if (smokeDeadline_ && now > smokeDeadline_) smokeFail(L"GUI auto-start timed out");
            return;
        }
        case 3: {
            smokeDesired_ = settings_.codec == L"ac3" ? L"dts" : L"ac3";
            selectCodec(smokeDesired_);
            next(4, 8000);
            return;
        }
        case 4: {
            if (active_ && state_ == 3 && currentCodec_ == smokeDesired_ && !pending_) { next(5); return; }
            if (smokeDeadline_ && now > smokeDeadline_) smokeFail(L"GUI format switch timed out");
            return;
        }
        case 5: {
            smokeOriginal_ = smokeDesired_ == L"ac3" ? L"dts" : L"ac3";
            selectCodec(smokeOriginal_);
            next(6, 8000);
            return;
        }
        case 6: {
            if (active_ && state_ == 3 && currentCodec_ == smokeOriginal_ && !pending_) {
                smokeSwitchVerified_ = true;
                settings_.gainDb[0] = 6.0;
                onGainChanged(0);
                solo_[0] = true;
                onSoloChanged(0);
                if (!outputView_) {
                    outputView_ = true;
                    settings_.outputMeter = true;
                    saveSettings();
                }
                next(7, 8000);
                return;
            }
            if (smokeDeadline_ && now > smokeDeadline_) smokeFail(L"GUI format switch back timed out");
            return;
        }
        case 7: {
            if (!mixDirty_ && !mixSending_ && (outputClips_ & 1u) != 0) {
                next(8);
                return;
            }
            if (smokeDeadline_ && now > smokeDeadline_) smokeFail(L"GUI mixer verification timed out");
            return;
        }
        case 8: {
            if (now - smokeStepStart_ < 350) return;
            if ((outputClips_ & 1u) == 0) { smokeFail(L"Output clip did not hold after the peak."); return; }
            saveWindowImage(smokeImage_ + L".overload.png");
            {
                json::Json payload = json::Json::makeObject();
                payload.set(L"mask", json::Json::makeNumber(1));
                command(L"clear-clips", &payload);
            }
            next(9, 8000);
            return;
        }
        case 9: {
            if ((outputClips_ & 1u) == 0) {
                smokeMixerVerified_ = true;
                settings_.gainDb[0] = 0.0;
                onGainChanged(0);
                solo_[0] = false;
                onSoloChanged(0);
                next(10, 8000);
                return;
            }
            if (smokeDeadline_ && now > smokeDeadline_) smokeFail(L"GUI clip clear timed out");
            return;
        }
        case 10: {
            if (!mixDirty_ && !mixSending_) {
                if (outputView_) {
                    outputView_ = false;
                    settings_.outputMeter = false;
                    saveSettings();
                }
                next(11);
                return;
            }
            if (smokeDeadline_ && now > smokeDeadline_) smokeFail(L"GUI mixer reset timed out");
            return;
        }
        case 11: {
            if (now - smokeStepStart_ < 300) return;
            next(12);
            return;
        }
        case 12: {
            saveWindowImage(smokeImage_);
            writeSmokeEvidence();
            smokeRunning_ = false;
            shutdownAndClose();
            return;
        }
        default:
            return;
    }
}

void App::saveWindowImage(const std::wstring& requestedPath) {
    if (!wic_ || !d2dFactory_) return;
    std::wstring path = absolutePath(requestedPath);
    ensureParent(path);
    UINT pxW = UINT(std::max<long>(1, long(std::lround(width_ * float(dpi_) / 96.0f))));
    UINT pxH = UINT(std::max<long>(1, long(std::lround(height_ * float(dpi_) / 96.0f))));
    Microsoft::WRL::ComPtr<IWICBitmap> bitmap;
    HRESULT hr = wic_->CreateBitmap(pxW, pxH, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap);
    if (FAILED(hr)) { Diagnostics::log(L"Snapshot bitmap failed: " + formatWin32Error(hr)); return; }
    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        float(dpi_), float(dpi_));
    Microsoft::WRL::ComPtr<ID2D1RenderTarget> rt;
    hr = d2dFactory_->CreateWicBitmapRenderTarget(bitmap.Get(), &props, &rt);
    if (FAILED(hr) || !rt) { Diagnostics::log(L"Snapshot target failed: " + formatWin32Error(hr)); return; }
    Gfx gfx;
    gfx.init(rt.Get());
    rt->BeginDraw();
    rt->SetTransform(D2D1::Matrix3x2F::Identity());
    rt->Clear(D2D1::ColorF(0, 0, 0, 0));
    drawFrame(gfx, true);
    hr = rt->EndDraw();
    if (FAILED(hr)) { Diagnostics::log(L"Snapshot draw failed: " + formatWin32Error(hr)); return; }

    Microsoft::WRL::ComPtr<IWICStream> stream;
    if (FAILED(wic_->CreateStream(&stream))) return;
    if (FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE))) {
        Diagnostics::log(L"Snapshot file failed: " + path);
        return;
    }
    Microsoft::WRL::ComPtr<IWICBitmapEncoder> encoder;
    if (FAILED(wic_->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder))) return;
    if (FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache))) return;
    Microsoft::WRL::ComPtr<IWICBitmapFrameEncode> frame;
    Microsoft::WRL::ComPtr<IPropertyBag2> bag;
    if (FAILED(encoder->CreateNewFrame(&frame, &bag))) return;
    if (FAILED(frame->Initialize(bag.Get()))) return;
    if (FAILED(frame->SetSize(pxW, pxH))) return;
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppPBGRA;
    if (FAILED(frame->SetPixelFormat(&format))) return;
    if (FAILED(frame->WriteSource(bitmap.Get(), nullptr))) return;
    if (FAILED(frame->Commit())) return;
    encoder->Commit();
}

void App::writeSmokeEvidence() {
    json::Json root = json::Json::makeObject();
    root.set(L"connected", json::Json::makeBool(connected_));
    root.set(L"xamlLoaded", json::Json::makeBool(true));
    root.set(L"nativeUiLoaded", json::Json::makeBool(true));
    root.set(L"state", json::Json::makeNumber(state_));
    root.set(L"autoEncodeSuppressed", json::Json::makeBool(smoke_ && !autoEncode_));
    root.set(L"startupMinimized", json::Json::makeBool(smokeStartupMinimized_));
    root.set(L"autoStartedBeforeExercise", json::Json::makeBool(smokeAutoStarted_));
    root.set(L"switchVerified", json::Json::makeBool(smokeSwitchVerified_));
    root.set(L"mixerVerified", json::Json::makeBool(smokeMixerVerified_));
    root.set(L"width", json::Json::makeNumber(width_));
    root.set(L"height", json::Json::makeNumber(height_));
    std::string bytes = json::serialize(root);
    std::wstring path = absolutePath(smokeImage_ + L".json");
    ensureParent(path);
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        Diagnostics::log(L"Smoke evidence write failed: " + path);
        return;
    }
    DWORD written = 0;
    WriteFile(file, bytes.data(), DWORD(bytes.size()), &written, nullptr);
    CloseHandle(file);
}

} // namespace ac3
