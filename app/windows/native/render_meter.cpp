#include "app.h"
#include "gfx.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ac3 {

void App::drawMeterCard(Gfx& gfx) {
    gfx.fillRound(meterCard_, 22.0f, theme_.card);
    gfx.strokeRound(meterCard_, 22.0f, theme_.cardBorder, 1.0f);
    std::wstring title = outputView_ ? i18n::tr(L"输出电平") : i18n::tr(L"输入电平");
    drawText(gfx, title, makeRect(meterCard_.left + 22.0f, meterCard_.top + 22.0f, std::max(40.0f, meterCard_.right - meterCard_.left - 130.0f), 28.0f),
        15, 400, theme_.text, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    drawButtonBase(gfx, meterViewBtn_, C_MeterView, true, 12.0f);
    drawText(gfx, outputView_ ? i18n::tr(L"查看输入") : i18n::tr(L"查看输出"), meterViewBtn_, 11, 400, theme_.text,
        DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    const std::wstring labels[6] = {L"FL", L"FR", L"C", L"LFE", L"SL", L"SR"};
    for (int i = 0; i < 6; ++i) {
        const D2D1_RECT_F& track = trackRect_[i];
        float w = track.right - track.left;
        float labelTop = track.top - 48.0f;
        drawText(gfx, labels[i], makeRect(track.left, labelTop, w, 14.0f), 10, 400, theme_.label,
            DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        if (hover_[C_Clip0 + i] > 0.001f && controlEnabled(C_Clip0 + i))
            gfx.fillRound(clipRect_[i], 2.0f, 0xFFFFFFFF, 0.16f * hover_[C_Clip0 + i]);
        double level = outputView_ ? outputShown_[i] : shown_[i];
        bool clipHeld = outputView_ && ((outputClips_ >> i) & 1u) != 0;
        if (clipHeld) gfx.fillRound(clipRect_[i], 2.0f, 0xFFFF465A);
        float value = float(level);
        if (value > 12.0f) value = 12.0f;
        if (value < -60.0f) value = -60.0f;
        wchar_t valueText[24]{};
        if (value <= -59.9f) wcscpy_s(valueText, L"−∞");
        else std::swprintf(valueText, std::size(valueText), L"%.0f", value);
        drawText(gfx, valueText, makeRect(track.left, clipRect_[i].bottom + 5.0f, w, 13.0f), 10, 400, theme_.muted,
            DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

        gfx.fillRound(track, 4.0f, theme_.trackBg);
        float fraction = (clampf(value, -60.0f, 0.0f) + 60.0f) / 60.0f;
        float trackH = track.bottom - track.top;
        if (fraction > 0.002f && trackH > 2.0f) {
            float fillH = std::max(1.0f, trackH * fraction);
            D2D1_RECT_F fillRect = makeRect(track.left, track.bottom - fillH, w, fillH);
            gfx.trackFill->SetTransform(D2D1::Matrix3x2F::Scale(w, fillH) * D2D1::Matrix3x2F::Translation(track.left, track.bottom - fillH));
            gfx.rt->FillRoundedRectangle(D2D1::RoundedRect(fillRect, 3.0f, 3.0f), gfx.trackFill.Get());
        }
        float centerY = track.top + trackH / 2.0f;
        gfx.line(track.left, centerY, track.right, centerY, 0x709BA9BF, 1.0f);

        double gain = clampf(float(settings_.gainDb[i]), -12.0f, 12.0f);
        float thumbH = 28.0f;
        float usable = std::max(1.0f, trackH - thumbH);
        float center = track.top + thumbH / 2.0f + float(1.0 - (gain + 12.0) / 24.0) * usable;
        D2D1_RECT_F capRect = makeRect(track.left, center - thumbH / 2.0f, w, thumbH);
        drawFaderCap(gfx, capRect, i, false);

        drawText(gfx, gainText(i), makeRect(track.left, track.bottom + 5.0f, w, 12.0f), 9, 400, theme_.muted,
            DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

        const D2D1_RECT_F& solo = soloRect_[i];
        bool on = solo_[i];
        gfx.fillRound(solo, 5.0f, on ? theme_.soloOnBg : theme_.soloOffBg);
        if (hover_[C_Solo0 + i] > 0.001f)
            gfx.fillRound(solo, 5.0f, 0xFFFFFFFF, (on ? 0.08f : 0.07f) * hover_[C_Solo0 + i]);
        if (press_[C_Solo0 + i] > 0.001f)
            gfx.fillRound(solo, 5.0f, 0xFF000000, 0.10f * press_[C_Solo0 + i]);
        drawText(gfx, L"S", solo, 12, 600, on ? theme_.soloOnText : theme_.soloOffText,
            DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
}

void App::drawFaderCap(Gfx& gfx, const D2D1_RECT_F& rect, int channel, bool disabled) {
    float sx = (rect.right - rect.left) / 56.0f;
    float sy = (rect.bottom - rect.top) / 32.0f;
    auto X = [&](float x) { return rect.left + x * sx; };
    auto Y = [&](float y) { return rect.top + y * sy; };
    auto rr = [&](float x, float y, float w, float h, float r) {
        return D2D1::RoundedRect(D2D1::RectF(X(x), Y(y), X(x + w), Y(y + h)), r * sx, r * sy);
    };
    float alpha = disabled ? 0.4f : 1.0f;

    // Drop shadow and dark base.
    gfx.fillRound(makeRect(X(2), Y(6), 52 * sx, 25 * sy), 4 * sx, 0xFF000000, 0.24f * alpha);
    gfx.fillRound(makeRect(X(3), Y(4), 50 * sx, 25 * sy), 3 * sx, 0xFF030B12, 0.68f * alpha);

    // Outer metallic rim.
    D2D1_MATRIX_3X2_F transform = D2D1::Matrix3x2F::Scale(sx, sy) * D2D1::Matrix3x2F::Translation(rect.left, rect.top);
    gfx.capRim->SetTransform(transform);
    gfx.rt->FillRoundedRectangle(rr(2, 1.5f, 52, 26.5f, 3.5f), gfx.capRim.Get());
    gfx.solid->SetColor(color(0xFF17242D, alpha));
    gfx.rt->DrawRoundedRectangle(rr(2, 1.5f, 52, 26.5f, 3.5f), gfx.solid.Get(), 1.0f);

    // Side bevels.
    gfx.capLeft->SetTransform(transform);
    gfx.rt->FillRoundedRectangle(rr(3.5f, 3.5f, 4.5f, 22, 1.5f), gfx.capLeft.Get());
    gfx.capRight->SetTransform(transform);
    gfx.rt->FillRoundedRectangle(rr(48.0f, 3.5f, 4.5f, 22, 1.5f), gfx.capRight.Get());

    // Central face.
    gfx.capFace->SetTransform(transform);
    gfx.rt->FillRoundedRectangle(rr(6.5f, 4.0f, 43.0f, 21.0f, 2.0f), gfx.capFace.Get());
    gfx.solid->SetColor(color(0xFFFFFFFF, 0.43f * alpha));
    gfx.rt->DrawRoundedRectangle(rr(6.5f, 4.0f, 43.0f, 21.0f, 2.0f), gfx.solid.Get(), 0.7f);

    // Highlights and grip grooves.
    float lw = std::max(0.6f, 0.8f * sy);
    gfx.line(X(9), Y(5), X(47), Y(5), 0xFFFFFFFF, lw, 0.72f * alpha);
    gfx.line(X(9), Y(24), X(47), Y(24), 0xFF263641, lw, 0.8f * alpha);
    for (float gy : {8.0f, 10.0f, 20.0f, 22.0f}) {
        gfx.line(X(11), Y(gy), X(45), Y(gy), 0xFF263944, 0.65f * sy, 0.52f * alpha);
        gfx.line(X(11), Y(gy + 0.7f), X(45), Y(gy + 0.7f), 0xFFFFFFFF, 0.65f * sy, 0.58f * alpha);
    }
    // Recessed centre stripe.
    D2D1_RECT_F stripe = makeRect(X(7), Y(13), 42 * sx, 6 * sy);
    gfx.fill(stripe, 0xFF172630, alpha);
    gfx.solid->SetColor(color(0xFF0B151E, 0.75f * alpha));
    gfx.rt->DrawRectangle(stripe, gfx.solid.Get(), 0.75f);
    gfx.line(X(7.5f), Y(13.7f), X(48.5f), Y(13.7f), 0xFF000B11, 0.7f * sy, 0.7f * alpha);
    gfx.line(X(7.5f), Y(19.5f), X(48.5f), Y(19.5f), 0xFFECF5F7, 0.7f * sy, 0.7f * alpha);
    gfx.capIndex->SetTransform(transform);
    gfx.rt->DrawLine(D2D1::Point2F(X(7.5f), Y(16)), D2D1::Point2F(X(48.5f), Y(16)), gfx.capIndex.Get(), 1.5f * sy);
    gfx.line(X(2.5f), Y(16), X(5.5f), Y(16), 0xFF9CEDD5, 1.3f, alpha);
    gfx.line(X(50.5f), Y(16), X(53.5f), Y(16), 0xFF9CEDD5, 1.3f, alpha);

    int cid = C_Fader0 + channel;
    float h = disabled ? 0.0f : hover_[cid];
    float p = disabled ? 0.0f : press_[cid];
    if (h > 0.001f || p > 0.001f) {
        D2D1_RECT_F edge = makeRect(X(1), Y(1), 54 * sx, 27 * sy);
        float edgeOpacity = p > 0.5f ? 1.0f : h * 0.85f;
        gfx.strokeRound(edge, 3 * sx, 0xFFA6F5DE, 1.0f, edgeOpacity);
        if (p > 0.001f) gfx.fillRound(edge, 3 * sx, 0xFF000000, 0.18f * p);
    }
}

void App::drawSettingsOverlay(Gfx& gfx) {
    if (!settingsOpen_) return;
    float anim = clampf(settingsAnim_, 0.0f, 1.0f);
    gfx.fill(makeRect(0, 0, width_, height_), theme_.dim, anim);
    // Soft layered shadow.
    for (int i = 3; i >= 1; --i) {
        float spread = float(i) * 4.0f;
        gfx.fillRound(makeRect(dlgRect_.left - spread, dlgRect_.top - spread + 6.0f,
            dlgRect_.right - dlgRect_.left + spread * 2, dlgRect_.bottom - dlgRect_.top + spread * 2),
            10.0f + spread, 0xFF000000, 0.045f * anim);
    }
    gfx.fillRound(dlgRect_, 8.0f, theme_.dialogBg);
    gfx.strokeRound(dlgRect_, 8.0f, theme_.dialogBorder, 1.0f);
    drawText(gfx, i18n::tr(L"设置"), makeRect(dlgRect_.left + 24.0f, dlgRect_.top + 12.0f, 200.0f, 36.0f), 20, 600, theme_.text,
        DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (hover_[C_DlgClose] > 0.001f) gfx.fillRound(dlgClose_, 6.0f, light_ ? 0xFF000000 : 0xFFFFFFFF, 0.07f * hover_[C_DlgClose]);
    {
        float cx = (dlgClose_.left + dlgClose_.right) / 2, cy = (dlgClose_.top + dlgClose_.bottom) / 2;
        gfx.line(cx - 4.5f, cy - 4.5f, cx + 4.5f, cy + 4.5f, theme_.muted, 1.2f);
        gfx.line(cx + 4.5f, cy - 4.5f, cx - 4.5f, cy + 4.5f, theme_.muted, 1.2f);
    }

    gfx.rt->PushAxisAlignedClip(dlgBody_, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    for (const SettingItem& item : settingsItems_) {
        const D2D1_RECT_F& r = item.rect;
        if (r.bottom < dlgBody_.top - 4.0f || r.top > dlgBody_.bottom + 4.0f) continue;
        switch (item.kind) {
            case 0: // section
                drawText(gfx, item.text, makeRect(r.left, r.top, r.right - r.left, r.bottom - r.top), 16, 600, theme_.mint,
                    DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
                break;
            case 1: // paragraph
                drawText(gfx, item.text, makeRect(r.left, r.top, r.right - r.left, r.bottom - r.top), 14, 400, theme_.muted,
                    DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);
                break;
            case 2: { // toggle
                int cid = C_DlgToggle0 + item.index;
                bool enabled = controlEnabled(cid);
                float labelH = r.bottom - r.top - 24.0f;
                drawText(gfx, item.text, makeRect(r.left, r.top, r.right - r.left, labelH), 14, 400, theme_.text,
                    DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, false, 0, enabled ? 1.0f : 0.42f);
                bool value = item.index == 0 ? setLogin_ : item.index == 1 ? setMin_ : item.index == 2 ? setAuto_
                    : item.index == 3 ? setReconnect_ : setGaming_;
                D2D1_RECT_F sw = makeRect(r.left, r.bottom - 20.0f, 40.0f, 20.0f);
                drawSwitch(gfx, sw, value, enabled, cid);
                break;
            }
            case 3: { // button
                int cid = C_DlgButton0 + item.index;
                drawButtonBase(gfx, r, cid, true, 12.0f);
                drawText(gfx, item.text, r, 14, 400, theme_.text, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                break;
            }
            case 4: { // number box
                int cid = C_DlgNum0 + item.index;
                bool enabled = controlEnabled(cid);
                float alpha = enabled ? 1.0f : 0.42f;
                drawText(gfx, item.text, makeRect(r.left, r.top, r.right - r.left, 18.0f), 12, 400, theme_.muted);
                D2D1_RECT_F field = makeRect(r.left, r.bottom - 32.0f, r.right - r.left, 32.0f);
                gfx.fillRound(field, 4.0f, theme_.field, alpha);
                if (setFocusNum_ == item.index) gfx.strokeRound(field, 4.0f, theme_.mint, 1.5f, alpha);
                else gfx.strokeRound(field, 4.0f, theme_.fieldBorder, 1.0f, alpha);
                drawText(gfx, setNumText_[item.index], field, 14, 400, theme_.text, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, 0, alpha);
                if (setFocusNum_ == item.index && enabled && ((GetTickCount64() / 530) % 2 == 0)) {
                    float textW = measureWidth(setNumText_[item.index], 14, 400);
                    float caretX = (field.left + field.right) / 2 + textW / 2 + 2.0f;
                    float cy = (field.top + field.bottom) / 2;
                    gfx.line(caretX, cy - 8.0f, caretX, cy + 8.0f, theme_.mint, 1.2f);
                }
                break;
            }
            case 6: // note
                drawText(gfx, item.text, makeRect(r.left, r.top, r.right - r.left, r.bottom - r.top), 14, 400, theme_.warn,
                    DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);
                break;
            case 7: { // language selector
                int cid = C_DlgLanguage;
                bool enabled = controlEnabled(cid);
                float alpha = enabled ? 1.0f : 0.42f;
                float h = enabled ? hover_[cid] : 0.0f;
                float p = enabled ? press_[cid] : 0.0f;
                gfx.fillRound(r, 8.0f, theme_.field, alpha);
                if (h > 0.001f) gfx.fillRound(r, 8.0f, 0xFFFFFFFF, (light_ ? 0.18f : 0.06f) * h * alpha);
                if (p > 0.001f) gfx.fillRound(r, 8.0f, 0xFF000000, 0.08f * p * alpha);
                gfx.strokeRound(r, 8.0f, theme_.fieldBorder, 1.0f, alpha);
                drawText(gfx, item.text, makeRect(r.left + 14.0f, r.top, std::max(10.0f, r.right - r.left - 48.0f), r.bottom - r.top),
                    14, 400, theme_.text, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, 0, alpha);
                float cx = r.right - 20.0f, cy = (r.top + r.bottom) / 2.0f;
                gfx.line(cx - 4.0f, cy - 2.0f, cx, cy + 2.0f, theme_.muted, 1.2f, alpha);
                gfx.line(cx, cy + 2.0f, cx + 4.0f, cy - 2.0f, theme_.muted, 1.2f, alpha);
                break;
            }
            default:
                break;
        }
    }
    gfx.rt->PopAxisAlignedClip();

    if (dlgScrollVisible_) {
        gfx.fillRound(dlgScrollTrack_, 2.5f, light_ ? 0x14000000 : 0x14FFFFFF);
        drawScrollbar(gfx, dlgScrollTrack_, dlgScrollThumb_.top, dlgScrollThumb_.bottom - dlgScrollThumb_.top, theme_.scrollThumb);
    }

    drawButtonBase(gfx, dlgCancel_, C_DlgCancel, true, 12.0f);
    drawText(gfx, i18n::tr(L"取消"), dlgCancel_, 14, 400, theme_.text, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    gfx.fillRound(dlgSave_, 12.0f, theme_.primaryBg);
    if (hover_[C_DlgSave] > 0.001f) gfx.fillRound(dlgSave_, 12.0f, 0xFFFFFFFF, 0.12f * hover_[C_DlgSave]);
    if (press_[C_DlgSave] > 0.001f) gfx.fillRound(dlgSave_, 12.0f, 0xFF000000, 0.10f * press_[C_DlgSave]);
    drawText(gfx, i18n::tr(L"保存"), dlgSave_, 14, 600, theme_.primaryText, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

} // namespace ac3
