#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d2d1_1.h>
#include <wrl/client.h>
#include <initializer_list>
#include <utility>
#include <vector>

namespace ac3 {

inline D2D1_COLOR_F color(uint32_t argb, float opacity = 1.0f) {
    float a = float((argb >> 24) & 255) / 255.0f * opacity;
    float r = float((argb >> 16) & 255) / 255.0f;
    float g = float((argb >> 8) & 255) / 255.0f;
    float b = float(argb & 255) / 255.0f;
    return D2D1::ColorF(r, g, b, a);
}

inline D2D1_RECT_F makeRect(float x, float y, float w, float h) {
    return D2D1::RectF(x, y, x + w, y + h);
}

inline bool inside(const D2D1_RECT_F& r, float x, float y) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Device-context bound drawing helpers. Gradient brushes use unit coordinates
// and are mapped with a brush transform to the destination rectangle.
struct Gfx {
    ID2D1RenderTarget* rt = nullptr;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> solid;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> trackFill, capRim, capFace, capLeft, capRight, capIndex;

    void init(ID2D1RenderTarget* target) {
        if (rt == target && solid) return;
        rt = target;
        rt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &solid);
        auto gradient = [&](D2D1_POINT_2F start, D2D1_POINT_2F end,
                            std::initializer_list<std::pair<float, uint32_t>> stops,
                            Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush>& out) {
            std::vector<D2D1_GRADIENT_STOP> list;
            list.reserve(stops.size());
            for (const auto& s : stops) {
                D2D1_GRADIENT_STOP stop{};
                stop.position = s.first;
                stop.color = color(s.second);
                list.push_back(stop);
            }
            Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> collection;
            rt->CreateGradientStopCollection(list.data(), UINT32(list.size()), &collection);
            rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(start, end), collection.Get(), &out);
        };
        gradient(D2D1::Point2F(0, 1), D2D1::Point2F(0, 0),
                 {{0.0f, 0xFF429D8B}, {0.75f, 0xFF81EDCB}, {1.0f, 0xFFE9C778}}, trackFill);
        gradient(D2D1::Point2F(0, 0), D2D1::Point2F(0, 1),
                 {{0.0f, 0xFFF4F7F8}, {0.13f, 0xFFA5B1B9}, {0.52f, 0xFF43515C}, {0.88f, 0xFF9DAAB2}, {1.0f, 0xFF34424D}}, capRim);
        gradient(D2D1::Point2F(0, 0), D2D1::Point2F(0, 1),
                 {{0.0f, 0xFFDCE4E8}, {0.18f, 0xFFB4C0C7}, {0.43f, 0xFF75838D}, {0.57f, 0xFF677680}, {0.82f, 0xFFB1BDC5}, {1.0f, 0xFFD4DDE2}}, capFace);
        gradient(D2D1::Point2F(0, 0), D2D1::Point2F(1, 0), {{0.0f, 0xFFE3EBEE}, {1.0f, 0xFF76858F}}, capLeft);
        gradient(D2D1::Point2F(0, 0), D2D1::Point2F(1, 0), {{0.0f, 0xFFB2BEC6}, {1.0f, 0xFF46545F}}, capRight);
        gradient(D2D1::Point2F(0, 0), D2D1::Point2F(1, 0),
                 {{0.0f, 0xFFB7D5CE}, {0.5f, 0xFFF2FFF9}, {1.0f, 0xFFB7D5CE}}, capIndex);
    }

    void fill(const D2D1_RECT_F& r, uint32_t argb, float opacity = 1.0f) {
        solid->SetColor(color(argb, opacity));
        rt->FillRectangle(r, solid.Get());
    }
    void fillRound(const D2D1_RECT_F& r, float rx, uint32_t argb, float opacity = 1.0f) {
        solid->SetColor(color(argb, opacity));
        rt->FillRoundedRectangle(D2D1::RoundedRect(r, rx, rx), solid.Get());
    }
    void strokeRound(const D2D1_RECT_F& r, float rx, uint32_t argb, float width = 1.0f, float opacity = 1.0f) {
        solid->SetColor(color(argb, opacity));
        rt->DrawRoundedRectangle(D2D1::RoundedRect(r, rx, rx), solid.Get(), width);
    }
    void line(float x1, float y1, float x2, float y2, uint32_t argb, float width = 1.0f, float opacity = 1.0f) {
        solid->SetColor(color(argb, opacity));
        rt->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), solid.Get(), width);
    }
    void circle(float cx, float cy, float radius, uint32_t argb, float opacity = 1.0f) {
        solid->SetColor(color(argb, opacity));
        rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius), solid.Get());
    }
};

} // namespace ac3
