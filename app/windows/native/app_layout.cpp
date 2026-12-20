#include "app.h"
#include "gfx.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace ac3 {

namespace {
constexpr float kTitleH = 36.0f;
constexpr float kCardPad = 22.0f;

std::wstring formatKhz(int rate) {
    double value = double(rate) / 1000.0;
    wchar_t buffer[32]{};
    if (std::fabs(value - std::round(value)) < 0.05) {
        std::swprintf(buffer, std::size(buffer), L"%.0f", value);
        return buffer;
    }
    std::swprintf(buffer, std::size(buffer), L"%.1f", value);
    std::wstring text(buffer);
    if (text.size() > 2 && text.substr(text.size() - 2) == L".0") text.resize(text.size() - 2);
    return text;
}

std::wstring trimDecimal(std::wstring value) {
    if (value.size() > 2 && value.substr(value.size() - 2) == L".0") value.resize(value.size() - 2);
    return value;
}
} // namespace

IDWriteTextFormat* App::format(float size, int weight, DWRITE_TEXT_ALIGNMENT align, DWRITE_PARAGRAPH_ALIGNMENT valign, bool wrap, int family) {
    unsigned long long key = (unsigned long long)(size * 10.0f + 0.5f) & 0xFFF;
    key |= (unsigned long long)(weight & 0x3FF) << 12;
    key |= (unsigned long long)(int(align) & 3) << 24;
    key |= (unsigned long long)(int(valign) & 3) << 26;
    key |= (unsigned long long)(wrap ? 1 : 0) << 28;
    key |= (unsigned long long)(family & 3) << 30;
    auto it = formats_.find(key);
    if (it != formats_.end()) return it->second.Get();
    Microsoft::WRL::ComPtr<IDWriteTextFormat> textFormat;
    HRESULT hr = dwrite_->CreateTextFormat(family == 1 ? iconFamily_.c_str() : L"Segoe UI", nullptr,
        static_cast<DWRITE_FONT_WEIGHT>(weight), DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
        size, L"zh-CN", &textFormat);
    if (FAILED(hr) || !textFormat) return nullptr;
    textFormat->SetTextAlignment(align);
    textFormat->SetParagraphAlignment(valign);
    textFormat->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    auto* raw = textFormat.Get();
    formats_[key] = textFormat;
    return raw;
}

float App::measureWidth(const std::wstring& text, float size, int weight, int family) {
    if (text.empty()) return 0;
    IDWriteTextFormat* fmt = format(size, weight, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, false, family);
    if (!fmt) return 0;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    if (FAILED(dwrite_->CreateTextLayout(text.c_str(), UINT32(text.size()), fmt, 10000.0f, 1000.0f, &layout)) || !layout) return 0;
    DWRITE_TEXT_METRICS metrics{};
    layout->GetMetrics(&metrics);
    return metrics.widthIncludingTrailingWhitespace;
}

float App::measureHeight(const std::wstring& text, float size, int weight, float width, int family) {
    if (text.empty()) return 0;
    IDWriteTextFormat* fmt = format(size, weight, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true, family);
    if (!fmt) return 0;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    if (FAILED(dwrite_->CreateTextLayout(text.c_str(), UINT32(text.size()), fmt, std::max(10.0f, width), 10000.0f, &layout)) || !layout) return 0;
    DWRITE_TEXT_METRICS metrics{};
    layout->GetMetrics(&metrics);
    return metrics.height;
}

std::wstring App::stateText() const {
    std::wstring text;
    if (!connected_) text = i18n::tr(L"连接引擎…");
    else {
        switch (state_) {
            case 1: text = i18n::tr(L"正在启动"); break;
            case 2: text = i18n::tr(L"监听中"); break;
            case 3: text = i18n::tr(L"直通中"); break;
            case 4: text = i18n::tr(L"错误"); break;
            case 5: text = i18n::tr(L"重新连接"); break;
            default: text = i18n::tr(L"待机"); break;
        }
    }
    if (connected_ && state_ == 3) {
        if (latencyMs_ >= 0) {
            wchar_t buffer[48]{};
            std::swprintf(buffer, std::size(buffer), L"%.1f", latencyMs_);
            text += i18n::tf(L" · 延迟 ≈ {0} ms", {buffer});
        } else {
            text += i18n::tr(L" · 延迟 --");
        }
        if (ac3GamingRequested_) text += ac3GamingActive_ ? i18n::tr(L" · 低延迟档") : i18n::tr(L" · 稳定档");
    }
    return text;
}

