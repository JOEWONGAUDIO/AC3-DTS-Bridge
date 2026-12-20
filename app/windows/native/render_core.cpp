#include "app.h"
#include "gfx.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ac3 {

namespace {
constexpr float kTitleH = 36.0f;
}

void App::drawText(Gfx& gfx, const std::wstring& text, const D2D1_RECT_F& rect, float size, int weight, uint32_t colorArgb,
    DWRITE_TEXT_ALIGNMENT align, DWRITE_PARAGRAPH_ALIGNMENT valign, bool wrap, int family, float opacity) {
    if (text.empty() || !gfx.rt) return;
    IDWriteTextFormat* fmt = format(size, weight, align, valign, wrap, family);
    if (!fmt) return;
    gfx.solid->SetColor(ac3::color(colorArgb, opacity));
    gfx.rt->DrawText(text.c_str(), UINT32(text.size()), fmt, rect, gfx.solid.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void App::drawIcon(Gfx& gfx, const std::wstring& glyph, const D2D1_RECT_F& rect, float size, uint32_t colorArgb, float opacity) {
    drawText(gfx, glyph, rect, size, 400, colorArgb, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, 1, opacity);
}

bool App::controlEnabled(int id) const {
    switch (id) {
        case C_Settings:
        case C_VbcLink:
            return !transitioning_ && !pending_;
        case C_InputCombo:
        case C_OutputCombo:
        case C_Refresh:
            return connected_ && !active_ && !pending_ && !transitioning_;
        case C_Ac3:
            return connected_ && ac3Available_ && !pending_ && !transitioning_ &&
                (!active_ || (mode_ == L"start" && canUseCodec(L"ac3")));
        case C_Dts:
            return connected_ && dtsAvailable_ && !pending_ && !transitioning_ &&
                (!active_ || (mode_ == L"start" && canUseCodec(L"dts")));
        case C_Start:
            return connected_ && !pending_ && !transitioning_ &&
                ((active_ && mode_ == L"start") || canUseCodec(settings_.codec));
        case C_Monitor:
            return connected_ && !pending_ && !transitioning_ &&
                ((active_ && mode_ == L"monitor") ||
                 (!active_ && selectedInput_ >= 0 && selectedInput_ < int(inputs_.size()) &&
                  inputs_[selectedInput_].rate == 48000 && inputs_[selectedInput_].problem.empty()));
        case C_MeterView:
        case C_ErrorClose:
            return true;
        case C_Clip0: case C_Clip0 + 1: case C_Clip0 + 2: case C_Clip0 + 3: case C_Clip0 + 4: case C_Clip0 + 5:
            return outputView_ && ((outputClips_ >> (id - C_Clip0)) & 1u) != 0;
        case C_DlgToggle0:
            return true;
        case C_DlgToggle0 + 1:
            return setLogin_;
        case C_DlgToggle0 + 2:
        case C_DlgToggle0 + 3:
            return true;
        case C_DlgToggle0 + 4:
            return !active_;
        case C_DlgNum0: case C_DlgNum0 + 1: case C_DlgNum0 + 2:
        case C_DlgNum0 + 3: case C_DlgNum0 + 4: case C_DlgNum0 + 5:
            return !active_;
        default:
            return true;
    }
}

void App::drawButtonBase(Gfx& gfx, const D2D1_RECT_F& rect, int controlId, bool enabled, float radius) {
    float h = (enabled && controlId >= 0) ? hover_[controlId] : 0.0f;
    float p = (enabled && controlId >= 0) ? press_[controlId] : 0.0f;
    float alpha = enabled ? 1.0f : 0.42f;
    gfx.fillRound(rect, radius, theme_.buttonBg, alpha);
    if (h > 0.001f) gfx.fillRound(rect, radius, light_ ? 0xFFFFFFFF : 0xFFFFFFFF, (light_ ? 0.20f : 0.08f) * h * alpha);
    if (p > 0.001f) gfx.fillRound(rect, radius, 0xFF000000, 0.10f * p * alpha);
    gfx.strokeRound(rect, radius, theme_.buttonBorder, 1.0f, alpha);
}

void App::drawSwitch(Gfx& gfx, const D2D1_RECT_F& rect, bool on, bool enabled, int controlId) {
    int index = controlId - C_DlgToggle0;
    float t = 0.0f;
    if (index >= 0 && index < 5) t = clampf(toggleAnim_[index], 0.0f, 1.0f);
    else t = on ? 1.0f : 0.0f;
    float alpha = enabled ? 1.0f : 0.38f;
    float h = (enabled && controlId >= 0) ? hover_[controlId] : 0.0f;
    float radius = (rect.bottom - rect.top) / 2.0f;
    D2D1_RECT_F r = rect;
    if (t < 0.99f) {
        gfx.strokeRound(r, radius, theme_.muted, 1.5f, (1.0f - t) * alpha);
        if (h > 0.01f) gfx.fillRound(r, radius, theme_.text, 0.06f * h * alpha);
    }
    if (t > 0.01f) {
        gfx.fillRound(r, radius, theme_.mint, t * alpha);
        if (h > 0.01f) gfx.fillRound(r, radius, 0xFFFFFFFF, 0.10f * h * t * alpha);
    }
    float cy = (r.top + r.bottom) / 2.0f;
    float knobX = r.left + 10.0f + t * ((r.right - r.left) - 20.0f);
    uint32_t knobColor = t > 0.5f ? (light_ ? 0xFFFFFFFF : 0xFF10231F) : theme_.muted;
    gfx.circle(knobX, cy, 6.0f, knobColor, alpha);
}

void App::render() {
    if (!graphicsReady_ || !d2dContext_ || !targetBitmap_) return;
    layout();
    if (!frameGfx_) frameGfx_ = std::make_unique<Gfx>();
    frameGfx_->init(d2dContext_.Get());
    d2dContext_->BeginDraw();
    d2dContext_->SetTransform(D2D1::Matrix3x2F::Identity());
    drawFrame(*frameGfx_, false);
    HRESULT hr = d2dContext_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        createTargetBitmap();
        frameGfx_.reset();
    }
    if (swap_) swap_->Present(0, 0);
    dirty_ = false;
}

void App::drawFrame(Gfx& gfx, bool offscreen) {
    D2D1_RECT_F full = makeRect(0, 0, width_, height_);
    if (offscreen || !backdropActive_) {
        gfx.fill(full, theme_.baseBackdrop);
        // Subtle vertical depth so the fallback still looks layered.
        gfx.fill(makeRect(0, 0, width_, height_ * 0.55f), light_ ? 0xFFFFFFFF : 0xFFFFFFFF, light_ ? 0.25f : 0.025f);
    }
    gfx.fill(full, theme_.rootTint);
    drawTitleBar(gfx);

    gfx.rt->PushAxisAlignedClip(makeRect(0, kTitleH, width_, height_ - kTitleH), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    drawHeader(gfx);
    drawCodecCard(gfx);
    drawRoutingCard(gfx);
    drawMeterCard(gfx);
    drawStartButton(gfx);
    drawErrorBar(gfx);
    if (scrollbarVisible_) drawScrollbar(gfx, scrollTrack_, scrollThumb_.top, scrollThumb_.bottom - scrollThumb_.top, theme_.scrollThumb);
    gfx.rt->PopAxisAlignedClip();

    if (!settingsOpen_ && openCombo_ >= 0) drawComboPopup(gfx);
    if (settingsOpen_) drawSettingsOverlay(gfx);
    if (!settingsOpen_) drawTooltip(gfx);
}

void App::drawTitleBar(Gfx& gfx) {
    auto captionBackground = [&](const D2D1_RECT_F& r, int id, bool close) {
        float h = hover_[id], p = press_[id];
        if (close) {
            if (h > 0.001f) gfx.fill(r, 0xFFC42B1C, h);
            if (p > 0.001f) gfx.fill(r, 0xFFA52419, p * h);
        } else {
            if (h > 0.001f) gfx.fill(r, light_ ? 0xFF000000 : 0xFFFFFFFF, (light_ ? 0.06f : 0.08f) * h);
            if (p > 0.001f) gfx.fill(r, light_ ? 0xFF000000 : 0xFF000000, 0.06f * p);
        }
    };
    captionBackground(minBtn_, C_Min, false);
    captionBackground(maxBtn_, C_Max, false);
    captionBackground(closeBtn_, C_Close, true);
    float cy = 16.0f;
    uint32_t glyph = theme_.captionGlyph;
    // Minimize
    {
        float cx = (minBtn_.left + minBtn_.right) / 2;
        gfx.line(cx - 5, cy, cx + 5, cy, glyph, 1.0f);
    }
    // Maximize / restore
    {
        float cx = (maxBtn_.left + maxBtn_.right) / 2;
        if (IsZoomed(hwnd_)) {
            gfx.strokeRound(makeRect(cx - 3.5f, cy - 4.5f, 8.0f, 8.0f), 0.5f, glyph, 1.0f);
            gfx.strokeRound(makeRect(cx - 5.0f, cy - 2.5f, 8.0f, 8.0f), 0.5f, glyph, 1.0f);
        } else {
            gfx.strokeRound(makeRect(cx - 5.0f, cy - 5.0f, 10.0f, 10.0f), 0.5f, glyph, 1.0f);
        }
    }
    // Close
    {
        float cx = (closeBtn_.left + closeBtn_.right) / 2;
        bool hot = hover_[C_Close] > 0.2f;
        uint32_t closeGlyph = hot ? 0xFFFFFFFF : glyph;
        gfx.line(cx - 5, cy - 5, cx + 5, cy + 5, closeGlyph, 1.0f);
        gfx.line(cx + 5, cy - 5, cx - 5, cy + 5, closeGlyph, 1.0f);
    }
}

void App::drawHeader(Gfx& gfx) {
    float top = headerIcon_.top;
    gfx.fillRound(headerIcon_, 12.0f, 0x2038C8A1);
    const float heights[6] = {12, 24, 18, 30, 14, 22};
    float barX = headerIcon_.left + 12.0f;
    float barAreaTop = top + 12.0f;
    for (int i = 0; i < 6; ++i) {
        float y = barAreaTop + (30.0f - heights[i]) / 2.0f;
        gfx.fillRound(makeRect(barX + i * 6.0f, y, 3.0f, heights[i]), 1.5f, theme_.mint);
    }
    float titleX = headerIcon_.right + 14.0f;
    float titleW = measureWidth(L"AC3-DTS Bridge", 23, 600) + 2.0f;
    drawText(gfx, L"AC3-DTS Bridge", makeRect(titleX, top, titleW, 54.0f), 23, 600, theme_.text,
        DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    float brandX = titleX + titleW + 14.0f + 6.0f;
    const std::wstring brand = L"JOEWONGAUDIO";
    for (wchar_t ch : brand) {
        std::wstring single(1, ch);
        float w = measureWidth(single, 10, 400);
        drawText(gfx, single, makeRect(brandX, top, w + 4.0f, 54.0f), 10, 400, theme_.muted,
            DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        brandX += w + 1.8f;
    }
    std::wstring state = stateText();
    gfx.fillRound(statePill_, 19.0f, theme_.statePill);
    if (hover_[C_StatePill] > 0.001f) gfx.fillRound(statePill_, 19.0f, light_ ? 0xFFFFFFFF : 0xFFFFFFFF, 0.05f * hover_[C_StatePill]);
    drawText(gfx, state, statePill_, 14, 400, theme_.muted, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    bool settingsEnabled = controlEnabled(C_Settings) && !settingsOpen_;
    drawButtonBase(gfx, settingsBtn_, C_Settings, settingsEnabled, 12.0f);
    float alpha = settingsEnabled ? 1.0f : 0.42f;
    float textW = measureWidth(i18n::tr(L"设置"), 14, 400);
    float totalW = 14.0f + 6.0f + textW;
    float contentX = (settingsBtn_.left + settingsBtn_.right) / 2 - totalW / 2;
    D2D1_RECT_F iconRect = makeRect(contentX, settingsBtn_.top, 14.0f, 44.0f);
    drawIcon(gfx, L"\uE713", iconRect, 14.0f, theme_.text, alpha);
    drawText(gfx, i18n::tr(L"设置"), makeRect(contentX + 20.0f, settingsBtn_.top, textW + 2.0f, 44.0f), 14, 400, theme_.text,
        DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, 0, alpha);
}

void App::drawCodecCard(Gfx& gfx) {
    gfx.fillRound(codecCard_, 22.0f, theme_.card);
    gfx.strokeRound(codecCard_, 22.0f, theme_.cardBorder, 1.0f);
    drawText(gfx, i18n::tr(L"编码格式"), makeRect(codecCard_.left + 22.0f, codecCard_.top + 33.0f, 200.0f, 20.0f), 15, 400, theme_.text);

    auto codecButton = [&](const D2D1_RECT_F& rect, const std::wstring& title, const std::wstring& subtitle,
                           float subtitleSize, bool selected, bool enabled, int controlId) {
        float alpha = enabled ? 1.0f : 0.42f;
        uint32_t bg = selected ? theme_.accentBg : theme_.inactiveBg;
        uint32_t border = selected ? theme_.accentBorder : theme_.inactiveBorder;
        gfx.fillRound(rect, 12.0f, bg, alpha);
        if (hover_[controlId] > 0.001f) gfx.fillRound(rect, 12.0f, 0xFFFFFFFF, (light_ ? 0.18f : 0.07f) * hover_[controlId] * alpha);
        if (press_[controlId] > 0.001f) gfx.fillRound(rect, 12.0f, 0xFF000000, 0.10f * press_[controlId] * alpha);
        gfx.strokeRound(rect, 12.0f, border, 1.0f, alpha);
        float contentW = rect.right - rect.left - 44.0f;
        float titleH = measureHeight(title, 25, 600, contentW);
        float subH = measureHeight(subtitle, subtitleSize, 400, contentW);
        float totalH = titleH + 10.0f + subH;
        float y = rect.top + (rect.bottom - rect.top - totalH) / 2.0f;
        drawText(gfx, title, makeRect(rect.left + 22.0f, y, contentW, titleH + 2.0f), 25, 600, theme_.text,
            DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, false, 0, alpha);
        drawText(gfx, subtitle, makeRect(rect.left + 22.0f, y + titleH + 10.0f, contentW, subH + 2.0f), subtitleSize, 400, theme_.muted,
            DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, false, 0, alpha);
    };
    codecButton(ac3Btn_, L"AC-3", L"48 kHz · 640 kbps", 13.0f, settings_.codec == L"ac3", controlEnabled(C_Ac3), C_Ac3);
    codecButton(dtsBtn_, L"DTS Core", L"48 kHz · 1.411 Mbps · BETA", 12.0f, settings_.codec == L"dts", controlEnabled(C_Dts), C_Dts);
}

void App::drawRoutingCard(Gfx& gfx) {
    gfx.fillRound(routingCard_, 22.0f, theme_.card);
    gfx.strokeRound(routingCard_, 22.0f, theme_.cardBorder, 1.0f);
    float top = routingCard_.top + 22.0f;
    drawText(gfx, i18n::tr(L"音频路由"), makeRect(routingCard_.left + 22.0f, top, 180.0f, 44.0f), 15, 400, theme_.text,
        DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    bool refreshEnabled = controlEnabled(C_Refresh);
    drawButtonBase(gfx, refreshBtn_, C_Refresh, refreshEnabled, 12.0f);

    drawText(gfx, i18n::tr(L"刷新"), refreshBtn_, 14, 400, theme_.text, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
        false, 0, refreshEnabled ? 1.0f : 0.42f);

    float labelTop = inputCombo_.top - 9.0f - 18.0f;
    float colW = inputCombo_.right - inputCombo_.left;
    drawText(gfx, i18n::tr(L"虚拟输入 / 系统回环"), makeRect(inputCombo_.left, labelTop, colW, 18.0f), 13, 400, theme_.muted);
    drawText(gfx, i18n::tr(L"数字输出 · HDMI / S/PDIF"), makeRect(outputCombo_.left, labelTop, colW, 18.0f), 13, 400, theme_.muted);
    {
        bool linkEnabled = controlEnabled(C_Settings);
        float h = linkEnabled ? hover_[C_VbcLink] : 0.0f;
        uint32_t linkColor = h > 0.001f ? theme_.text : theme_.mint;
        drawText(gfx, i18n::tr(L"安装虚拟声卡驱动 ›"), vbcLink_, 11, 400, linkColor,
            DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, 0, linkEnabled ? 1.0f : 0.42f);
        if (h > 0.01f) gfx.line(vbcLink_.left, vbcLink_.bottom - 1.0f, vbcLink_.right, vbcLink_.bottom - 1.0f, theme_.mint, 1.0f, h);
    }

    auto combo = [&](const D2D1_RECT_F& rect, const std::wstring& placeholder, int selected,
                     const std::vector<Endpoint>& list, int controlId, bool enabled) {
        float alpha = enabled ? 1.0f : 0.42f;
        float h = enabled ? hover_[controlId] : 0.0f;
        float p = enabled ? press_[controlId] : 0.0f;
        gfx.fillRound(rect, 12.0f, theme_.field, alpha);
        if (h > 0.001f) gfx.fillRound(rect, 12.0f, light_ ? 0xFFFFFFFF : 0xFFFFFFFF, 0.06f * h * alpha);
        if (p > 0.001f) gfx.fillRound(rect, 12.0f, 0xFF000000, 0.08f * p * alpha);
        gfx.strokeRound(rect, 12.0f, theme_.fieldBorder, 1.0f, alpha);
        bool has = selected >= 0 && selected < int(list.size());
        std::wstring text = has ? list[selected].name : placeholder;
        uint32_t textColor = has ? theme_.text : theme_.muted;
        drawText(gfx, text, makeRect(rect.left + 14.0f, rect.top, std::max(10.0f, rect.right - rect.left - 46.0f), rect.bottom - rect.top),
            14, 400, textColor, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, 0, alpha);
        float cx = rect.right - 20.0f, cy = (rect.top + rect.bottom) / 2.0f;
        gfx.line(cx - 4.0f, cy - 2.0f, cx, cy + 2.0f, theme_.muted, 1.2f, alpha);
        gfx.line(cx, cy + 2.0f, cx + 4.0f, cy - 2.0f, theme_.muted, 1.2f, alpha);
    };
    combo(inputCombo_, i18n::tr(L"选择音频输入"), selectedInput_, inputs_, C_InputCombo, controlEnabled(C_InputCombo));
    combo(outputCombo_, i18n::tr(L"选择数字输出"), selectedOutput_, outputs_, C_OutputCombo, controlEnabled(C_OutputCombo));

    float infoTop = inputCombo_.bottom + 9.0f;
    float inH = measureHeight(inputInfoText(), 13, 400, colW);
    float outH = measureHeight(outputInfoText(), 13, 400, colW);
    drawText(gfx, inputInfoText(), makeRect(inputCombo_.left, infoTop, colW, inH + 2.0f), 13, 400, theme_.muted,
        DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);
    drawText(gfx, outputInfoText(), makeRect(outputCombo_.left, infoTop, colW, outH + 2.0f), 13, 400, theme_.muted,
        DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);
    float arrowX = inputCombo_.right + 14.0f;
    float row2Top = inputCombo_.top - 27.0f;
    float row2Bottom = infoTop + std::max(inH, outH);
    drawText(gfx, L"→", makeRect(arrowX, row2Top, 24.0f, std::max(20.0f, row2Bottom - row2Top)), 23, 400, theme_.mint,
        DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    drawText(gfx, i18n::tr(L"PCM  →  编码  →  IEC 61937"), makeRect(routingCard_.left + 22.0f, monitorBtn_.top, 280.0f, 44.0f), 12, 400, theme_.muted,
        DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    bool monitorEnabled = controlEnabled(C_Monitor);
    drawButtonBase(gfx, monitorBtn_, C_Monitor, monitorEnabled, 12.0f);
    bool monitoring = active_ && mode_ == L"monitor";
    drawText(gfx, monitoring ? i18n::tr(L"停止监听") : i18n::tr(L"监听电平"), monitorBtn_, 14, 400, theme_.text,
        DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, 0, monitorEnabled ? 1.0f : 0.42f);
}

void App::drawStartButton(Gfx& gfx) {
    bool enabled = controlEnabled(C_Start);
    float alpha = enabled ? 1.0f : 0.42f;
    bool activeLook = active_ && mode_ == L"start";
    uint32_t bg = activeLook ? theme_.accentBg : (light_ ? 0xE8FFFFFF : 0xB52A3544);
    uint32_t border = activeLook ? theme_.accentBorder : theme_.inactiveBorder;
    gfx.fillRound(startBtn_, 22.0f, bg, alpha);
    if (hover_[C_Start] > 0.001f && enabled) gfx.fillRound(startBtn_, 22.0f, 0xFFFFFFFF, (light_ ? 0.18f : 0.07f) * hover_[C_Start] * alpha);
    if (press_[C_Start] > 0.001f && enabled) gfx.fillRound(startBtn_, 22.0f, 0xFF000000, 0.10f * press_[C_Start] * alpha);
    gfx.strokeRound(startBtn_, 22.0f, border, 1.0f, alpha);

    float cy = (startBtn_.top + startBtn_.bottom) / 2.0f;
    std::wstring label = startLabelText();
    std::wstring detail = startDetailText();
    float labelH = measureHeight(label, 21, 600, startBtn_.right - startBtn_.left - 70.0f);
    float detailH = measureHeight(detail, 11, 400, startBtn_.right - startBtn_.left - 70.0f);
    float stackH = labelH + 3.0f + detailH;
    float stackTop = cy - stackH / 2.0f;
    float iconX = startBtn_.left + 18.0f;
    drawIcon(gfx, activeLook ? L"\uE71A" : L"\uE768", makeRect(iconX, cy - 14.0f, 22.0f, 28.0f), 22.0f, theme_.text, alpha);
    float textX = iconX + 22.0f + 12.0f;
    float textW = startBtn_.right - 18.0f - textX;
    drawText(gfx, label, makeRect(textX, stackTop, textW, labelH + 2.0f), 21, 600, theme_.text,
        DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, false, 0, alpha);
    drawText(gfx, detail, makeRect(textX, stackTop + labelH + 3.0f, textW, detailH + 2.0f), 11, 400, theme_.muted,
        DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, false, 0, alpha);
}

void App::drawErrorBar(Gfx& gfx) {
    if (!errorVisible_ || lastError_.empty()) return;
    gfx.fillRound(errorBar_, 4.0f, theme_.errorBg);
    gfx.strokeRound(errorBar_, 4.0f, theme_.errorBorder, 1.0f);
    float cy = (errorBar_.top + errorBar_.bottom) / 2.0f;
    drawIcon(gfx, L"\uE7BA", makeRect(errorBar_.left + 16.0f, cy - 10.0f, 20.0f, 20.0f), 16.0f, theme_.warn);
    float textX = errorBar_.left + 16.0f + 20.0f + 12.0f;
    float textW = errorClose_.left - 12.0f - textX;
    drawText(gfx, lastError_, makeRect(textX, errorBar_.top + 12.0f, textW, errorBar_.bottom - errorBar_.top - 24.0f), 14, 400,
        theme_.text, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, true);
    if (hover_[C_ErrorClose] > 0.001f)
        gfx.fillRound(errorClose_, 6.0f, light_ ? 0xFF000000 : 0xFFFFFFFF, 0.07f * hover_[C_ErrorClose]);
    float cx = (errorClose_.left + errorClose_.right) / 2.0f;
    gfx.line(cx - 4.5f, cy - 4.5f, cx + 4.5f, cy + 4.5f, theme_.muted, 1.2f);
    gfx.line(cx + 4.5f, cy - 4.5f, cx - 4.5f, cy + 4.5f, theme_.muted, 1.2f);
}

void App::drawComboPopup(Gfx& gfx) {
    if (openCombo_ < 0) return;
    const std::vector<Endpoint>& list = openCombo_ == 0 ? inputs_ : outputs_;
    gfx.fillRound(makeRect(comboPopup_.left, comboPopup_.top + 3.0f, comboPopup_.right - comboPopup_.left, comboPopup_.bottom - comboPopup_.top),
        8.0f, 0xFF000000, 0.22f);
    gfx.fillRound(comboPopup_, 8.0f, light_ ? 0xFFF8FAFC : 0xFF182432);
    gfx.strokeRound(comboPopup_, 8.0f, theme_.fieldBorder, 1.0f);
    gfx.rt->PushAxisAlignedClip(comboPopup_, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    if (list.empty()) {
        drawText(gfx, i18n::tr(L"没有可用设备"), makeRect(comboPopup_.left, comboPopup_.top, comboPopup_.right - comboPopup_.left, comboPopup_.bottom - comboPopup_.top),
            14, 400, theme_.muted, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    } else {
        int selected = openCombo_ == 0 ? selectedInput_ : selectedOutput_;
        for (size_t i = 0; i < comboItemRects_.size() && i < list.size(); ++i) {
            const D2D1_RECT_F& item = comboItemRects_[i];
            if (item.bottom < comboPopup_.top || item.top > comboPopup_.bottom) continue;
            if (int(i) == selected) gfx.fillRound(item, 6.0f, theme_.mint, 0.16f);
            if (int(i) == comboHover_) gfx.fillRound(item, 6.0f, light_ ? 0xFF000000 : 0xFFFFFFFF, light_ ? 0.06f : 0.08f);
            drawText(gfx, list[i].name, makeRect(item.left + 10.0f, item.top, std::max(10.0f, item.right - item.left - 20.0f), item.bottom - item.top),
                14, 400, theme_.text, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }
    gfx.rt->PopAxisAlignedClip();
    float totalH = list.empty() ? 40.0f : float(list.size()) * 36.0f;
    float viewH = comboPopup_.bottom - comboPopup_.top - 8.0f;
    if (totalH > viewH + 0.5f) {
        float trackH = comboPopup_.bottom - comboPopup_.top - 8.0f;
        float thumbH = std::max(20.0f, trackH * viewH / totalH);
        float maxScroll = totalH - viewH;
        float thumbY = comboPopup_.top + 4.0f + (trackH - thumbH) * (maxScroll > 0 ? comboScroll_ / maxScroll : 0);
        gfx.fillRound(makeRect(comboPopup_.right - 8.0f, thumbY, 3.0f, thumbH), 1.5f, theme_.scrollThumb);
    }
}

void App::drawScrollbar(Gfx& gfx, const D2D1_RECT_F& track, float thumbY, float thumbH, uint32_t colorArgb) {
    if (track.right <= track.left || thumbH <= 0) return;
    gfx.fillRound(makeRect(track.left, thumbY, track.right - track.left, thumbH), 3.0f, colorArgb);
}

void App::drawTooltip(Gfx& gfx) {
    if (tooltipControl_ < 0 || mouseX_ < 0) return;
    unsigned long long now = GetTickCount64();
    if (now - tooltipStart_ < 600) return;
    std::wstring text;
    if (tooltipControl_ == C_StatePill)
        text = i18n::tr(L"实时管线延迟估计：输入采集到对应 IEC 码流包开始输出，包含采集、排队、编码处理及输出缓冲；不含功放解码和扬声器延迟。无有效时间戳时显示 --。");
    else if (tooltipControl_ == C_MeterTitle)
        text = outputView_ ? i18n::tr(L"增益与 Solo 后、编码前的输出 PCM 电平（dBFS）；红线为保持的过载记录")
                           : i18n::tr(L"增益与 Solo 处理前的输入电平（dBFS）");
    else if (tooltipControl_ >= C_Clip0 && tooltipControl_ <= C_Clip5)
        text = i18n::tr(L"点击清除该声道的输出过载记忆");
    else if (tooltipControl_ >= C_Fader0 && tooltipControl_ <= C_Fader5)
        text = i18n::tr(L"拖动电平表上的推子调整增益（±12 dB）；双击归零");
    else if (tooltipControl_ >= C_Solo0 && tooltipControl_ <= C_Solo5)
        text = i18n::tr(L"Solo：仅保留该声道，仍从原扬声器位置输出；再次点击恢复全部");
    if (text.empty()) return;
    float maxW = 286.0f;
    float textW = std::min(maxW, measureWidth(text, 12, 400) + 2.0f);
    if (textW < 80.0f) textW = 80.0f;
    float textH = measureHeight(text, 12, 400, textW);
    float w = textW + 20.0f, h = textH + 16.0f;
    float x = clampf(mouseX_ + 12.0f, 8.0f, width_ - w - 8.0f);
    float y = mouseY_ + 18.0f;
    if (y + h > height_ - 8.0f) y = mouseY_ - h - 8.0f;
    y = clampf(y, 8.0f, height_ - h - 8.0f);
    D2D1_RECT_F box = makeRect(x, y, w, h);
    gfx.fillRound(box, 6.0f, theme_.tooltipBg);
    gfx.strokeRound(box, 6.0f, theme_.tooltipBorder, 1.0f);
    drawText(gfx, text, makeRect(x + 10.0f, y + 8.0f, textW, textH + 2.0f), 12, 400, theme_.text,
        DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);
}

} // namespace ac3
