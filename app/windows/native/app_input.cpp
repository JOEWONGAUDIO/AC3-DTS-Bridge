#include "app.h"
#include "gfx.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwctype>
#include <filesystem>

namespace ac3 {

namespace {
unsigned long long tickMs() { return GetTickCount64(); }

bool parseIntStrict(const std::wstring& text, int& value) {
    if (text.empty() || text.size() > 2) return false;
    int v = 0;
    for (wchar_t ch : text) {
        if (ch < L'0' || ch > L'9') return false;
        v = v * 10 + int(ch - L'0');
    }
    value = v;
    return true;
}
} // namespace

int App::controlAt(float x, float y) const {
    if (settingsOpen_) {
        if (inside(dlgClose_, x, y)) return C_DlgClose;
        if (inside(dlgSave_, x, y)) return C_DlgSave;
        if (inside(dlgCancel_, x, y)) return C_DlgCancel;
        if (inside(dlgScrollThumb_, x, y) && dlgScrollVisible_) return C_DlgScroll;
        if (inside(dlgScrollTrack_, x - 4, y) && dlgScrollVisible_) return C_DlgScroll;
        if (!inside(dlgBody_, x, y)) return -1;
        for (const SettingItem& item : settingsItems_) {
            const D2D1_RECT_F& r = item.rect;
            if (item.kind == 2) {
                D2D1_RECT_F sw = makeRect(r.left, r.bottom - 20.0f, 40.0f, 20.0f);
                if (inside(sw, x, y)) return C_DlgToggle0 + item.index;
            } else if (item.kind == 3) {
                if (inside(r, x, y)) return C_DlgButton0 + item.index;
            } else if (item.kind == 4) {
                D2D1_RECT_F field = makeRect(r.left, r.bottom - 32.0f, r.right - r.left, 32.0f);
                if (inside(field, x, y)) return C_DlgNum0 + item.index;
            } else if (item.kind == 7) {
                if (inside(r, x, y)) return C_DlgLanguage;
            }
        }
        return -1;
    }
    if (openCombo_ >= 0) return -1;
    if (inside(minBtn_, x, y)) return C_Min;
    if (inside(maxBtn_, x, y)) return C_Max;
    if (inside(closeBtn_, x, y)) return C_Close;
    if (y < 36.0f) return -1;
    if (inside(settingsBtn_, x, y)) return C_Settings;
    if (inside(statePill_, x, y)) return C_StatePill;
    if (inside(ac3Btn_, x, y)) return C_Ac3;
    if (inside(dtsBtn_, x, y)) return C_Dts;
    if (inside(refreshBtn_, x, y)) return C_Refresh;
    if (inside(vbcLink_, x, y)) return C_VbcLink;
    if (inside(inputCombo_, x, y)) return C_InputCombo;
    if (inside(outputCombo_, x, y)) return C_OutputCombo;
    if (inside(monitorBtn_, x, y)) return C_Monitor;
    if (inside(meterViewBtn_, x, y)) return C_MeterView;
    if (inside(startBtn_, x, y)) return C_Start;
    if (errorVisible_ && inside(errorClose_, x, y)) return C_ErrorClose;
    if (inside(makeRect(meterCard_.left + 22.0f, meterCard_.top + 22.0f,
            std::max(30.0f, meterViewBtn_.left - 8.0f - (meterCard_.left + 22.0f)), 28.0f), x, y)) return C_MeterTitle;
    for (int i = 0; i < 6; ++i) {
        if (controlEnabled(C_Clip0 + i) && inside(clipRect_[i], x, y)) return C_Clip0 + i;
        if (inside(trackRect_[i], x, y)) return C_Fader0 + i;
        if (inside(soloRect_[i], x, y)) return C_Solo0 + i;
    }
    if (scrollbarVisible_ && inside(makeRect(scrollTrack_.left - 4.0f, scrollTrack_.top, 14.0f, scrollTrack_.bottom - scrollTrack_.top), x, y))
        return C_MainScroll;
    return -1;
}

void App::updateFaderDrag(float y) {
    if (draggingFader_ < 0 || draggingFader_ >= 6) return;
    const D2D1_RECT_F& track = trackRect_[draggingFader_];
    float usable = std::max(1.0f, (track.bottom - track.top) - 28.0f);
    float ratio = (y - (track.top + 14.0f)) / usable;
    double value = 12.0 - double(ratio) * 24.0;
    value = double(clampf(float(value), -12.0f, 12.0f));
    value = std::round(value * 2.0) / 2.0;
    if (std::fabs(settings_.gainDb[draggingFader_] - value) > 0.001) {
        settings_.gainDb[draggingFader_] = value;
        onGainChanged(draggingFader_);
    }
}

void App::onMouseMove(float x, float y) {
    mouseX_ = x;
    mouseY_ = y;
    if (draggingFader_ >= 0) {
        updateFaderDrag(y);
        return;
    }
    if (draggingScroll_ && scrollbarVisible_) {
        float trackH = scrollTrack_.bottom - scrollTrack_.top;
        float thumbH = scrollThumb_.bottom - scrollThumb_.top;
        float maxThumbY = std::max(0.0f, trackH - thumbH);
        float thumbY = clampf(y - scrollDragOffset_, scrollTrack_.top, scrollTrack_.top + maxThumbY);
        float ratio = maxThumbY > 0 ? (thumbY - scrollTrack_.top) / maxThumbY : 0.0f;
        float maxScroll = std::max(0.0f, contentHeight_ - viewportHeight_);
        scrollY_ = ratio * maxScroll;
        dirty_ = true;
        render();
        return;
    }
    if (draggingDlgScroll_ && dlgScrollVisible_) {
        float trackH = dlgScrollTrack_.bottom - dlgScrollTrack_.top;
        float thumbH = dlgScrollThumb_.bottom - dlgScrollThumb_.top;
        float maxThumbY = std::max(0.0f, trackH - thumbH);
        float thumbY = clampf(y - scrollDragOffset_, dlgScrollTrack_.top, dlgScrollTrack_.top + maxThumbY);
        float ratio = maxThumbY > 0 ? (thumbY - dlgScrollTrack_.top) / maxThumbY : 0.0f;
        settingsScroll_ = ratio * settingsMaxScroll_;
        dirty_ = true;
        render();
        return;
    }
    if (openCombo_ >= 0) {
        const std::vector<Endpoint>& list = openCombo_ == 0 ? inputs_ : outputs_;
        int newHover = -1;
        for (size_t i = 0; i < comboItemRects_.size() && i < list.size(); ++i)
            if (inside(comboItemRects_[i], x, y)) { newHover = int(i); break; }
        if (newHover != comboHover_) { comboHover_ = newHover; dirty_ = true; }
        if (hovered_ != -1) { hovered_ = -1; dirty_ = true; }
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        return;
    }
    int hit = controlAt(x, y);
    if (hit != hovered_) {
        hovered_ = hit;
        tooltipControl_ = -1;
        tooltipVisible_ = false;
        dirty_ = true;
    }
    if (hovered_ >= 0) {
        if (tooltipControl_ != hovered_) {
            tooltipControl_ = hovered_;
            tooltipStart_ = tickMs();
            tooltipVisible_ = false;
        }
        bool hand = controlEnabled(hovered_) &&
            (hovered_ == C_Settings || hovered_ == C_VbcLink || hovered_ == C_Ac3 || hovered_ == C_Dts || hovered_ == C_Refresh ||
             hovered_ == C_InputCombo || hovered_ == C_OutputCombo || hovered_ == C_Monitor ||
             hovered_ == C_MeterView || hovered_ == C_Start || hovered_ == C_ErrorClose ||
             hovered_ == C_Clip0 || hovered_ == C_Clip0 + 1 || hovered_ == C_Clip0 + 2 ||
             hovered_ == C_Clip0 + 3 || hovered_ == C_Clip0 + 4 || hovered_ == C_Clip0 + 5 ||
             (hovered_ >= C_Solo0 && hovered_ <= C_Solo5));
        SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
    } else {
        tooltipControl_ = -1;
        tooltipVisible_ = false;
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
    }
}

void App::onMouseDown(float x, float y, bool doubleClick, bool rightButton) {
    if (rightButton) return;
    mouseX_ = x;
    mouseY_ = y;
    tooltipControl_ = -1;
    tooltipVisible_ = false;
    if (settingsOpen_) {
        int hit = controlAt(x, y);
        if (!(hit >= C_DlgNum0 && hit <= C_DlgNum0 + 5)) setFocusNum_ = -1;
        if (hit == C_DlgScroll && dlgScrollVisible_) {
            if (inside(dlgScrollThumb_, x, y)) scrollDragOffset_ = y - dlgScrollThumb_.top;
            else {
                float thumbH = dlgScrollThumb_.bottom - dlgScrollThumb_.top;
                scrollDragOffset_ = thumbH / 2.0f;
                draggingDlgScroll_ = true;
                onMouseMove(x, y);
            }
            draggingDlgScroll_ = true;
            return;
        }
        if (hit >= 0) {
            pressed_ = hit;
            hovered_ = hit;
            dirty_ = true;
        }
        return;
    }
    if (openCombo_ >= 0) {
        if (inside(comboPopup_, x, y)) {
            const std::vector<Endpoint>& list = openCombo_ == 0 ? inputs_ : outputs_;
            for (size_t i = 0; i < comboItemRects_.size() && i < list.size(); ++i) {
                if (inside(comboItemRects_[i], x, y)) {
                    int combo = openCombo_;
                    openCombo_ = -1;
                    comboHover_ = -1;
                    if (combo == 0) selectInput(int(i));
                    else selectOutput(int(i));
                    dirty_ = true;
                    render();
                    return;
                }
            }
            return;
        }
        openCombo_ = -1;
        comboHover_ = -1;
        dirty_ = true;
        render();
        return;
    }
    int hit = controlAt(x, y);
    if (doubleClick && hit >= C_Fader0 && hit <= C_Fader5) {
        int channel = hit - C_Fader0;
        settings_.gainDb[channel] = 0.0;
        onGainChanged(channel);
        render();
        return;
    }
    if (hit >= C_Fader0 && hit <= C_Fader5) {
        draggingFader_ = hit - C_Fader0;
        hovered_ = hit;
        updateFaderDrag(y);
        dirty_ = true;
        render();
        return;
    }
    if (hit == C_MainScroll && scrollbarVisible_) {
        if (inside(scrollThumb_, x, y)) scrollDragOffset_ = y - scrollThumb_.top;
        else {
            float thumbH = scrollThumb_.bottom - scrollThumb_.top;
            scrollDragOffset_ = thumbH / 2.0f;
            draggingScroll_ = true;
            onMouseMove(x, y);
        }
        draggingScroll_ = true;
        return;
    }
    if (hit >= 0) {
        pressed_ = hit;
        hovered_ = hit;
        dirty_ = true;
    }
}

void App::onMouseUp(float x, float y) {
    if (draggingFader_ >= 0) {
        draggingFader_ = -1;
        dirty_ = true;
        render();
        return;
    }
    if (draggingScroll_) { draggingScroll_ = false; return; }
    if (draggingDlgScroll_) { draggingDlgScroll_ = false; return; }
    if (pressed_ >= 0) {
        int id = pressed_;
        pressed_ = -1;
        int hit = (settingsOpen_ || openCombo_ < 0) ? controlAt(x, y) : -1;
        if (hit == id && controlEnabled(id)) handleControlClick(id);
        dirty_ = true;
        render();
    }
}

void App::onMouseWheel(float delta) {
    if (settingsOpen_) {
        settingsScroll_ = clampf(settingsScroll_ - delta * 60.0f, 0.0f, settingsMaxScroll_);
        dirty_ = true;
        render();
        return;
    }
    if (openCombo_ >= 0) {
        const std::vector<Endpoint>& list = openCombo_ == 0 ? inputs_ : outputs_;
        float listH = list.empty() ? 40.0f : float(list.size()) * 36.0f;
        float viewH = comboPopup_.bottom - comboPopup_.top - 8.0f;
        float maxScroll = std::max(0.0f, listH - viewH);
        comboScroll_ = clampf(comboScroll_ - delta * 36.0f, 0.0f, maxScroll);
        dirty_ = true;
        render();
        return;
    }
    if (scrollbarVisible_) {
        float maxScroll = std::max(0.0f, contentHeight_ - viewportHeight_);
        scrollY_ = clampf(scrollY_ - delta * 60.0f, 0.0f, maxScroll);
        dirty_ = true;
        render();
    }
}

void App::onKeyDown(WPARAM key) {
    if (!settingsOpen_) {
        if (key == VK_ESCAPE && openCombo_ >= 0) {
            openCombo_ = -1;
            comboHover_ = -1;
            dirty_ = true;
            render();
        }
        return;
    }
    if (key == VK_ESCAPE) {
        if (setFocusNum_ >= 0) setFocusNum_ = -1;
        else closeSettings();
        dirty_ = true;
        render();
        return;
    }
    if (key == VK_RETURN) {
        saveSettingsDialog();
        dirty_ = true;
        render();
        return;
    }
    if (setFocusNum_ >= 0 && setFocusNum_ < 6) {
        int index = setFocusNum_;
        if (key == VK_BACK) {
            if (!setNumText_[index].empty()) setNumText_[index].pop_back();
            dirty_ = true;
            render();
        } else if (key == VK_UP || key == VK_DOWN) {
            int value = 1;
            parseIntStrict(setNumText_[index], value);
            value += key == VK_UP ? 1 : -1;
            if (value < 1) value = 32;
            if (value > 32) value = 1;
            setNumText_[index] = std::to_wstring(value);
            dirty_ = true;
            render();
        } else if (key == VK_TAB) {
            bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            setFocusNum_ = (index + (shift ? 5 : 1)) % 6;
            dirty_ = true;
            render();
        }
    }
}

void App::onChar(wchar_t ch) {
    if (!settingsOpen_ || setFocusNum_ < 0 || setFocusNum_ >= 6) return;
    if (ch >= L'0' && ch <= L'9') {
        std::wstring& text = setNumText_[setFocusNum_];
        if (text.size() < 2) text.push_back(ch);
        else { text.clear(); text.push_back(ch); }
        dirty_ = true;
        render();
    }
}

void App::openSettings(bool focusVbCable) {
    if (settingsOpen_ || !controlEnabled(C_Settings)) return;
    setLogin_ = LoginStartup::enabled();
    setMin_ = settings_.minimizeOnLogin;
    setAuto_ = settings_.autoEncode;
    setReconnect_ = settings_.reconnect;
    setGaming_ = settings_.ac3Gaming;
    pendingLanguage_ = i18n::normalizeSetting(settings_.language);
    for (int i = 0; i < 6; ++i) setNumText_[i] = std::to_wstring(settings_.mapping[i] + 1);
    toggleAnim_[0] = setLogin_ ? 1.0f : 0.0f;
    toggleAnim_[1] = setMin_ ? 1.0f : 0.0f;
    toggleAnim_[2] = setAuto_ ? 1.0f : 0.0f;
    toggleAnim_[3] = setReconnect_ ? 1.0f : 0.0f;
    toggleAnim_[4] = setGaming_ ? 1.0f : 0.0f;
    setFocusNum_ = -1;
    setNote_.clear();
    settingsScroll_ = 0;
    settingsOpen_ = true;
    settingsAnim_ = 0;
    openCombo_ = -1;
    comboHover_ = -1;
    tooltipControl_ = -1;
    tooltipVisible_ = false;
    pressed_ = -1;
    layoutSettings();
    if (focusVbCable) {
        for (const SettingItem& item : settingsItems_) {
            if (item.kind == 0 && item.text.find(L"VB-CABLE") != std::wstring::npos) {
                float relative = item.rect.top - dlgBody_.top + settingsScroll_;
                settingsScroll_ = clampf(relative, 0.0f, settingsMaxScroll_);
                layoutSettings();
                break;
            }
        }
    }
}

void App::closeSettings() {
    settingsOpen_ = false;
    i18n::setLanguage(settings_.language);
    pendingLanguage_ = i18n::normalizeSetting(settings_.language);
    setFocusNum_ = -1;
    pressed_ = -1;
    dirty_ = true;
}

void App::openLanguageMenu() {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    std::wstring current = i18n::normalizeSetting(pendingLanguage_);
    std::wstring systemLabel = i18n::tf(L"跟随系统（{0}）", {std::wstring(i18n::displayName(L"system"))});
    AppendMenuW(menu, MF_STRING | (current == L"system" ? MF_CHECKED : 0), 1, systemLabel.c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    const auto& options = i18n::languageOptions();
    for (size_t i = 0; i < options.size(); ++i) {
        UINT flags = MF_STRING | ((current == options[i].code) ? MF_CHECKED : 0);
        AppendMenuW(menu, flags, UINT(2 + i), options[i].name);
    }
    D2D1_RECT_F anchor{};
    bool found = false;
    for (const SettingItem& item : settingsItems_) {
        if (item.kind == 7) { anchor = item.rect; found = true; break; }
    }
    if (!found) { DestroyMenu(menu); return; }
    POINT pt{};
    pt.x = LONG(anchor.left);
    pt.y = LONG(anchor.bottom);
    pt.x = LONG(float(pt.x) * float(dpi_) / 96.0f);
    pt.y = LONG(float(pt.y) * float(dpi_) / 96.0f);
    ClientToScreen(hwnd_, &pt);
    SetForegroundWindow(hwnd_);
    UINT command = UINT(TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN | TPM_TOPALIGN,
        pt.x, pt.y, hwnd_, nullptr));
    PostMessageW(hwnd_, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (!command) return;
    std::wstring selected;
    if (command == 1) selected = L"system";
    else if (command >= 2 && command < 2 + options.size()) selected = options[command - 2].code;
    else return;
    pendingLanguage_ = selected;
    i18n::setLanguage(pendingLanguage_);
    layout();
    dirty_ = true;
    render();
}

void App::saveSettingsDialog() {
    if (!settingsOpen_) return;
    int values[6]{};
    bool valid = true;
    for (int i = 0; i < 6; ++i) {
        int value = 0;
        if (!parseIntStrict(setNumText_[i], value) || value < 1 || value > 32) { valid = false; break; }
        values[i] = value;
    }
    if (valid) {
        for (int i = 0; i < 6 && valid; ++i)
            for (int j = 0; j < i; ++j) if (values[i] == values[j]) { valid = false; break; }
    }
    if (!valid) {
        setNote_ = i18n::tr(L"请输入六个不同的 1–32 声道编号。");
        settingsScroll_ = 1.0e9f;
        layoutSettings();
        settingsScroll_ = clampf(settingsScroll_, 0.0f, settingsMaxScroll_);
        dirty_ = true;
        return;
    }
    try {
        bool loginNow = LoginStartup::enabled();
        if (setLogin_ != loginNow) LoginStartup::set(setLogin_);
        settings_.minimizeOnLogin = setMin_;
        settings_.autoEncode = setAuto_;
        settings_.reconnect = setReconnect_;
        settings_.ac3Gaming = setGaming_;
        settings_.language = i18n::normalizeSetting(pendingLanguage_);
        i18n::setLanguage(settings_.language);
        for (int i = 0; i < 6; ++i) settings_.mapping[i] = values[i] - 1;
        settings_.save();
        settingsOpen_ = false;
        setFocusNum_ = -1;
        setNote_.clear();
        dirty_ = true;
    } catch (const AppError& ex) {
        setNote_ = ex.message();
        settingsScroll_ = 1.0e9f;
        layoutSettings();
        settingsScroll_ = clampf(settingsScroll_, 0.0f, settingsMaxScroll_);
        dirty_ = true;
    }
}

void App::handleControlClick(int id) {
    switch (id) {
        case C_Min:
            ShowWindow(hwnd_, SW_MINIMIZE);
            break;
        case C_Max:
            ShowWindow(hwnd_, IsZoomed(hwnd_) ? SW_RESTORE : SW_MAXIMIZE);
            dirty_ = true;
            break;
        case C_Close:
            PostMessageW(hwnd_, WM_CLOSE, 0, 0);
            break;
        case C_Settings:
            openSettings();
            break;
        case C_VbcLink:
            openSettings(true);
            break;
        case C_Ac3:
            selectCodec(L"ac3");
            break;
        case C_Dts:
            selectCodec(L"dts");
            break;
        case C_Refresh:
            command(L"devices");
            break;
        case C_InputCombo:
            openCombo_ = 0;
            comboHover_ = -1;
            comboScroll_ = 0;
            dirty_ = true;
            break;
        case C_OutputCombo:
            openCombo_ = 1;
            comboHover_ = -1;
            comboScroll_ = 0;
            dirty_ = true;
            break;
        case C_Monitor:
            toggleMonitor();
            break;
        case C_MeterView:
            outputView_ = !outputView_;
            settings_.outputMeter = outputView_;
            saveSettings();
            dirty_ = true;
            break;
        case C_Start:
            toggleStart();
            break;
        case C_ErrorClose:
            errorVisible_ = false;
            dirty_ = true;
            break;
        default:
            break;
    }
    if (id >= C_Clip0 && id <= C_Clip5) {
        clearOutputClip(id - C_Clip0);
    } else if (id >= C_Solo0 && id <= C_Solo5) {
        int channel = id - C_Solo0;
        solo_[channel] = !solo_[channel];
        onSoloChanged(channel);
    } else if (id == C_DlgClose || id == C_DlgCancel) {
        closeSettings();
    } else if (id == C_DlgSave) {
        saveSettingsDialog();
    } else if (id == C_DlgLanguage) {
        openLanguageMenu();
    } else if (id >= C_DlgToggle0 && id <= C_DlgToggle4) {
        int index = id - C_DlgToggle0;
        if (index == 0) setLogin_ = !setLogin_;
        else if (index == 1) setMin_ = !setMin_;
        else if (index == 2) setAuto_ = !setAuto_;
        else if (index == 3) setReconnect_ = !setReconnect_;
        else if (index == 4) setGaming_ = !setGaming_;
        dirty_ = true;
    } else if (id >= C_DlgButton0 && id <= C_DlgButton4) {
        int index = id - C_DlgButton0;
        if (index == 0) openPath(L"ms-settings:startupapps");
        else if (index == 1) openPath(L"ms-settings:sound");
        else if (index == 2) copyDiagnostics();
        else if (index == 3) {
            std::wstring logs = dataRoot() + L"\\logs";
            std::error_code ec;
            std::filesystem::create_directories(std::filesystem::path(logs), ec);
            openPath(logs);
        } else if (index == 4) openPath(L"https://vb-audio.com/Cable/");
    } else if (id >= C_DlgNum0 && id <= C_DlgNum5) {
        setFocusNum_ = id - C_DlgNum0;
        pressed_ = -1;
    }
}

void App::tick() {
    unsigned long long now = tickMs();
    float dt = float(now - lastFrameTick_) / 1000.0f;
    lastFrameTick_ = now;
    if (dt <= 0.0f || dt > 0.1f) dt = 0.016f;
    bool wantRender = false;

    // Meter decay at ~30 Hz, matching the original ChannelMeter cadence.
    while (now - lastMeterTick_ >= 33) {
        lastMeterTick_ += 33;
        if (now - lastStateTick_ > 1000) {
            for (int i = 0; i < 6; ++i) { target_[i] = -60.0; outputTarget_[i] = -60.0; }
        }
        for (int i = 0; i < 6; ++i) {
            shown_[i] = target_[i] > shown_[i] ? target_[i] : std::max(target_[i], shown_[i] - 1.8);
            outputShown_[i] = outputTarget_[i] > outputShown_[i] ? outputTarget_[i] : std::max(outputTarget_[i], outputShown_[i] - 1.8);
        }
        wantRender = true;
    }

    if (mixDirty_ && !mixSending_ && connected_ && mixInitialized_) { sendMixer(); wantRender = true; }
    if (mixSavePending_ && now - mixChangedAt_ >= 300) {
        mixSavePending_ = false;
        saveSettings();
    }
    if (pending_ && !transitioning_ && now - requestedAt_ > 5000) {
        pending_ = false;
        wantRender = true;
    }
    if (stopping_ && now > stopDeadline_) {
        finishStop(false, i18n::tr(L"等待引擎停止超时"));
        wantRender = true;
    }
    // Login auto-start can race audio device readiness; retry once if the engine
    // fell back to the stable profile within the first seconds after auto-start.
    if (autoEncode_ && active_ && mode_ == L"start" && settings_.ac3Gaming &&
        ac3GamingRequested_ && !ac3GamingActive_ && !autoLowLatencyRetry_ &&
        !transitioning_ && !pending_) {
        if (now - autoStartTick_ < 15000) {
            if (!autoLowLatencyRetryPending_) {
                autoLowLatencyRetryPending_ = true;
                autoLowLatencyRetryAt_ = now + 1200;
            } else if (now >= autoLowLatencyRetryAt_) {
                autoLowLatencyRetryPending_ = false;
                autoLowLatencyRetry_ = true;
                transitioning_ = true;
                pending_ = true;
                stopping_ = true;
                stopForCodec_ = false;
                stopResume_ = true;
                stopDeadline_ = now + 8000;
                dirty_ = true;
                try {
                    pipe_.send(L"stop");
                } catch (const AppError& ex) {
                    stopping_ = false;
                    transitioning_ = false;
                    pending_ = false;
                    showError(ex.message());
                }
                wantRender = true;
            }
        } else {
            autoLowLatencyRetryPending_ = false;
        }
    } else if (autoLowLatencyRetryPending_) {
        autoLowLatencyRetryPending_ = false;
    }

    // Hover / press easing for all controls.
    const float speed = 16.0f;
    float factor = std::min(1.0f, dt * speed);
    bool animating = false;
    for (int id = 0; id < C_Count; ++id) {
        bool enabled = controlEnabled(id);
        float targetHover = (hovered_ == id && enabled) ? 1.0f : 0.0f;
        float targetPress = (pressed_ == id && hovered_ == id && enabled) ? 1.0f : 0.0f;
        float oldH = hover_[id], oldP = press_[id];
        hover_[id] += (targetHover - hover_[id]) * factor;
        press_[id] += (targetPress - press_[id]) * factor;
        if (std::fabs(hover_[id] - targetHover) < 0.004f) hover_[id] = targetHover;
        if (std::fabs(press_[id] - targetPress) < 0.004f) press_[id] = targetPress;
        if (std::fabs(hover_[id] - oldH) > 0.0005f || std::fabs(press_[id] - oldP) > 0.0005f) animating = true;
    }
    // Combo / dialog / toggle animations.
    float comboTarget = openCombo_ >= 0 ? 1.0f : 0.0f;
    float oldCombo = comboAnim_;
    comboAnim_ += (comboTarget - comboAnim_) * std::min(1.0f, dt * 20.0f);
    if (std::fabs(comboAnim_ - oldCombo) > 0.0005f) animating = true;
    float dialogTarget = settingsOpen_ ? 1.0f : 0.0f;
    float oldDialog = settingsAnim_;
    settingsAnim_ += (dialogTarget - settingsAnim_) * std::min(1.0f, dt * 16.0f);
    if (std::fabs(settingsAnim_ - oldDialog) > 0.0005f) animating = true;
    if (settingsOpen_) {
        bool values[5] = {setLogin_, setMin_, setAuto_, setReconnect_, setGaming_};
        float step = dt / 0.15f;
        for (int i = 0; i < 5; ++i) {
            float target = values[i] ? 1.0f : 0.0f;
            float old = toggleAnim_[i];
            if (toggleAnim_[i] < target) toggleAnim_[i] = std::min(target, toggleAnim_[i] + step);
            else toggleAnim_[i] = std::max(target, toggleAnim_[i] - step);
            if (std::fabs(toggleAnim_[i] - old) > 0.0005f) animating = true;
        }
    }
    if (tooltipControl_ >= 0 && !tooltipVisible_ && mouseX_ >= 0 && now - tooltipStart_ >= 600) {
        tooltipVisible_ = true;
        wantRender = true;
    }
    if (smokeRunning_) updateSmoke();
    if (animating) wantRender = true;
    if (wantRender || dirty_) render();
}

} // namespace ac3