std::wstring App::inputInfoText() const {
    if (selectedInput_ < 0 || selectedInput_ >= int(inputs_.size())) return i18n::tr(L"选择虚拟多声道输入或渲染端点回环");
    const Endpoint& input = inputs_[selectedInput_];
    std::wstring text = i18n::tf(L"{0} 声道 · {1} kHz", {std::to_wstring(input.channels), formatKhz(input.rate)});
    if (!input.problem.empty()) text += L" · " + input.problem;
    return text;
}

std::wstring App::outputInfoText() const {
    if (selectedOutput_ < 0 || selectedOutput_ >= int(outputs_.size())) return i18n::tr(L"请选择数字输出");
    const Endpoint& output = outputs_[selectedOutput_];
    return std::wstring(L"AC-3 ") + (output.ac3 ? L"✓" : L"—") + L" / DTS " + (output.dts ? L"✓" : L"—");
}

std::wstring App::startLabelText() const {
    if (transitioning_) return i18n::tr(L"请稍候…");
    if (active_ && mode_ == L"start") return i18n::tr(L"停止直通");
    return i18n::tr(L"开始直通");
}

std::wstring App::startDetailText() const {
    if (!connected_) return i18n::tr(L"正在连接音频引擎…");
    if (active_) {
        switch (state_) {
            case 1: return i18n::tr(L"正在启动音频设备…");
            case 5: return i18n::tr(L"正在重新连接原设备…");
            case 2: return i18n::tr(L"仅监听输入电平");
            default: return settings_.codec == L"ac3" ? i18n::tr(L"正在输出 AC-3") : i18n::tr(L"正在输出 DTS Core 5.1");
        }
    }
    if (canUseCodec(settings_.codec)) return i18n::tr(L"设备就绪，点击开始");
    return i18n::tr(L"请选择可用的输入与数字输出");
}

std::wstring App::gainText(int channel) const {
    double gain = settings_.gainDb[channel];
    if (std::fabs(gain) < 0.05) return L"0 dB";
    bool positive = gain > 0;
    double value = positive ? gain : -gain;
    wchar_t buffer[40]{};
    if (std::fabs(value - std::round(value)) < 0.05)
        std::swprintf(buffer, std::size(buffer), L"%s%.0f dB", positive ? L"+" : L"-", value);
    else {
        wchar_t temp[32]{};
        std::swprintf(temp, std::size(temp), L"%.1f", value);
        std::swprintf(buffer, std::size(buffer), L"%s%s dB", positive ? L"+" : L"-", trimDecimal(temp).c_str());
    }
    return buffer;
}

void App::layoutTitleBar() {
    closeBtn_ = makeRect(width_ - 46, 0, 46, 32);
    maxBtn_ = makeRect(width_ - 92, 0, 46, 32);
    minBtn_ = makeRect(width_ - 138, 0, 46, 32);
    titleBar_ = makeRect(0, 0, width_, kTitleH);
    dragRect_ = makeRect(0, 0, width_ - 138, kTitleH);
}

void App::layout() {
    if (!dwrite_) return;
    layoutTitleBar();
    viewportHeight_ = std::max(1.0f, height_ - kTitleH);
    float contentLeft = 28.0f, contentRight = width_ - 28.0f;
    float contentW = std::max(240.0f, contentRight - contentLeft);
    float colGap = 18.0f;
    float rightW = (contentW - colGap) * 2.0f / 7.0f;
    float leftW = contentW - colGap - rightW;
    if (rightW < 180.0f) {
        rightW = std::min(180.0f, std::max(120.0f, contentW - colGap - 300.0f));
        leftW = contentW - colGap - rightW;
    } else if (leftW < 360.0f) {
        leftW = std::max(240.0f, std::min(360.0f, contentW - colGap - 120.0f));
        rightW = contentW - colGap - leftW;
    }

    float innerLeftW = leftW - 2 * kCardPad;
    float colW = std::max(90.0f, (innerLeftW - 24.0f - 2 * 14.0f) / 2.0f);
    float labelH = 18.0f;
    float inputInfoH = measureHeight(inputInfoText(), 13, 400, colW);
    float outputInfoH = measureHeight(outputInfoText(), 13, 400, colW);
    float row1H = 44.0f;
    float row2H = labelH + 9 + 46 + 9 + std::max(inputInfoH, outputInfoH);
    float row3H = 44.0f;
    float routingH = 2 * kCardPad + row1H + 16 + row2H + 16 + row3H;
    float codecH = 208.0f;
    float leftTotalH = codecH + 18 + routingH;
    float mainH = leftTotalH;

    float errorH = 0.0f;
    float errorTextW = contentW - 16 - 20 - 12 - 12 - 32 - 16;
    if (errorVisible_ && !lastError_.empty()) {
        float textH = measureHeight(lastError_, 14, 400, errorTextW);
        errorH = std::max(48.0f, textH + 24.0f);
    }
    contentHeight_ = 12.0f + 54.0f + 18.0f + mainH + (errorH > 0 ? 12.0f + errorH : 0.0f) + 24.0f;
    float maxScroll = std::max(0.0f, contentHeight_ - viewportHeight_);
    scrollY_ = clampf(scrollY_, 0.0f, maxScroll);
    scrollbarVisible_ = maxScroll > 0.5f;
    if (scrollbarVisible_) {
        float trackX = width_ - 14.0f;
        float trackY = kTitleH + 8.0f;
        float trackH = std::max(20.0f, height_ - kTitleH - 16.0f);
        scrollTrack_ = makeRect(trackX, trackY, 6.0f, trackH);
        float thumbH = std::max(36.0f, trackH * viewportHeight_ / std::max(viewportHeight_, contentHeight_));
        thumbH = std::min(thumbH, trackH);
        float thumbY = trackY + (trackH - thumbH) * (maxScroll > 0 ? scrollY_ / maxScroll : 0);
        scrollThumb_ = makeRect(trackX, thumbY, 6.0f, thumbH);
    } else {
        scrollTrack_ = scrollThumb_ = D2D1::RectF(0, 0, 0, 0);
    }

    float baseTop = kTitleH + 12.0f - scrollY_;
    float y = baseTop;
    float headerH = 54.0f;
    headerIcon_ = makeRect(contentLeft, y, 57.0f, headerH);
    float settingsW = 16 + 16 + 6 + measureWidth(i18n::tr(L"设置"), 14, 400);
    settingsBtn_ = makeRect(contentRight - settingsW, y + (headerH - 44.0f) / 2, settingsW, 44.0f);
    std::wstring state = stateText();
    float pillW = std::max(40.0f, measureWidth(state, 14, 400) + 32.0f);
    statePill_ = makeRect(settingsBtn_.left - 16.0f - pillW, y + (headerH - 38.0f) / 2, pillW, 38.0f);

    float mainTop = y + headerH + 18.0f;
    codecCard_ = makeRect(contentLeft, mainTop, leftW, codecH);
    float codecInnerW = leftW - 2 * kCardPad;
    float codecBtnW = (codecInnerW - 14.0f) / 2.0f;
    float codecBtnTop = codecCard_.top + 33.0f + 20.0f + 18.0f;
    ac3Btn_ = makeRect(codecCard_.left + kCardPad, codecBtnTop, codecBtnW, 104.0f);
    dtsBtn_ = makeRect(ac3Btn_.right + 14.0f, codecBtnTop, codecBtnW, 104.0f);

    routingCard_ = makeRect(contentLeft, codecCard_.bottom + 18.0f, leftW, routingH);
    float innerX = routingCard_.left + kCardPad;
    float innerRight = routingCard_.right - kCardPad;
    float refreshW = measureWidth(i18n::tr(L"刷新"), 14, 400) + 32.0f;
    refreshBtn_ = makeRect(innerRight - refreshW, routingCard_.top + kCardPad + (row1H - 44.0f) / 2, refreshW, 44.0f);
    float row2Top = routingCard_.top + kCardPad + row1H + 16.0f;
    inputCombo_ = makeRect(innerX, row2Top + labelH + 9.0f, colW, 46.0f);
    {
        std::wstring link = i18n::tr(L"安装虚拟声卡驱动 ›");
        float linkW = measureWidth(link, 11, 400);
        vbcLink_ = makeRect(innerX + colW - linkW, row2Top + 1.0f, linkW, 16.0f);
    }
    float arrowX = innerX + colW + 14.0f;
    float rightColX = arrowX + 24.0f + 14.0f;
    outputCombo_ = makeRect(rightColX, row2Top + labelH + 9.0f, colW, 46.0f);
    float row3Top = row2Top + row2H + 16.0f;
    float monitorW = measureWidth(i18n::tr(L"监听电平"), 14, 400) + 32.0f;
    monitorBtn_ = makeRect(innerRight - monitorW, row3Top + (row3H - 44.0f) / 2, monitorW, 44.0f);

    float rightX = contentLeft + leftW + colGap;
    startBtn_ = makeRect(rightX, mainTop + mainH - 90.0f, rightW, 90.0f);
    meterCard_ = makeRect(rightX, mainTop, rightW, mainH - 90.0f - 18.0f);

    float mcPad = kCardPad;
    float mcInnerX = meterCard_.left + mcPad;
    float mcInnerW = rightW - 2 * mcPad;
    float headerRowH = 28.0f;
    float viewW = measureWidth(i18n::tr(L"查看输出"), 11, 400) + 16.0f;
    meterViewBtn_ = makeRect(meterCard_.right - mcPad - viewW, meterCard_.top + mcPad, viewW, headerRowH);
    float metersTop = meterCard_.top + mcPad + headerRowH + 12.0f;
    float metersBottom = meterCard_.bottom - mcPad;
    float meterGap = rightW < 230.0f ? 6.0f : 8.0f;
    float meterColW = std::max(12.0f, (mcInnerW - 5 * meterGap) / 6.0f);
    for (int i = 0; i < 6; ++i) {
        float x = mcInnerX + i * (meterColW + meterGap);
        float labelTop = metersTop;
        float clipTop = labelTop + 14.0f + 5.0f;
        float valueTop = clipTop + 6.0f + 5.0f;
        float soloTop = metersBottom - 26.0f;
        float gainTop = soloTop - 5.0f - 12.0f;
        float trackTop = valueTop + 13.0f + 5.0f;
        float trackBottom = gainTop - 5.0f;
        trackRect_[i] = makeRect(x, trackTop, meterColW, std::max(20.0f, trackBottom - trackTop));
        clipRect_[i] = makeRect(x, clipTop, meterColW, 6.0f);
        soloRect_[i] = makeRect(x, soloTop, meterColW, 26.0f);
    }

    if (errorH > 0) {
        errorBar_ = makeRect(contentLeft, mainTop + mainH + 12.0f, contentW, errorH);
        errorClose_ = makeRect(errorBar_.right - 16.0f - 32.0f, errorBar_.top + (errorH - 32.0f) / 2, 32.0f, 32.0f);
    } else {
        errorBar_ = errorClose_ = D2D1::RectF(0, 0, 0, 0);
    }

    if (openCombo_ >= 0) {
        const std::vector<Endpoint>& list = openCombo_ == 0 ? inputs_ : outputs_;
        D2D1_RECT_F anchor = openCombo_ == 0 ? inputCombo_ : outputCombo_;
        float popupW = anchor.right - anchor.left;
        float itemH = 36.0f;
        float listH = list.empty() ? 40.0f : float(list.size()) * itemH;
        float maxH = 280.0f;
        float popupH = std::min(listH, maxH) + 8.0f;
        float comboMaxScroll = std::max(0.0f, listH - (popupH - 8.0f));
        comboScroll_ = clampf(comboScroll_, 0.0f, comboMaxScroll);
        float popupY = anchor.bottom + 4.0f;
        if (popupY + popupH > height_ - 8.0f) popupY = std::max(kTitleH + 8.0f, anchor.top - 4.0f - popupH);
        comboPopup_ = makeRect(anchor.left, popupY, popupW, popupH);
        comboItemRects_.clear();
        for (size_t i = 0; i < list.size(); ++i) {
            comboItemRects_.push_back(makeRect(comboPopup_.left + 4.0f,
                comboPopup_.top + 4.0f + float(i) * itemH - comboScroll_, popupW - 8.0f, itemH));
        }
    } else {
        comboPopup_ = D2D1::RectF(0, 0, 0, 0);
        comboItemRects_.clear();
        comboScroll_ = 0;
    }
    if (settingsOpen_) layoutSettings();
}

std::wstring App::languageLabel() const {
    std::wstring setting = i18n::normalizeSetting(pendingLanguage_);
    if (setting == L"system")
        return i18n::tf(L"跟随系统（{0}）", {std::wstring(i18n::displayName(L"system"))});
    return i18n::displayName(setting);
}

void App::layoutSettings() {
    settingsItems_.clear();
    float dlgW = std::min(560.0f, std::max(380.0f, width_ - 40.0f));
    float dlgMaxH = std::max(240.0f, height_ - 24.0f);
    float innerW = dlgW - 48.0f;
    const float headerH = 52.0f, footerH = 64.0f, gap = 18.0f;
    const std::wstring toggleLabels[5] = {
        i18n::tr(L"登录时启动"), i18n::tr(L"登录时仅托盘启动并自动直通"), i18n::tr(L"启动后自动开启直通"),
        i18n::tr(L"设备中断后尝试重新连接"), i18n::tr(L"低延迟模式（AC3 / DTS，实验）")
    };
    const std::wstring buttonLabels[5] = {
        i18n::tr(L"管理 Windows 登录启动"), i18n::tr(L"打开 Windows 声音设置"), i18n::tr(L"复制诊断"), i18n::tr(L"日志文件夹"),
        i18n::tr(L"打开 VB-CABLE 官方下载页面")
    };
    const std::wstring numberLabels[6] = {L"FL", L"FR", L"C", L"LFE", L"SL", L"SR"};
    const std::wstring minimizedDesc = i18n::tr(L"开启后，登录时不弹出主界面，使用已保存的设备和格式自动直通；可从系统托盘恢复窗口。");
    const std::wstring gamingDesc = i18n::tr(L"停止直通后可切换，下次开始生效。缩小稳态成包队列与预填等待，降低 AC3 和 DTS 延迟；编码音质参数不变。重负载时更容易断音，出现欠载后本次会话自动用稳定档恢复。仅支持小缓冲录制输入；首次会先发送静音预热，实际降幅以顶部数值为准。");
    const std::wstring inputDesc = i18n::tr(L"5.1 编码需要至少六声道、48 kHz 的输入设备。推荐按以下顺序配置：\n① Windows 设置 → 系统 → 声音 → 输出，把「CABLE Input (VB-Audio Virtual Cable)」设为默认输出，游戏与系统声音才会送进该虚拟设备；\n② 在「更多声音设置 → 播放」中打开该设备的属性，把默认格式设为 48 kHz，并在「配置扬声器」中把声道设为 5.1 环绕；驱动不支持多声道时，请改用多声道渲染端点的 Loopback；\n③ 回到本软件「音频路由 → 虚拟输入 / 系统回环」，输入选择「CABLE Output (VB-Audio Virtual Cable)」，数字输出选择 HDMI / S/PDIF 设备。\n普通双声道 VB-CABLE 无法提供独立 5.1。");
    const std::wstring vbcDesc = i18n::tr(L"本软件不内置 VB-CABLE 驱动。请点击下方按钮，在默认浏览器中打开 VB-CABLE 官方下载页面，自行下载并以管理员身份安装驱动，安装完成后重启电脑。随后在主界面“音频路由 → 虚拟输入 / 系统回环”中选择“CABLE Output (VB-Audio Virtual Cable)”，并在 Windows 声音设置中将要采集的播放设备（游戏/系统声音）设为“CABLE Input (VB-Audio Virtual Cable)”。");
    const std::wstring diagDesc = i18n::tr(L"AC-3 / DTS 都有编码及设备缓冲延迟，不承诺 10 ms 内。DTS 使用 C2 编码器；HDMI / S/PDIF 的驱动及功放兼容性需实机验证。");

    auto buildContent = [&](float scroll, bool store, float bodyTop, float left) -> float {
        float y = 0.0f;
        auto add = [&](int kind, int index, const std::wstring& text, float height, float width = -1.0f) {
            if (store) {
                SettingItem item;
                item.kind = kind;
                item.index = index;
                item.text = text;
                item.rect = makeRect(left, bodyTop + y - scroll, width < 0 ? innerW : width, height);
                settingsItems_.push_back(std::move(item));
            }
            y += height + gap;
        };
        auto section = [&](const std::wstring& text) { add(0, 0, text, measureHeight(text, 16, 400, innerW)); };
        auto paragraph = [&](const std::wstring& text) { add(1, 0, text, measureHeight(text, 14, 400, innerW)); };
        auto toggle = [&](int index) {
            float labelH = measureHeight(toggleLabels[index], 14, 400, innerW);
            add(2, index, toggleLabels[index], labelH + 4.0f + 20.0f);
        };
        section(i18n::tr(L"界面语言"));
        add(7, 0, languageLabel(), 40.0f);
        section(i18n::tr(L"启动与连接"));
        toggle(0);
        toggle(1);
        paragraph(minimizedDesc);
        add(3, 0, buttonLabels[0], 40.0f);
        toggle(2);
        toggle(3);
        section(i18n::tr(L"延迟优化"));
        toggle(4);
        paragraph(gamingDesc);
        section(i18n::tr(L"虚拟音频驱动（VB-CABLE）"));
        paragraph(vbcDesc);
        add(3, 4, buttonLabels[4], 40.0f);
        section(i18n::tr(L"多声道输入"));
        paragraph(inputDesc);
        add(3, 1, buttonLabels[1], 40.0f);
        section(i18n::tr(L"输入声道映射"));
        float colW = std::min(76.0f, (innerW - 5 * 8.0f) / 6.0f);
        float numHeight = 56.0f;
        if (store) {
            for (int i = 0; i < 6; ++i) {
                SettingItem item;
                item.kind = 4;
                item.index = i;
                item.text = numberLabels[i];
                item.rect = makeRect(left + i * (colW + 8.0f), bodyTop + y - scroll, colW, numHeight);
                settingsItems_.push_back(std::move(item));
            }
        }
        y += numHeight + gap;
        section(i18n::tr(L"诊断"));
        paragraph(diagDesc);
        float w0 = measureWidth(buttonLabels[2], 14, 400) + 32.0f;
        float w1 = measureWidth(buttonLabels[3], 14, 400) + 32.0f;
        if (store) {
            SettingItem copy;
            copy.kind = 3; copy.index = 2; copy.text = buttonLabels[2];
            copy.rect = makeRect(left, bodyTop + y - scroll, w0, 40.0f);
            settingsItems_.push_back(std::move(copy));
            SettingItem logs;
            logs.kind = 3; logs.index = 3; logs.text = buttonLabels[3];
            logs.rect = makeRect(left + w0 + 8.0f, bodyTop + y - scroll, w1, 40.0f);
            settingsItems_.push_back(std::move(logs));
        }
        y += 40.0f + gap;
        if (!setNote_.empty()) add(6, 0, setNote_, measureHeight(setNote_, 14, 400, innerW));
        return y;
    };

    float contentH = buildContent(0.0f, false, 0.0f, 0.0f);
    float dlgH = std::min(dlgMaxH, std::max(220.0f, headerH + contentH + footerH));
    float bodyViewportH = std::max(10.0f, dlgH - headerH - footerH);
    settingsContentHeight_ = contentH;
    settingsMaxScroll_ = std::max(0.0f, contentH - bodyViewportH);
    settingsScroll_ = clampf(settingsScroll_, 0.0f, settingsMaxScroll_);
    dlgRect_ = makeRect((width_ - dlgW) / 2.0f, (height_ - dlgH) / 2.0f, dlgW, dlgH);
    dlgBody_ = makeRect(dlgRect_.left + 24.0f, dlgRect_.top + headerH, innerW, bodyViewportH);
    dlgClose_ = makeRect(dlgRect_.right - 16.0f - 32.0f, dlgRect_.top + 12.0f, 32.0f, 32.0f);
    float saveW = measureWidth(i18n::tr(L"保存"), 14, 400) + 32.0f;
    float cancelW = measureWidth(i18n::tr(L"取消"), 14, 400) + 32.0f;
    float buttonY = dlgRect_.bottom - footerH + (footerH - 40.0f) / 2.0f;
    dlgSave_ = makeRect(dlgRect_.right - 24.0f - saveW, buttonY, saveW, 40.0f);
    dlgCancel_ = makeRect(dlgSave_.left - 8.0f - cancelW, buttonY, cancelW, 40.0f);

    settingsItems_.clear();
    buildContent(settingsScroll_, true, dlgBody_.top, dlgBody_.left);
    float trackH = dlgBody_.bottom - dlgBody_.top;
    if (settingsMaxScroll_ > 0.5f) {
        dlgScrollVisible_ = true;
        float trackX = dlgRect_.right - 12.0f;
        dlgScrollTrack_ = makeRect(trackX, dlgBody_.top, 5.0f, trackH);
        float thumbH = std::max(28.0f, trackH * bodyViewportH / std::max(bodyViewportH, contentH));
        thumbH = std::min(thumbH, trackH);
        float thumbY = dlgBody_.top + (trackH - thumbH) * (settingsScroll_ / settingsMaxScroll_);
        dlgScrollThumb_ = makeRect(trackX, thumbY, 5.0f, thumbH);
    } else {
        dlgScrollVisible_ = false;
        dlgScrollTrack_ = dlgScrollThumb_ = D2D1::RectF(0, 0, 0, 0);
    }
}

} // namespace ac3
