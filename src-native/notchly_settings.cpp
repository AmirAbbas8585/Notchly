// ============================================================================
// Notchly v2.1 - Redesigned Apple-Grade Native Direct2D Settings Studio
// Ambient glass depth, live mini Island preview, custom sidebar vector icons,
// Auto-Hide Hover Top Edge, Weather City picker, and 6 bespoke illustrated skins.
// ============================================================================
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "wh_shim.h"
#include "notchly_ext.h"

using Microsoft::WRL::ComPtr;

namespace {

constexpr wchar_t kSettingsClass[] = L"Notchly.SettingsStudio.v2";
constexpr UINT WM_SETTINGS_SELECT_TAB = WM_APP + 0x601;
constexpr UINT WM_SETTINGS_WEATHER_RESULTS = WM_APP + 0x602;

struct HitItem {
    D2D1_RECT_F rc{};
    int kind = 0; // 1=tab, 2=toggle, 3=choice, 4=skin, 5=slider, 6=action, 7=searchBox, 8=searchBtn, 9=cityPick, 10=autoCityBtn
    std::wstring key;
    std::wstring strVal;
    int intVal = 0;
    int minVal = 0;
    int maxVal = 100;
};

struct SkinDef {
    const wchar_t* id;
    const wchar_t* nameEn;
    const wchar_t* nameFa;
    const wchar_t* subEn;
    const wchar_t* subFa;
    uint32_t c1;
    uint32_t c2;
};

constexpr SkinDef kSkins[] = {
    {L"obsidian",     L"Apple Obsidian",     L"\u0627\u0628\u0633\u06CC\u062F\u06CC\u0646 \u0627\u067E\u0644",   L"Pure matte dark pill",     L"\u0645\u0634\u06A9\u06CC \u0645\u0627\u062A \u0648 \u062A\u0645\u06CC\u0632 \u0627\u067E\u0644", 0x161922, 0x090A0F},
    {L"glass",        L"Liquid Glass",       L"\u0634\u06CC\u0634\u0647 \u0645\u0627\u06CC\u0639 (Tahoe)",      L"Frosted Acrylic bevel",    L"\u0634\u06CC\u0634\u0647 \u0645\u0627\u062A \u0628\u0627 \u0644\u0628\u0647 \u0646\u0648\u0631\u0627\u0646\u06CC", 0x3A4A66, 0x141B2B},
    {L"intelligence", L"Apple Intelligence", L"\u0647\u0648\u0634 \u0627\u067E\u0644 (Siri Glow)",              L"360\x00B0 rotating border", L"\u062D\u0627\u0634\u06CC\u0647 \u0631\u0646\u06AF\u06CC\u0646\u200C\u06A9\u0645\u0627\u0646\u06CC \u0686\u0631\u062E\u0627\u0646", 0x3B234A, 0x12263A},
    {L"ambient",      L"Album Ambient",      L"\u0647\u0645\u0631\u0646\u06AF \u06A9\u0627\u0648\u0631 \u0622\u0647\u0646\u06AF", L"Dynamic album-art aura", L"\u062A\u0627\u0628\u0634 \u0632\u0646\u062F\u0647 \u0645\u062A\u0646\u0627\u0633\u0628 \u0628\u0627 \u0622\u0647\u0646\u06AF", 0x1A3448, 0x101420},
};

std::atomic<bool> g_settingsOpen{false};
std::mutex g_settingsMtx;
HWND g_settingsHwnd = nullptr;
std::thread g_settingsThread;

int g_activeTab = 0;
float g_scrollY = 0.0f;
float g_maxScrollY = 0.0f;
POINT g_mousePt{-1, -1};
int g_draggingSliderIdx = -1;
std::vector<HitItem> g_hits;

// Live Weather City Search state
std::wstring g_cityQuery;
bool g_citySearchFocused = false;
bool g_citySearching = false;
std::mutex g_cityResMtx;
std::vector<WeatherCityResult> g_cityResults;
std::wstring g_cityStatusMsg;

ComPtr<ID2D1Factory> g_sD2d;
ComPtr<IDWriteFactory> g_sDwrite;
ComPtr<ID2D1HwndRenderTarget> g_sRt;
ComPtr<IDWriteTextFormat> g_fTitle;
ComPtr<IDWriteTextFormat> g_fBrand;
ComPtr<IDWriteTextFormat> g_fBody;
ComPtr<IDWriteTextFormat> g_fSmall;
ComPtr<IDWriteTextFormat> g_fCenter;
ComPtr<IDWriteTextFormat> g_fCenterSmall;

D2D1_COLOR_F RgbF(uint32_t rgb, float a = 1.0f) {
    return D2D1::ColorF(((rgb >> 16) & 0xFF) / 255.0f,
                        ((rgb >> 8) & 0xFF) / 255.0f,
                        (rgb & 0xFF) / 255.0f, a);
}

bool IsPersianUi() {
    return NotchlyStore::GetString(L"Modules.Language", L"en") == L"fa";
}

bool IsFingilishUi() {
    return NotchlyStore::GetString(L"Modules.Language", L"en") == L"fingilish";
}

const wchar_t* Tr(const wchar_t* en, const wchar_t* fa, const wchar_t* fing = nullptr) {
    if (IsPersianUi()) return fa;
    if (IsFingilishUi() && fing) return fing;
    return en;
}

void EnsureSettingsResources(HWND hwnd) {
    if (g_sRt) return;
    RECT rc{};
    GetClientRect(hwnd, &rc);
    D2D1_SIZE_U sz = D2D1::SizeU(std::max<UINT>(1, rc.right - rc.left), std::max<UINT>(1, rc.bottom - rc.top));
    g_sD2d->CreateHwndRenderTarget(
        D2D1::RenderTargetProperties(),
        D2D1::HwndRenderTargetProperties(hwnd, sz, D2D1_PRESENT_OPTIONS_NONE),
        &g_sRt);
    if (g_sRt) g_sRt->SetDpi(96.0f, 96.0f);
}

void DrawSidebarIcon(int tabIdx, float cx, float cy, ID2D1SolidColorBrush* br) {
    if (!g_sRt || !br) return;
    if (tabIdx == 0) {
        // Capsule / Island shape icon
        g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - 7.5f, cy - 4.0f, cx + 7.5f, cy + 4.0f), 4.0f, 4.0f), br, 1.5f);
        g_sRt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + 3.5f, cy), 1.5f, 1.5f), br);
    } else if (tabIdx == 1) {
        // Sparkle / Skins icon
        g_sRt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 6.2f, 6.2f), br, 1.4f);
        g_sRt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - 2.0f, cy - 1.5f), 1.6f, 1.6f), br);
        g_sRt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + 2.3f, cy + 1.2f), 1.4f, 1.4f), br);
    } else if (tabIdx == 2) {
        // 2x2 Modules grid icon
        for (int r = 0; r < 2; ++r)
            for (int c = 0; c < 2; ++c)
                g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(
                    D2D1::RectF(cx - 6.0f + c * 7.0f, cy - 6.0f + r * 7.0f, cx - 1.0f + c * 7.0f, cy - 1.0f + r * 7.0f), 1.5f, 1.5f), br, 1.35f);
    } else if (tabIdx == 3) {
        // Globe / Calendar icon
        g_sRt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 6.5f, 6.5f), br, 1.4f);
        g_sRt->DrawLine(D2D1::Point2F(cx - 6.2f, cy), D2D1::Point2F(cx + 6.2f, cy), br, 1.1f);
        g_sRt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 3.0f, 6.5f), br, 1.1f);
    } else {
        // Gear / System icon
        g_sRt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 3.5f, 3.5f), br, 1.6f);
        for (int k = 0; k < 6; ++k) {
            float a = k * 1.0472f;
            g_sRt->DrawLine(D2D1::Point2F(cx + 4.3f * std::cos(a), cy + 4.3f * std::sin(a)),
                            D2D1::Point2F(cx + 6.4f * std::cos(a), cy + 6.4f * std::sin(a)), br, 1.6f);
        }
    }
}

void DrawSkinPreviewArt(const std::wstring& id, D2D1_RECT_F sr, float cornerR) {
    if (id == L"intelligence" || id == L"prism") {
        D2D1_GRADIENT_STOP st[4] = {
            {0.0f, RgbF(0x38C7FF, 0.94f)}, {0.33f, RgbF(0x8F6BFF, 0.94f)},
            {0.66f, RgbF(0xF55CB2, 0.94f)}, {1.0f, RgbF(0xFAA347, 0.94f)}
        };
        ComPtr<ID2D1GradientStopCollection> sc;
        ComPtr<ID2D1LinearGradientBrush> lb;
        g_sRt->CreateGradientStopCollection(st, 4, &sc);
        g_sRt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(sr.left, sr.top), D2D1::Point2F(sr.right, sr.bottom)), sc.Get(), &lb);
        g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(sr.left + 1.5f, sr.top + 1.5f, sr.right - 1.5f, sr.bottom - 1.5f), cornerR, cornerR), lb.Get(), 2.2f);
    } else if (id == L"glass") {
        D2D1_GRADIENT_STOP st[2] = {{0.0f, D2D1::ColorF(1, 1, 1, 0.36f)}, {1.0f, D2D1::ColorF(0.65f, 0.80f, 1.0f, 0.12f)}};
        ComPtr<ID2D1GradientStopCollection> sc;
        ComPtr<ID2D1LinearGradientBrush> lb;
        g_sRt->CreateGradientStopCollection(st, 2, &sc);
        g_sRt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(sr.left, sr.top), D2D1::Point2F(sr.left, sr.bottom)), sc.Get(), &lb);
        g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(sr.left + 1.2f, sr.top + 1.2f, sr.right - 1.2f, sr.bottom - 1.2f), cornerR, cornerR), lb.Get(), 1.5f);
    } else if (id == L"ambient") {
        D2D1_GRADIENT_STOP st[2] = {{0.0f, RgbF(0x4CC9F0, 0.34f)}, {1.0f, RgbF(0x4CC9F0, 0.0f)}};
        ComPtr<ID2D1GradientStopCollection> sc;
        ComPtr<ID2D1RadialGradientBrush> rb;
        g_sRt->CreateGradientStopCollection(st, 2, &sc);
        g_sRt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(D2D1::Point2F((sr.left + sr.right) * 0.5f, sr.top + 12.0f), D2D1::Point2F(0, 0), (sr.right - sr.left) * 0.6f, (sr.bottom - sr.top) * 0.9f), sc.Get(), &rb);
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(sr, cornerR, cornerR), rb.Get());
    }
}

void TriggerWeatherCitySearch(HWND hwnd) {
    std::wstring q = g_cityQuery;
    while (!q.empty() && iswspace(q.front())) q.erase(q.begin());
    while (!q.empty() && iswspace(q.back())) q.pop_back();
    if (q.size() < 2) {
        std::lock_guard<std::mutex> lock(g_cityResMtx);
        g_cityResults.clear();
        g_cityStatusMsg = IsPersianUi() ? L"\u062D\u062F\u0627\u0642\u0644 \u06F2 \u062D\u0631\u0641 \u062A\u0627\u06CC\u067E \u06A9\u0646\u06CC\u062F" : L"Type at least 2 characters";
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    g_citySearching = true;
    {
        std::lock_guard<std::mutex> lock(g_cityResMtx);
        g_cityStatusMsg = IsPersianUi() ? L"\u062F\u0631 \u062D\u0627\u0644 \u062C\u0633\u062A\u062C\u0648..." : L"Searching Open-Meteo...";
    }
    InvalidateRect(hwnd, nullptr, FALSE);
    std::thread([hwnd, q]() {
        auto res = NotchlyWeather_SearchCities(q);
        {
            std::lock_guard<std::mutex> lock(g_cityResMtx);
            g_cityResults = std::move(res);
            g_citySearching = false;
            if (g_cityResults.empty()) {
                g_cityStatusMsg = IsPersianUi() ? L"\u0634\u0647\u0631\u06CC \u067E\u06CC\u062F\u0627 \u0646\u0634\u062F" : L"No matching cities found";
            } else {
                g_cityStatusMsg.clear();
            }
        }
        if (IsWindow(hwnd)) PostMessageW(hwnd, WM_SETTINGS_WEATHER_RESULTS, 0, 0);
    }).detach();
}

void DrawSettingsUi(HWND hwnd) {
    EnsureSettingsResources(hwnd);
    if (!g_sRt) return;

    RECT rc{};
    GetClientRect(hwnd, &rc);
    const float W = (float)(rc.right - rc.left);
    const float H = (float)(rc.bottom - rc.top);
    if (W < 100 || H < 100) return;

    g_hits.clear();
    g_sRt->BeginDraw();

    // 1. Rich obsidian studio backdrop + subtle cosmic ambient top glows
    {
        D2D1_GRADIENT_STOP stops[2] = {
            {0.0f, D2D1::ColorF(0.048f, 0.055f, 0.088f, 1.0f)},
            {1.0f, D2D1::ColorF(0.025f, 0.029f, 0.048f, 1.0f)}
        };
        ComPtr<ID2D1GradientStopCollection> sc;
        ComPtr<ID2D1LinearGradientBrush> bg;
        g_sRt->CreateGradientStopCollection(stops, 2, &sc);
        g_sRt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, 0), D2D1::Point2F(W, H)), sc.Get(), &bg);
        g_sRt->FillRectangle(D2D1::RectF(0, 0, W, H), bg.Get());

        // Soft ambient top-left violet glow & top-right cyan glow
        auto drawGlow = [&](float gx, float gy, float r, uint32_t col, float a) {
            D2D1_GRADIENT_STOP gs[2] = {{0.0f, RgbF(col, a)}, {1.0f, RgbF(col, 0.0f)}};
            ComPtr<ID2D1GradientStopCollection> gsc;
            ComPtr<ID2D1RadialGradientBrush> rb;
            g_sRt->CreateGradientStopCollection(gs, 2, &gsc);
            g_sRt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(D2D1::Point2F(gx, gy), D2D1::Point2F(0, 0), r, r), gsc.Get(), &rb);
            g_sRt->FillRectangle(D2D1::RectF(0, 0, W, H), rb.Get());
        };
        drawGlow(110.0f, 40.0f, 320.0f, 0x7C3AED, 0.14f);
        drawGlow(W - 120.0f, 50.0f, 340.0f, 0x06B6D4, 0.11f);
    }

    ComPtr<ID2D1SolidColorBrush> bSidebar, bCard, bCardHover, bBorder, bAccent, bAccentSoft, bText, bMuted, bGreen, bTrack, bPillDark;
    g_sRt->CreateSolidColorBrush(D2D1::ColorF(0.065f, 0.075f, 0.120f, 0.88f), &bSidebar);
    g_sRt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 0.048f), &bCard);
    g_sRt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 0.095f), &bCardHover);
    g_sRt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 0.105f), &bBorder);
    g_sRt->CreateSolidColorBrush(RgbF(0x4CC9F0, 1.0f), &bAccent);
    g_sRt->CreateSolidColorBrush(RgbF(0x4CC9F0, 0.20f), &bAccentSoft);
    g_sRt->CreateSolidColorBrush(D2D1::ColorF(0.97f, 0.98f, 1.0f, 0.98f), &bText);
    g_sRt->CreateSolidColorBrush(D2D1::ColorF(0.64f, 0.70f, 0.80f, 0.90f), &bMuted);
    g_sRt->CreateSolidColorBrush(RgbF(0x30D158, 1.0f), &bGreen);
    g_sRt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 0.13f), &bTrack);
    g_sRt->CreateSolidColorBrush(D2D1::ColorF(0.04f, 0.05f, 0.08f, 0.94f), &bPillDark);

    auto ptIn = [&](const D2D1_RECT_F& r) {
        return g_mousePt.x >= r.left && g_mousePt.x <= r.right &&
               g_mousePt.y >= r.top && g_mousePt.y <= r.bottom;
    };

    // === Left Sidebar (222px) ===
    const float sideW = 222.0f;
    g_sRt->FillRectangle(D2D1::RectF(0, 0, sideW, H), bSidebar.Get());
    g_sRt->DrawLine(D2D1::Point2F(sideW, 0), D2D1::Point2F(sideW, H), bBorder.Get(), 1.0f);

    // Brand Emblem + Title
    {
        D2D1_ROUNDED_RECT logoBox = D2D1::RoundedRect(D2D1::RectF(18, 20, 52, 54), 10, 10);
        D2D1_GRADIENT_STOP ls[2] = {{0.0f, RgbF(0x4CC9F0, 0.95f)}, {1.0f, RgbF(0x8B5CF6, 0.95f)}};
        ComPtr<ID2D1GradientStopCollection> lsc;
        ComPtr<ID2D1LinearGradientBrush> lgb;
        g_sRt->CreateGradientStopCollection(ls, 2, &lsc);
        g_sRt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(18, 20), D2D1::Point2F(52, 54)), lsc.Get(), &lgb);
        g_sRt->FillRoundedRectangle(logoBox, lgb.Get());
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(25, 33, 45, 41), 4, 4), bPillDark.Get());

        std::wstring brand = L"Notchly";
        std::wstring ver = L"Studio v2.3  •  Direct2D";
        g_sRt->DrawTextW(brand.c_str(), (UINT32)brand.size(), g_fBrand.Get(),
                         D2D1::RectF(62, 18, sideW - 12, 42), bText.Get());
        g_sRt->DrawTextW(ver.c_str(), (UINT32)ver.size(), g_fSmall.Get(),
                         D2D1::RectF(62, 41, sideW - 12, 58), bMuted.Get());
    }

    const wchar_t* tabLabels[5] = {
        Tr(L"Shape & Auto-Hide",  L"\u0634\u06A9\u0644 \u0648 \u0627\u062A\u0648\u0647\u0627\u06CC\u062F",         L"Shape & Auto-Hide"),
        Tr(L"Themes & Skins",     L"\u062A\u0645 \u0648 \u0627\u0633\u06A9\u06CC\u0646\u200C\u0647\u0627",         L"Themes & Skins"),
        Tr(L"Modules & Weather",  L"\u0645\u0627\u0698\u0648\u0644\u200C\u0647\u0627 \u0648 \u0622\u0628\u200C\u0648\u0647\u0648\u0627", L"Modules & Weather"),
        Tr(L"Language & Shamsi",  L"\u0632\u0628\u0627\u0646 \u0648 \u062A\u0642\u0648\u06CC\u0645 \u0634\u0645\u0633\u06CC", L"Zaban & Shamsi"),
        Tr(L"System & Updates",   L"\u0633\u06CC\u0633\u062A\u0645 \u0648 \u0622\u067E\u062F\u06CC\u062A",         L"System & Update"),
    };

    for (int i = 0; i < 5; ++i) {
        D2D1_RECT_F tr = D2D1::RectF(14, 78.0f + i * 46.0f, sideW - 14, 116.0f + i * 46.0f);
        bool active = (g_activeTab == i);
        bool hov = ptIn(tr);
        if (active) {
            g_sRt->FillRoundedRectangle(D2D1::RoundedRect(tr, 11, 11), bAccentSoft.Get());
            g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(tr, 11, 11), bAccent.Get(), 1.0f);
            g_sRt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(tr.left + 4, tr.top + 9, tr.left + 7.5f, tr.bottom - 9), 2, 2), bAccent.Get());
        } else if (hov) {
            g_sRt->FillRoundedRectangle(D2D1::RoundedRect(tr, 11, 11), bCard.Get());
        }
        DrawSidebarIcon(i, tr.left + 23.0f, (tr.top + tr.bottom) * 0.5f, active ? bAccent.Get() : bMuted.Get());
        g_sRt->DrawTextW(tabLabels[i], (UINT32)wcslen(tabLabels[i]), g_fBody.Get(),
                         D2D1::RectF(tr.left + 40, tr.top + 9, tr.right - 8, tr.bottom - 6),
                         active ? bText.Get() : bMuted.Get());
        g_hits.push_back({tr, 1, L"", L"", i, 0, 0});
    }

    // Mini Live Capsule Preview Card in Sidebar Bottom!
    {
        D2D1_RECT_F prevCard = D2D1::RectF(14, H - 134, sideW - 14, H - 58);
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(prevCard, 12, 12), bCard.Get());
        g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(prevCard, 12, 12), bBorder.Get(), 0.9f);
        const wchar_t* pvLbl = Tr(L"LIVE PREVIEW", L"\u067E\u06CC\u0634\u200C\u0646\u0645\u0627\u06CC\u0634 \u0632\u0646\u062F\u0647");
        g_sRt->DrawTextW(pvLbl, (UINT32)wcslen(pvLbl), g_fCenterSmall.Get(),
                         D2D1::RectF(prevCard.left, prevCard.top + 6, prevCard.right, prevCard.top + 22), bMuted.Get());

        std::wstring shape = NotchlyStore::GetString(L"Appearance.ShapeStyle", L"default");
        std::wstring skin = NotchlyStore::GetString(L"Notchly.Skin", L"none");
        float capR = (shape == L"windows11") ? 7.0f : ((shape == L"notch") ? 12.0f : 16.0f);
        D2D1_RECT_F cap = D2D1::RectF(prevCard.left + 22, prevCard.top + 28, prevCard.right - 22, prevCard.bottom - 14);
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(cap, capR, capR), bPillDark.Get());
        if (skin != L"none") {
            DrawSkinPreviewArt(skin, cap, capR);
        } else {
            g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(cap, capR, capR), bBorder.Get(), 1.2f);
        }
        // Mini dot + bar inside preview capsule
        g_sRt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cap.left + 16, (cap.top + cap.bottom) * 0.5f), 6.0f, 6.0f), bAccent.Get());
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cap.left + 28, (cap.top + cap.bottom) * 0.5f - 2.5f, cap.right - 22, (cap.top + cap.bottom) * 0.5f + 2.5f), 2.5f, 2.5f), bTrack.Get());
        g_sRt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cap.right - 12, (cap.top + cap.bottom) * 0.5f), 3.0f, 3.0f), bGreen.Get());
    }

    // Live-apply indicator badge
    {
        D2D1_RECT_F badge = D2D1::RectF(14, H - 48, sideW - 14, H - 14);
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(badge, 10, 10), bCard.Get());
        g_sRt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(badge.left + 16, (badge.top + badge.bottom) * 0.5f), 4.0f, 4.0f), bGreen.Get());
        const wchar_t* liveTxt = Tr(L"Changes apply live", L"\u062A\u063A\u06CC\u06CC\u0631\u0627\u062A \u0622\u0646\u06CC \u0627\u0639\u0645\u0627\u0644 \u0645\u06CC\u200C\u0634\u0648\u0646\u062F", L"Live apply faale");
        g_sRt->DrawTextW(liveTxt, (UINT32)wcslen(liveTxt), g_fSmall.Get(),
                         D2D1::RectF(badge.left + 28, badge.top + 8, badge.right - 8, badge.bottom - 6), bMuted.Get());
    }

    // === Right Scrollable Content Pane ===
    const float cLeft = sideW + 28.0f;
    const float cRight = W - 28.0f;
    const float cW = cRight - cLeft;

    g_sRt->PushAxisAlignedClip(D2D1::RectF(sideW + 1, 0, W, H), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    float y = 24.0f - g_scrollY;

    auto drawHeader = [&](const wchar_t* title, const wchar_t* sub) {
        g_sRt->DrawTextW(title, (UINT32)wcslen(title), g_fTitle.Get(),
                         D2D1::RectF(cLeft, y, cRight, y + 32), bText.Get());
        y += 31.0f;
        g_sRt->DrawTextW(sub, (UINT32)wcslen(sub), g_fSmall.Get(),
                         D2D1::RectF(cLeft, y, cRight, y + 20), bMuted.Get());
        y += 28.0f;
    };

    auto drawToggle = [&](const wchar_t* label, const wchar_t* desc, const wchar_t* key, bool isStartup = false) {
        const float h = 58.0f;
        D2D1_RECT_F card = D2D1::RectF(cLeft, y, cRight, y + h);
        bool hov = ptIn(card);
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(card, 13, 13), hov ? bCardHover.Get() : bCard.Get());
        g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(card, 13, 13), bBorder.Get(), 0.9f);
        g_sRt->DrawTextW(label, (UINT32)wcslen(label), g_fBody.Get(),
                         D2D1::RectF(cLeft + 16, y + 10, cRight - 84, y + 31), bText.Get());
        g_sRt->DrawTextW(desc, (UINT32)wcslen(desc), g_fSmall.Get(),
                         D2D1::RectF(cLeft + 16, y + 31, cRight - 84, y + 51), bMuted.Get());

        bool on = isStartup ? NotchlyApp_GetLaunchAtStartup() : (NotchlyStore::GetInt(key, 0) != 0);
        D2D1_RECT_F sw = D2D1::RectF(cRight - 60, y + 17, cRight - 16, y + 41);
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(sw, 12, 12), on ? bGreen.Get() : bTrack.Get());
        float knobX = on ? (sw.right - 12.0f) : (sw.left + 12.0f);
        g_sRt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(knobX, (sw.top + sw.bottom) * 0.5f), 9.0f, 9.0f), bText.Get());

        g_hits.push_back({card, 2, key, isStartup ? L"__startup__" : L"", on ? 0 : 1, 0, 0});
        y += h + 10.0f;
    };

    auto drawChoices = [&](const wchar_t* label, const wchar_t* key,
                           const std::vector<std::pair<std::wstring, std::wstring>>& opts,
                           int perRow = 0) {
        int n = (int)opts.size();
        int cols = (perRow > 0 && perRow < n) ? perRow : n;
        int rows = (n + cols - 1) / cols;
        const float btnH = 31.0f;
        const float gap = 8.0f;
        const float h = 42.0f + rows * btnH + (rows - 1) * gap + 8.0f;
        D2D1_RECT_F card = D2D1::RectF(cLeft, y, cRight, y + h);
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(card, 13, 13), bCard.Get());
        g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(card, 13, 13), bBorder.Get(), 0.9f);
        g_sRt->DrawTextW(label, (UINT32)wcslen(label), g_fBody.Get(),
                         D2D1::RectF(cLeft + 16, y + 10, cRight - 16, y + 32), bText.Get());

        std::wstring cur = NotchlyStore::GetString(key, opts[0].first.c_str());
        float btnW = (cW - 32.0f - gap * (cols - 1)) / (float)cols;
        for (int i = 0; i < n; ++i) {
            int r = i / cols, c = i % cols;
            float bx = cLeft + 16.0f + c * (btnW + gap);
            float by = y + 38.0f + r * (btnH + gap);
            D2D1_RECT_F br = D2D1::RectF(bx, by, bx + btnW, by + btnH);
            bool sel = (_wcsicmp(cur.c_str(), opts[i].first.c_str()) == 0);
            bool hov = ptIn(br);
            g_sRt->FillRoundedRectangle(D2D1::RoundedRect(br, 8, 8),
                                        sel ? bAccentSoft.Get() : (hov ? bCardHover.Get() : bTrack.Get()));
            if (sel) g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(br, 8, 8), bAccent.Get(), 1.15f);
            g_sRt->DrawTextW(opts[i].second.c_str(), (UINT32)opts[i].second.size(), g_fCenter.Get(),
                             br, sel ? bText.Get() : bMuted.Get());
            g_hits.push_back({br, 3, key, opts[i].first, 0, 0, 0});
        }
        y += h + 10.0f;
    };

    auto drawSlider = [&](const wchar_t* label, const wchar_t* key, int minV, int maxV, const wchar_t* suffix) {
        const float h = 68.0f;
        D2D1_RECT_F card = D2D1::RectF(cLeft, y, cRight, y + h);
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(card, 13, 13), bCard.Get());
        g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(card, 13, 13), bBorder.Get(), 0.9f);
        int val = std::clamp(NotchlyStore::GetInt(key, minV), minV, maxV);
        std::wstring valStr = std::to_wstring(val) + suffix;
        g_sRt->DrawTextW(label, (UINT32)wcslen(label), g_fBody.Get(),
                         D2D1::RectF(cLeft + 16, y + 10, cRight - 90, y + 30), bText.Get());
        g_sRt->DrawTextW(valStr.c_str(), (UINT32)valStr.size(), g_fBody.Get(),
                         D2D1::RectF(cRight - 76, y + 10, cRight - 16, y + 30), bAccent.Get());

        D2D1_RECT_F track = D2D1::RectF(cLeft + 16, y + 42, cRight - 16, y + 49);
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(track, 3.5f, 3.5f), bTrack.Get());
        float frac = (float)(val - minV) / (float)std::max(1, maxV - minV);
        float fillX = track.left + (track.right - track.left) * frac;
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(track.left, track.top, fillX, track.bottom), 3.5f, 3.5f), bAccent.Get());
        g_sRt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(fillX, (track.top + track.bottom) * 0.5f), 8.0f, 8.0f), bText.Get());

        D2D1_RECT_F hitRc = D2D1::RectF(track.left - 6, track.top - 10, track.right + 6, track.bottom + 10);
        g_hits.push_back({hitRc, 5, key, L"", val, minV, maxV});
        y += h + 10.0f;
    };

    auto drawActionBtn = [&](const wchar_t* label, const wchar_t* actionId, bool accentStyle = false) {
        const float h = 44.0f;
        D2D1_RECT_F btn = D2D1::RectF(cLeft, y, cRight, y + h);
        bool hov = ptIn(btn);
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(btn, 11, 11),
                                    accentStyle ? (hov ? bAccent.Get() : bAccentSoft.Get()) : (hov ? bCardHover.Get() : bCard.Get()));
        g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(btn, 11, 11), accentStyle ? bAccent.Get() : bBorder.Get(), 1.0f);
        g_sRt->DrawTextW(label, (UINT32)wcslen(label), g_fCenter.Get(), btn, bText.Get());
        g_hits.push_back({btn, 6, actionId, L"", 0, 0, 0});
        y += h + 10.0f;
    };

    // === TAB 0: Shape & Auto-Hide ===
    if (g_activeTab == 0) {
        drawHeader(Tr(L"Shape, Motion & Auto-Hide", L"\u0634\u06A9\u0644\u060C \u062D\u0631\u06A9\u062A \u0648 \u0627\u062A\u0648\u0647\u0627\u06CC\u062F"),
                   Tr(L"Configure Island silhouette, real DWM Acrylic glass, and top-edge Auto-Hide peek.",
                      L"\u062A\u0646\u0638\u06CC\u0645 \u0641\u0631\u0645 \u0627\u06CC\u0644\u0646\u062F\u060C \u0634\u06CC\u0634\u0647 Acrylic \u0648 \u0645\u062E\u0641\u06CC\u200C\u0634\u062F\u0646 \u062E\u0648\u062F\u06A9\u0627\u0631 \u0628\u0627 \u0647\u0627\u0648\u0631 \u0644\u0628\u0647 \u0628\u0627\u0644\u0627."));
        drawChoices(Tr(L"Auto-Hide Mode (Move Mouse to Top Edge to Reveal)", L"\u062D\u0627\u0644\u062A \u0627\u062A\u0648\u0647\u0627\u06CC\u062F (\u0645\u0648\u0633 \u0631\u0627 \u0628\u0628\u0631\u06CC\u062F \u0628\u0627\u0644\u0627 \u0645\u06CC\u200C\u0622\u06CC\u062F \u067E\u0627\u06CC\u06CC\u0646)"),
                    L"Behavior.AutoHideIdleSeconds", {
            {L"0",  Tr(L"Always On", L"\u0647\u0645\u06CC\u0634\u0647 \u0631\u0648\u0634\u0646")},
            {L"-1", Tr(L"Hover Top Edge", L"\u0647\u0627\u0648\u0631 \u0644\u0628\u0647 \u0628\u0627\u0644\u0627")},
            {L"3",  L"3s Idle"},
            {L"5",  L"5s Idle"},
            {L"10", L"10s Idle"}
        });
        drawToggle(Tr(L"Reveal When Cursor Hits Top Edge", L"\u0646\u0645\u0627\u06CC\u0634 \u0628\u0627 \u0628\u0631\u062F\u0646 \u0645\u0648\u0633 \u0628\u0647 \u0628\u0627\u0644\u0627\u06CC \u0635\u0641\u062D\u0647"),
                   Tr(L"Slide the hidden island smoothly down when resting at the top edge", L"\u0647\u0631 \u0648\u0642\u062A \u0645\u0648\u0633 \u0631\u0648\u06CC \u0644\u0628\u0647 \u0628\u0627\u0644\u0627\u06CC \u0635\u0641\u062D\u0647 \u0645\u06A9\u062B \u06A9\u0646\u062F \u0627\u06CC\u0644\u0646\u062F \u0646\u0631\u0645 \u067E\u0627\u06CC\u06CC\u0646 \u0645\u06CC\u200C\u0622\u06CC\u062F"),
                   L"Behavior.UnhideOnHover");
        drawChoices(Tr(L"Top-Edge Hover Delay (Prevents Accidental Popups)", L"\u062A\u0627\u062E\u06CC\u0631 \u0642\u0628\u0644 \u0627\u0632 \u0628\u0627\u0632 \u0634\u062F\u0646 (\u062C\u0644\u0648\u06AF\u06CC\u0631\u06CC \u0627\u0632 \u0628\u0627\u0632 \u0634\u062F\u0646 \u062A\u0635\u0627\u062F\u0641\u06CC)"),
                    L"Behavior.UnhideHoverDelayMs", {
            {L"250", L"250 ms"},
            {L"500", L"500 ms"},
            {L"750", L"750 ms"},
            {L"1000", L"1.0 s"}
        });
        drawChoices(Tr(L"Island Shape Style", L"\u0641\u0631\u0645 \u0627\u06CC\u0644\u0646\u062F"), L"Appearance.ShapeStyle", {
            {L"default",   L"iPhone Pill"},
            {L"notch",     L"MacBook Notch"},
            {L"windows11", L"Windows 11"}
        });
        drawChoices(Tr(L"Backdrop Material (Real Windows DWM Blur)", L"\u062C\u0646\u0633 \u0634\u06CC\u0634\u0647 \u0648 \u0628\u0644\u0648\u0631 \u0648\u0627\u0642\u0639\u06CC"), L"Themes.BackdropMaterial", {
            {L"acrylic", L"Acrylic Glass"},
            {L"blur",    L"DWM Blur"},
            {L"none",    L"Solid Obsidian"}
        });
        drawChoices(Tr(L"Spring Physics", L"\u0641\u06CC\u0632\u06CC\u06A9 \u0641\u0646\u0631\u06CC"), L"Animations.AnimationStyle", {
            {L"default", L"Apple Spring"},
            {L"bouncy",  L"Bouncy"},
            {L"snappy",  L"Snappy"},
            {L"smooth",  L"Smooth"}
        });
        drawSlider(Tr(L"Pill Opacity", L"\u0634\u0641\u0627\u0641\u06CC\u062A \u0627\u06CC\u0644\u0646\u062F"), L"Themes.PillOpacity", 35, 100, L"%");
        drawToggle(Tr(L"Expand on Hover", L"\u0628\u0627\u0632 \u0634\u062F\u0646 \u0628\u0627 \u062D\u0631\u06A9\u062A \u0645\u0648\u0633"),
                   Tr(L"Automatically expand dashboard when hovering the pill", L"\u0628\u0627 \u0628\u0631\u062F\u0646 \u0645\u0648\u0633 \u0631\u0648\u06CC \u0627\u06CC\u0644\u0646\u062F \u0628\u0647\u200C\u0635\u0648\u0631\u062A \u062E\u0648\u062F\u06A9\u0627\u0631 \u0628\u0627\u0632 \u0634\u0648\u062F"),
                   L"Behavior.ExpandOnHover");
        drawToggle(Tr(L"Auto-Hide While Watching Videos & Anime", L"\u0645\u062E\u0641\u06CC \u062E\u0648\u062F\u06A9\u0627\u0631 \u0647\u0646\u06AF\u0627\u0645 \u062F\u06CC\u062F\u0646 \u0648\u06CC\u062F\u06CC\u0648 \u0648 \u0627\u0646\u06CC\u0645\u0647"),
                   Tr(L"Hide the island automatically on YouTube, anime sites, VLC, PotPlayer, MPV, etc. (hover top to peek)", L"\u062F\u0631 \u06CC\u0648\u062A\u06CC\u0648\u0628\u060C \u0633\u0627\u06CC\u062A\u200C\u0647\u0627\u06CC \u0627\u0646\u06CC\u0645\u0647 \u0648 \u067E\u0644\u06CC\u0631\u0647\u0627 (VLC/PotPlayer/MPV) \u0628\u0647\u200C\u0635\u0648\u0631\u062A \u062E\u0648\u062F\u06A9\u0627\u0631 \u0645\u062E\u0641\u06CC \u0645\u06CC\u200C\u0634\u0648\u062F"),
                   L"Notchly.AutoHideOnVideo");
        drawToggle(Tr(L"Auto-Hide in Fullscreen Games & Video", L"\u0645\u062E\u0641\u06CC \u062F\u0631 \u0628\u0627\u0632\u06CC \u0648 \u0648\u06CC\u062F\u06CC\u0648\u06CC \u062A\u0645\u0627\u0645\u200C\u0635\u0641\u062D\u0647"),
                   Tr(L"Automatically hide the island while gaming or watching fullscreen video", L"\u062F\u0631 \u062D\u0627\u0644\u062A \u062A\u0645\u0627\u0645\u200C\u0635\u0641\u062D\u0647 \u0645\u062E\u0641\u06CC \u0645\u06CC\u200C\u0634\u0648\u062F"),
                   L"Behavior.AutoHideFullscreen");
        drawToggle(Tr(L"Ultra-Thin Strip Mode", L"\u062D\u0627\u0644\u062A \u0646\u0648\u0627\u0631 \u0628\u0627\u0631\u06CC\u06A9"),
                   Tr(L"Rest as a minimal edge bar until hovered", L"\u062F\u0631 \u062D\u0627\u0644\u062A \u0639\u0627\u062F\u06CC \u06CC\u06A9 \u0646\u0648\u0627\u0631 \u0628\u0627\u0631\u06CC\u06A9 \u0628\u0627\u0644\u0627\u06CC \u0635\u0641\u062D\u0647 \u0628\u0627\u0634\u062F"),
                   L"Appearance.StripMode");
    }
    // === TAB 1: Themes & 4 Clean Apple Hardware Finishes ===
    else if (g_activeTab == 1) {
        drawHeader(Tr(L"Island Finishes & Palettes", L"\u0638\u0627\u0647\u0631 \u0648 \u0641\u06CC\u0646\u06CC\u0634\u200C\u0647\u0627\u06CC \u0627\u06CC\u0644\u0646\u062F"),
                   Tr(L"4 clean, refined Apple-grade finishes — zero clutter, pure hardware polish.",
                      L"\u06F4 \u0641\u06CC\u0646\u06CC\u0634 \u062A\u0645\u06CC\u0632 \u0648 \u0644\u0648\u06A9\u0633 \u0634\u0628\u06CC\u0647 \u0627\u067E\u0644 \u0628\u062F\u0648\u0646 \u0634\u0644\u0648\u063A\u200C\u06A9\u0627\u0631\u06CC."));

        std::wstring curSkin = NotchlyStore::GetString(L"Notchly.Skin", L"obsidian");
        if (curSkin == L"none") curSkin = L"obsidian";
        if (curSkin == L"prism") curSkin = L"intelligence";
        const int cols = 2;
        const float gap = 12.0f;
        const float cardW = (cW - gap * (cols - 1)) / cols;
        const float cardH = 84.0f;
        for (int i = 0; i < (int)ARRAYSIZE(kSkins); ++i) {
            int r = i / cols, c = i % cols;
            float sx = cLeft + c * (cardW + gap);
            float sy = y + r * (cardH + gap);
            D2D1_RECT_F sr = D2D1::RectF(sx, sy, sx + cardW, sy + cardH);
            bool sel = (curSkin == kSkins[i].id);

            D2D1_GRADIENT_STOP st[2] = {
                {0.0f, RgbF(kSkins[i].c1, sel ? 0.52f : 0.34f)},
                {1.0f, RgbF(kSkins[i].c2, sel ? 0.48f : 0.28f)}
            };
            ComPtr<ID2D1GradientStopCollection> sc;
            ComPtr<ID2D1LinearGradientBrush> gb;
            g_sRt->CreateGradientStopCollection(st, 2, &sc);
            g_sRt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(sx, sy), D2D1::Point2F(sx + cardW, sy + cardH)), sc.Get(), &gb);
            g_sRt->FillRoundedRectangle(D2D1::RoundedRect(sr, 14, 14), gb.Get());
            DrawSkinPreviewArt(kSkins[i].id, sr, 14.0f);
            if (sel) {
                g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(sr, 14, 14), bAccent.Get(), 2.0f);
            } else if (std::wstring(kSkins[i].id) != L"intelligence") {
                g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(sr, 14, 14), bBorder.Get(), 0.9f);
            }

            const wchar_t* sName = IsPersianUi() ? kSkins[i].nameFa : kSkins[i].nameEn;
            const wchar_t* sSub = IsPersianUi() ? kSkins[i].subFa : kSkins[i].subEn;
            g_sRt->DrawTextW(sName, (UINT32)wcslen(sName), g_fCenter.Get(),
                             D2D1::RectF(sx + 8, sy + 20, sx + cardW - 8, sy + 44), bText.Get());
            g_sRt->DrawTextW(sSub, (UINT32)wcslen(sSub), g_fCenterSmall.Get(),
                             D2D1::RectF(sx + 8, sy + 44, sx + cardW - 8, sy + 64), bMuted.Get());
            g_hits.push_back({sr, 4, L"Notchly.Skin", kSkins[i].id, 0, 0, 0});
        }
        int rows = ((int)ARRAYSIZE(kSkins) + cols - 1) / cols;
        y += rows * (cardH + gap) + 10.0f;

        drawChoices(Tr(L"Base Color Palette", L"\u067E\u0627\u0644\u062A \u0631\u0646\u06AF \u067E\u0627\u06CC\u0647"), L"Themes.ThemePreset", {
            {L"obsidian", L"Obsidian"},
            {L"graphite", L"Graphite"},
            {L"midnight", L"Midnight"},
            {L"aurora",   L"Aurora"},
            {L"snow",     L"Snow"}
        });
        drawToggle(Tr(L"Material Depth Shading", L"\u0633\u0627\u06CC\u0647\u200C\u0631\u0648\u0634\u0646 \u0639\u0645\u0642\u06CC"),
                   Tr(L"Subtle Apple specular sheen and album-art accent bloom", L"\u0646\u0648\u0631\u067E\u0631\u062F\u0627\u0632\u06CC \u0634\u06CC\u0634\u0647\u200C\u0627\u06CC \u0648 \u062A\u0627\u0628\u0634 \u0631\u0646\u06AF \u06A9\u0627\u0648\u0631 \u0622\u0647\u0646\u06AF"),
                   L"Themes.MaterialDepth");
        drawToggle(Tr(L"Soft Drop Shadow", L"\u0633\u0627\u06CC\u0647 \u0646\u0631\u0645 \u0627\u0637\u0631\u0627\u0641 \u0627\u06CC\u0644\u0646\u062F"),
                   Tr(L"Floating ambient shadow beneath the pill", L"\u0633\u0627\u06CC\u0647 \u0634\u0646\u0627\u0648\u0631 \u0632\u06CC\u0631 \u06A9\u067E\u0633\u0648\u0644"),
                   L"Themes.DropShadow");
    }
    // === TAB 2: Modules & Worldwide Open-Meteo Live Weather Search ===
    else if (g_activeTab == 2) {
        drawHeader(Tr(L"Modules & Open-Meteo Weather", L"\u0645\u0627\u0698\u0648\u0644\u200C\u0647\u0627 \u0648 \u062C\u0633\u062A\u062C\u0648\u06CC \u0634\u0647\u0631 \u0622\u0628\u200C\u0648\u0647\u0648\u0627"),
                   Tr(L"Powered by Open-Meteo (ECMWF/GFS). Search ANY city worldwide in English or Persian.",
                      L"\u0628\u0627 \u0645\u0648\u062A\u0648\u0631 \u062F\u0642\u06CC\u0642 Open-Meteo — \u0647\u0631 \u0634\u0647\u0631\u06CC \u062F\u0631 \u062C\u0647\u0627\u0646 \u0631\u0627 \u0628\u0647 \u0641\u0627\u0631\u0633\u06CC \u06CC\u0627 \u0627\u0646\u06AF\u0644\u06CC\u0633\u06CC \u0633\u0631\u0686 \u06A9\u0646\u06CC\u062F."));

        // Live Weather City Search Card
        {
            std::vector<WeatherCityResult> resultsCopy;
            std::wstring statusCopy;
            {
                std::lock_guard<std::mutex> lock(g_cityResMtx);
                resultsCopy = g_cityResults;
                statusCopy = g_cityStatusMsg;
            }
            const float resRowH = 34.0f;
            const float extraH = !resultsCopy.empty() ? (resultsCopy.size() * (resRowH + 6.0f) + 8.0f)
                                                      : (!statusCopy.empty() ? 28.0f : 0.0f);
            const float cardH = 92.0f + extraH;
            D2D1_RECT_F card = D2D1::RectF(cLeft, y, cRight, y + cardH);
            g_sRt->FillRoundedRectangle(D2D1::RoundedRect(card, 13, 13), bCard.Get());
            g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(card, 13, 13), bBorder.Get(), 0.9f);

            std::wstring curCity = NotchlyStore::GetString(L"Modules.WeatherCity", L"");
            std::wstring hdr = std::wstring(Tr(L"Weather Location: ", L"\u0634\u0647\u0631 \u0641\u0639\u0644\u06CC: ")) +
                               (curCity.empty() ? std::wstring(Tr(L"Auto (IP)", L"\u062E\u0648\u062F\u06A9\u0627\u0631 (IP)")) : curCity);
            g_sRt->DrawTextW(hdr.c_str(), (UINT32)hdr.size(), g_fBody.Get(),
                             D2D1::RectF(cLeft + 16, y + 12, cRight - 16, y + 34), bText.Get());

            // Search input box + Search button + Auto button
            const float boxTop = y + 40.0f;
            const float boxBot = boxTop + 36.0f;
            const float autoBtnW = 82.0f;
            const float searchBtnW = 86.0f;
            D2D1_RECT_F inputRc = D2D1::RectF(cLeft + 16, boxTop, cRight - 16 - autoBtnW - searchBtnW - 16, boxBot);
            D2D1_RECT_F searchBtn = D2D1::RectF(inputRc.right + 8, boxTop, inputRc.right + 8 + searchBtnW, boxBot);
            D2D1_RECT_F autoBtn = D2D1::RectF(searchBtn.right + 8, boxTop, cRight - 16, boxBot);

            g_sRt->FillRoundedRectangle(D2D1::RoundedRect(inputRc, 9, 9), bPillDark.Get());
            g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(inputRc, 9, 9), g_citySearchFocused ? bAccent.Get() : bBorder.Get(), g_citySearchFocused ? 1.5f : 1.0f);
            std::wstring displayInput = g_cityQuery.empty()
                ? std::wstring(Tr(L"Click & type any city (e.g. Rasht, Tehran, Tokyo)...", L"\u06A9\u0644\u06CC\u06A9 \u06A9\u0631\u062F\u0647 \u0648 \u0646\u0627\u0645 \u0634\u0647\u0631 \u0631\u0627 \u062A\u0627\u06CC\u067E \u06A9\u0646\u06CC\u062F (\u0645\u062B\u0644 \u0631\u0634\u062A\u060C \u062A\u0647\u0631\u0627\u0646)..."))
                : (g_cityQuery + (g_citySearchFocused ? L"|" : L""));
            g_sRt->DrawTextW(displayInput.c_str(), (UINT32)displayInput.size(), g_fBody.Get(),
                             D2D1::RectF(inputRc.left + 12, inputRc.top + 8, inputRc.right - 8, inputRc.bottom - 6),
                             g_cityQuery.empty() ? bMuted.Get() : bText.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
            g_hits.push_back({inputRc, 7, L"", L"", 0, 0, 0});

            g_sRt->FillRoundedRectangle(D2D1::RoundedRect(searchBtn, 9, 9), ptIn(searchBtn) ? bAccent.Get() : bAccentSoft.Get());
            g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(searchBtn, 9, 9), bAccent.Get(), 1.1f);
            const wchar_t* sLbl = Tr(L"Search", L"\u062C\u0633\u062A\u062C\u0648");
            g_sRt->DrawTextW(sLbl, (UINT32)wcslen(sLbl), g_fCenter.Get(), searchBtn, bText.Get());
            g_hits.push_back({searchBtn, 8, L"", L"", 0, 0, 0});

            g_sRt->FillRoundedRectangle(D2D1::RoundedRect(autoBtn, 9, 9), ptIn(autoBtn) ? bCardHover.Get() : bTrack.Get());
            g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(autoBtn, 9, 9), bBorder.Get(), 0.9f);
            const wchar_t* aLbl = Tr(L"Auto IP", L"\u062E\u0648\u062F\u06A9\u0627\u0631");
            g_sRt->DrawTextW(aLbl, (UINT32)wcslen(aLbl), g_fCenter.Get(), autoBtn, bMuted.Get());
            g_hits.push_back({autoBtn, 10, L"", L"", 0, 0, 0});

            float ry = boxBot + 10.0f;
            if (!statusCopy.empty() && resultsCopy.empty()) {
                g_sRt->DrawTextW(statusCopy.c_str(), (UINT32)statusCopy.size(), g_fSmall.Get(),
                                 D2D1::RectF(cLeft + 18, ry, cRight - 18, ry + 20), bMuted.Get());
            }
            for (int i = 0; i < (int)resultsCopy.size(); ++i) {
                D2D1_RECT_F rrc = D2D1::RectF(cLeft + 16, ry, cRight - 16, ry + resRowH);
                g_sRt->FillRoundedRectangle(D2D1::RoundedRect(rrc, 8, 8), ptIn(rrc) ? bAccentSoft.Get() : bTrack.Get());
                if (ptIn(rrc)) g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(rrc, 8, 8), bAccent.Get(), 1.0f);
                g_sRt->DrawTextW(resultsCopy[i].displayLabel.c_str(), (UINT32)resultsCopy[i].displayLabel.size(), g_fBody.Get(),
                                 D2D1::RectF(rrc.left + 12, rrc.top + 7, rrc.right - 12, rrc.bottom - 5), bText.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
                g_hits.push_back({rrc, 9, L"", resultsCopy[i].displayLabel, i, 0, 0});
                ry += resRowH + 6.0f;
            }
            y += cardH + 10.0f;
        }

        drawToggle(Tr(L"Desktop Control Center (Instant Actions)", L"\u062A\u0628 Control Center (\u06A9\u0646\u062A\u0631\u0644\u200C\u0647\u0627\u06CC \u0641\u0648\u0631\u06CC)"),
                   Tr(L"In-place Sound Mute, Mic Mute, Stay Awake, Auto-Hide, Snip, Lock & Studio", L"\u0642\u0637\u0639/\u0648\u0635\u0644 \u0635\u062F\u0627 \u0648 \u0645\u06CC\u06A9\u0631\u0648\u0641\u0648\u0646\u060C \u0628\u06CC\u062F\u0627\u0631 \u0645\u0627\u0646\u062F\u0646\u060C \u0627\u062A\u0648\u0647\u0627\u06CC\u062F \u0648 \u0627\u0633\u06A9\u0631\u06CC\u0646\u200C\u0634\u0627\u062A"),
                   L"Notchly.ControlCenterModule");
        drawToggle(Tr(L"Per-App Media Volume Scroll", L"\u06A9\u0646\u062A\u0631\u0644 \u0648\u0644\u0648\u0645 \u0627\u062E\u062A\u0635\u0627\u0635\u06CC \u0622\u0647\u0646\u06AF \u0628\u0627 \u0627\u0633\u06A9\u0631\u0648\u0644"),
                   Tr(L"Scrolling on the media pill adjusts only the playing app (WASAPI), not whole Windows", L"\u0627\u0633\u06A9\u0631\u0648\u0644 \u0631\u0648\u06CC \u0645\u0648\u0632\u06CC\u06A9 \u0641\u0642\u0637 \u0635\u062F\u0627\u06CC \u0647\u0645\u0627\u0646 \u0628\u0631\u0646\u0627\u0645\u0647 \u0631\u0627 \u06A9\u0645 \u0648 \u0632\u06CC\u0627\u062F \u0645\u06CC\u200C\u06A9\u0646\u062F"),
                   L"Notchly.PerAppMediaScroll");
        drawToggle(Tr(L"Suppress YouTube & Shorts Popups", L"\u0633\u0627\u06CC\u0644\u0646\u062A \u0647\u0648\u0634\u0645\u0646\u062F \u06CC\u0648\u062A\u06CC\u0648\u0628 \u0648 \u0634\u0648\u0631\u062A"),
                   Tr(L"Stop browser YouTube/Shorts/TikTok videos from popping the island up and down", L"\u062C\u0644\u0648\u06AF\u06CC\u0631\u06CC \u0627\u0632 \u0628\u0627\u0644\u0627 \u0648 \u067E\u0627\u06CC\u06CC\u0646 \u0631\u0641\u062A\u0646 \u0627\u06CC\u0644\u0646\u062F \u0647\u0646\u06AF\u0627\u0645 \u062F\u06CC\u062F\u0646 \u06CC\u0648\u062A\u06CC\u0648\u0628 \u0648 \u0634\u0648\u0631\u062A"),
                   L"Notchly.SuppressYouTubeShorts");
        drawToggle(Tr(L"Live Lyrics & Karaoke", L"\u0645\u062A\u0646 \u0632\u0646\u062F\u0647 \u0622\u0647\u0646\u06AF (Lyrics)"),
                   Tr(L"Synchronized LRCLIB live lyrics with word glow", L"\u0646\u0645\u0627\u06CC\u0634 \u0644\u06CC\u0631\u06CC\u06A9 \u0647\u0645\u0627\u0647\u0646\u06AF \u0628\u0627 \u067E\u062E\u0634 \u0622\u0647\u0646\u06AF"),
                   L"Modules.Lyrics");
        drawToggle(Tr(L"Hardware Monitor (CPU / RAM / GPU)", L"\u0645\u0627\u0646\u06CC\u062A\u0648\u0631 \u0633\u062E\u062A\u200C\u0627\u0641\u0632\u0627\u0631"),
                   Tr(L"Live CPU, RAM, GPU, Disk & Network throughput card", L"\u0646\u0645\u0627\u06CC\u0634 \u0644\u062D\u0638\u0647\u200C\u0627\u06CC \u0645\u0635\u0631\u0641 \u067E\u0631\u062F\u0627\u0632\u0646\u062F\u0647\u060C \u0631\u0645 \u0648 \u06AF\u0631\u0627\u0641\u06CC\u06A9"),
                   L"Modules.HardwareMonitorModule");
        drawToggle(Tr(L"File Tray (Drag & Drop Shelf)", L"\u0642\u0641\u0633\u0647 \u0641\u0627\u06CC\u0644 (Drag & Drop)"),
                   Tr(L"Drop files onto the island to hold and drag into any app", L"\u06A9\u0634\u06CC\u062F\u0646 \u0648 \u0646\u06AF\u0647\u200C\u062F\u0627\u0634\u062A\u0646 \u0641\u0627\u06CC\u0644\u200C\u0647\u0627 \u0631\u0648\u06CC \u0627\u06CC\u0644\u0646\u062F"),
                   L"Modules.FileTrayModule");
        drawToggle(Tr(L"Weather Dashboard", L"\u0648\u0636\u0639\u06CC\u062A \u0622\u0628\u200C\u0648\u0647\u0648\u0627"),
                   Tr(L"Live temperature, humidity & wind card inside the island", L"\u062F\u0645\u0627\u060C \u0631\u0637\u0648\u0628\u062A \u0648 \u0628\u0627\u062F \u0628\u0647\u200C\u0635\u0648\u0631\u062A \u0632\u0646\u062F\u0647"),
                   L"Modules.Weather");
        drawToggle(Tr(L"Camera & Mic Privacy Dots", L"\u0646\u0642\u0627\u0637 \u062D\u0631\u06CC\u0645 \u062E\u0635\u0648\u0635\u06CC (\u062F\u0648\u0631\u0628\u06CC\u0646 \u0648 \u0645\u06CC\u06A9\u0631\u0648\u0641\u0648\u0646)"),
                   Tr(L"Green dot when camera is active, orange dot when mic is active", L"\u0646\u0642\u0637\u0647 \u0633\u0628\u0632 \u0628\u0631\u0627\u06CC \u062F\u0648\u0631\u0628\u06CC\u0646 \u0648 \u0646\u0627\u0631\u0646\u062C\u06CC \u0628\u0631\u0627\u06CC \u0645\u06CC\u06A9\u0631\u0648\u0641\u0648\u0646"),
                   L"Indicators.PrivacyDots");
    }
    // === TAB 3: Language, Shamsi & Smart Copy ===
    else if (g_activeTab == 3) {
        drawHeader(Tr(L"Language, Shamsi & Smart Copy", L"\u0632\u0628\u0627\u0646\u060C \u062A\u0642\u0648\u06CC\u0645 \u0634\u0645\u0633\u06CC \u0648 \u06A9\u067E\u06CC \u0647\u0648\u0634\u0645\u0646\u062F"),
                   Tr(L"Tip: Left-click directly on the Calendar inside the Island anytime to flip Shamsi <-> Gregorian!",
                      L"\u0646\u06A9\u062A\u0647: \u0647\u0631 \u0632\u0645\u0627\u0646 \u0631\u0648\u06CC \u062A\u0642\u0648\u06CC\u0645 \u0627\u06CC\u0644\u0646\u062F \u0686\u067E\u200C\u06A9\u0644\u06CC\u06A9 \u06A9\u0646\u06CC\u062F \u0628\u06CC\u0646 \u0634\u0645\u0633\u06CC \u0648 \u0645\u06CC\u0644\u0627\u062F\u06CC \u0633\u0648\u06CC\u0686 \u0645\u06CC\u200C\u0634\u0648\u062F!"));
        drawChoices(Tr(L"Interface Language", L"\u0632\u0628\u0627\u0646 \u0631\u0627\u0628\u0637 \u06A9\u0627\u0631\u0628\u0631\u06CC"), L"Modules.Language", {
            {L"en",        L"English"},
            {L"fa",        L"\u0641\u0627\u0631\u0633\u06CC"},
            {L"fingilish", L"Fingilish"},
            {L"auto",      L"Auto"}
        });
        drawToggle(Tr(L"Shamsi (Jalali) Calendar", L"\u062A\u0642\u0648\u06CC\u0645 \u0634\u0645\u0633\u06CC (\u062C\u0644\u0627\u0644\u06CC)"),
                   Tr(L"Also toggles instantly with 1 left-click on the Calendar card", L"\u0628\u0627 \u0686\u067E\u200C\u06A9\u0644\u06CC\u06A9 \u0631\u0648\u06CC \u062E\u0648\u062F \u062A\u0642\u0648\u06CC\u0645 \u0627\u06CC\u0644\u0646\u062F \u0647\u0645 \u0622\u0646\u06CC \u062A\u063A\u06CC\u06CC\u0631 \u0645\u06CC\u200C\u06A9\u0646\u062F"),
                   L"Notchly.ShamsiCalendar");
        drawToggle(Tr(L"Smart Copy Engine", L"\u0645\u0648\u062A\u0648\u0631 \u06A9\u067E\u06CC \u0647\u0648\u0634\u0645\u0646\u062F (Smart Copy)"),
                   Tr(L"Auto-detect Gregorian<->Shamsi dates, math equations, HEX colors & URLs", L"\u062A\u0634\u062E\u06CC\u0635 \u062E\u0648\u062F\u06A9\u0627\u0631 \u062A\u0627\u0631\u06CC\u062E \u0634\u0645\u0633\u06CC/\u0645\u06CC\u0644\u0627\u062F\u06CC\u060C \u0645\u062D\u0627\u0633\u0628\u0627\u062A \u0631\u06CC\u0627\u0636\u06CC \u0648 \u06A9\u062F \u0631\u0646\u06AF"),
                   L"Notchly.SmartCopy");
        drawToggle(Tr(L"Show Seconds on Clock", L"\u0646\u0645\u0627\u06CC\u0634 \u062B\u0627\u0646\u06CC\u0647 \u062F\u0631 \u0633\u0627\u0639\u062A"),
                   Tr(L"Include live seconds in the Idle clock view", L"\u0646\u0645\u0627\u06CC\u0634 \u062B\u0627\u0646\u06CC\u0647\u200C\u0634\u0645\u0627\u0631 \u0631\u0648\u06CC \u0633\u0627\u0639\u062A \u0627\u06CC\u0644\u0646\u062F"),
                   L"Modules.ShowSeconds");
    }
    // === TAB 4: System & Updates ===
    else if (g_activeTab == 4) {
        drawHeader(Tr(L"System, Updates & About", L"\u0633\u06CC\u0633\u062A\u0645\u060C \u0622\u067E\u062F\u06CC\u062A \u0648 \u062F\u0631\u0628\u0627\u0631\u0647"),
                   Tr(L"Notchly v2.3.0 — Pure Native C++ / Direct2D Engine (MIT License).",
                      L"Notchly v2.3.0 — \u0645\u0648\u062A\u0648\u0631 \u0646\u06CC\u062A\u06CC\u0648 C++ / Direct2D (\u0644\u0627\u06CC\u0633\u0646\u0633 MIT)."));
        drawToggle(Tr(L"Launch at Windows Startup", L"\u0627\u062C\u0631\u0627\u06CC \u062E\u0648\u062F\u06A9\u0627\u0631 \u0628\u0627 \u0648\u06CC\u0646\u062F\u0648\u0632"),
                   Tr(L"Start Notchly automatically whenever you sign in", L"\u0627\u062C\u0631\u0627\u06CC \u062E\u0648\u062F\u06A9\u0627\u0631 \u067E\u0633 \u0627\u0632 \u0631\u0648\u0634\u0646 \u0634\u062F\u0646 \u0633\u06CC\u0633\u062A\u0645"),
                   L"Notchly.LaunchAtStartup", true);
        drawToggle(Tr(L"Auto-Check GitHub Updates", L"\u0628\u0631\u0631\u0633\u06CC \u062E\u0648\u062F\u06A9\u0627\u0631 \u0622\u067E\u062F\u06CC\u062A\u200C\u0647\u0627"),
                   Tr(L"Check AmirAbbas8585/Notchly releases silently on launch", L"\u0686\u06A9 \u06A9\u0631\u062F\u0646 \u062E\u0648\u062F\u06A9\u0627\u0631 \u0646\u0633\u062E\u0647\u200C\u0647\u0627\u06CC \u062C\u062F\u06CC\u062F \u062F\u0631 \u06AF\u06CC\u062A\u200C\u0647\u0627\u0628"),
                   L"Notchly.AutoCheckUpdates");
        drawToggle(Tr(L"Silent Auto-Install Updates", L"\u0646\u0635\u0628 \u062E\u0648\u062F\u06A9\u0627\u0631 \u0648 \u0633\u0627\u06CC\u0644\u0646\u062A \u0622\u067E\u062F\u06CC\u062A\u200C\u0647\u0627"),
                   Tr(L"Download & install new versions automatically in background without opening browser", L"\u062F\u0627\u0646\u0644\u0648\u062F \u0648 \u0646\u0635\u0628 \u062E\u0648\u062F\u06A9\u0627\u0631 \u0646\u0633\u062E\u0647 \u062C\u062F\u06CC\u062F \u0628\u062F\u0648\u0646 \u0628\u0627\u0632 \u06A9\u0631\u062F\u0646 \u0635\u0641\u062D\u0647 \u062F\u0627\u0646\u0644\u0648\u062F"),
                   L"Notchly.SilentAutoUpdate");
        drawActionBtn(Tr(L"Check for Updates Now", L"\u0628\u0631\u0631\u0633\u06CC \u0622\u067E\u062F\u06CC\u062A \u0627\u0644\u0627\u0646"), L"check_update", true);
        drawActionBtn(Tr(L"Send Test Notification to Island", L"\u0627\u0631\u0633\u0627\u0644 \u0646\u0648\u062A\u06CC\u0641\u06CC\u06A9\u06CC\u0634\u0646 \u062A\u0633\u062A\u06CC \u0631\u0648\u06CC \u0627\u06CC\u0644\u0646\u062F"), L"test_notif");
        drawActionBtn(Tr(L"Open Quick Notes File", L"\u0628\u0627\u0632 \u06A9\u0631\u062F\u0646 \u0641\u0627\u06CC\u0644 \u06CC\u0627\u062F\u062F\u0627\u0634\u062A\u200C\u0647\u0627"), L"open_notes");
        drawActionBtn(Tr(L"Open Settings Folder (%APPDATA%\\Notchly)", L"\u0628\u0627\u0632 \u06A9\u0631\u062F\u0646 \u067E\u0648\u0634\u0647 \u062A\u0646\u0638\u06CC\u0645\u0627\u062A"), L"open_folder");
        drawActionBtn(Tr(L"Open GitHub Repository", L"\u0635\u0641\u062D\u0647 \u06AF\u06CC\u062A\u200C\u0647\u0627\u0628 Notchly"), L"open_github");
    }

    const float totalContentH = (y + g_scrollY) + 24.0f;
    g_maxScrollY = std::max(0.0f, totalContentH - H);
    g_scrollY = std::clamp(g_scrollY, 0.0f, g_maxScrollY);

    // Sleek custom scrollbar indicator
    if (g_maxScrollY > 4.0f) {
        float thumbH = std::max(36.0f, (H / totalContentH) * (H - 24.0f));
        float thumbY = 12.0f + (g_scrollY / g_maxScrollY) * (H - 24.0f - thumbH);
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(W - 9.0f, thumbY, W - 4.0f, thumbY + thumbH), 2.5f, 2.5f), bTrack.Get());
    }

    g_sRt->PopAxisAlignedClip();

    HRESULT hr = g_sRt->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        g_sRt.Reset();
    }
}

void ApplySliderAtX(const HitItem& item, float x) {
    float trackL = item.rc.left + 6.0f;
    float trackR = item.rc.right - 6.0f;
    float frac = std::clamp((x - trackL) / std::max(1.0f, trackR - trackL), 0.0f, 1.0f);
    int v = item.minVal + (int)std::lround(frac * (item.maxVal - item.minVal));
    NotchlyStore::SetInt(item.key.c_str(), v);
    if (item.key == L"Themes.PillOpacity") {
        Wh_SetIntValue(L"PillOpacityOverride", -1);
    }
    NotchlyStore::SaveSettings();
    NotchlyApp_ApplyAllSettings();
}

LRESULT CALLBACK SettingsWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(hwnd, &ps);
            DrawSettingsUi(hwnd);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE: {
            if (g_sRt) g_sRt->Resize(D2D1::SizeU(LOWORD(lp), HIWORD(lp)));
            if (wp != SIZE_MINIMIZED && LOWORD(lp) > 400 && HIWORD(lp) > 300) {
                Wh_SetIntValue(L"SettingsWinW", LOWORD(lp));
                Wh_SetIntValue(L"SettingsWinH", HIWORD(lp));
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSEMOVE: {
            g_mousePt.x = GET_X_LPARAM(lp);
            g_mousePt.y = GET_Y_LPARAM(lp);
            if (g_draggingSliderIdx >= 0 && g_draggingSliderIdx < (int)g_hits.size()) {
                ApplySliderAtX(g_hits[g_draggingSliderIdx], (float)g_mousePt.x);
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
            g_mousePt = {x, y};
            for (int i = (int)g_hits.size() - 1; i >= 0; --i) {
                const auto& h = g_hits[i];
                if (x >= h.rc.left && x <= h.rc.right && y >= h.rc.top && y <= h.rc.bottom) {
                    if (h.kind == 5) {
                        g_draggingSliderIdx = i;
                        SetCapture(hwnd);
                        ApplySliderAtX(h, (float)x);
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                    break;
                }
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            if (g_draggingSliderIdx >= 0) {
                g_draggingSliderIdx = -1;
                ReleaseCapture();
                return 0;
            }
            int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
            bool clickedSearchBox = false;
            for (int i = (int)g_hits.size() - 1; i >= 0; --i) {
                const auto& h = g_hits[i];
                if (x >= h.rc.left && x <= h.rc.right && y >= h.rc.top && y <= h.rc.bottom) {
                    if (h.kind == 1) {
                        g_activeTab = h.intVal;
                        g_scrollY = 0.0f;
                    } else if (h.kind == 2) {
                        if (h.strVal == L"__startup__") {
                            NotchlyApp_SetLaunchAtStartup(h.intVal != 0);
                        } else {
                            NotchlyStore::SetInt(h.key.c_str(), h.intVal);
                            if (h.key == L"Behavior.ExpandOnHover") Wh_SetIntValue(L"ExpandOnHoverOverride", -1);
                            if (h.key == L"Appearance.StripMode") Wh_SetIntValue(L"StripModeOverride", -1);
                            NotchlyStore::SaveSettings();
                            NotchlyApp_ApplyAllSettings();
                        }
                    } else if (h.kind == 3 || h.kind == 4) {
                        NotchlyStore::SetString(h.key.c_str(), h.strVal);
                        if (h.key == L"Appearance.ShapeStyle") {
                            Wh_SetIntValue(L"W11StyleOverride", -1);
                            Wh_SetIntValue(L"NotchStyleOverride", -1);
                        } else if (h.key == L"Themes.ThemePreset") {
                            Wh_SetIntValue(L"ThemePresetOverride", -1);
                        } else if (h.key == L"Behavior.AutoHideIdleSeconds" && h.strVal != L"0") {
                            NotchlyStore::SetInt(L"Behavior.UnhideOnHover", 1);
                        }
                        NotchlyStore::SaveSettings();
                        NotchlyApp_ApplyAllSettings();
                    } else if (h.kind == 6) {
                        if (h.key == L"check_update") NotchlyApp_CheckForUpdatesAsync(false);
                        else if (h.key == L"test_notif") NotchlyIsland_NotifyToast(L"Notchly", IsPersianUi() ? L"\u0646\u0648\u062A\u06CC\u0641\u06CC\u06A9\u06CC\u0634\u0646 \u062A\u0633\u062A\u06CC \u0628\u0627 \u0645\u0648\u0641\u0642\u06CC\u062A \u0646\u0645\u0627\u06CC\u0634 \u062F\u0627\u062F\u0647 \u0634\u062F!" : L"Test notification works!");
                        else if (h.key == L"open_notes") NotchlyNotes_OpenQuickAddDialog(hwnd);
                        else if (h.key == L"open_folder") ShellExecuteW(hwnd, L"open", NotchlyStore::GetStorageDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                        else if (h.key == L"open_github") ShellExecuteW(hwnd, L"open", L"https://github.com/AmirAbbas8585/Notchly", nullptr, nullptr, SW_SHOWNORMAL);
                    } else if (h.kind == 7) {
                        clickedSearchBox = true;
                        g_citySearchFocused = true;
                    } else if (h.kind == 8) {
                        clickedSearchBox = true;
                        TriggerWeatherCitySearch(hwnd);
                    } else if (h.kind == 9) {
                        std::lock_guard<std::mutex> lock(g_cityResMtx);
                        if (h.intVal >= 0 && h.intVal < (int)g_cityResults.size()) {
                            const auto& c = g_cityResults[h.intVal];
                            std::wstring label = c.name;
                            if (!c.country.empty()) label += L", " + c.country;
                            wchar_t latB[32], lonB[32];
                            swprintf_s(latB, L"%.4f", c.lat);
                            swprintf_s(lonB, L"%.4f", c.lon);
                            NotchlyStore::SetString(L"Modules.WeatherCity", label);
                            NotchlyStore::SetString(L"Modules.WeatherLat", latB);
                            NotchlyStore::SetString(L"Modules.WeatherLon", lonB);
                            NotchlyStore::SaveSettings();
                            g_cityResults.clear();
                            g_cityQuery.clear();
                            g_cityStatusMsg.clear();
                            NotchlyApp_ApplyAllSettings();
                        }
                    } else if (h.kind == 10) {
                        NotchlyStore::SetString(L"Modules.WeatherCity", L"");
                        NotchlyStore::SetString(L"Modules.WeatherLat", L"");
                        NotchlyStore::SetString(L"Modules.WeatherLon", L"");
                        NotchlyStore::SaveSettings();
                        {
                            std::lock_guard<std::mutex> lock(g_cityResMtx);
                            g_cityResults.clear();
                            g_cityStatusMsg.clear();
                        }
                        NotchlyApp_ApplyAllSettings();
                    }
                    break;
                }
            }
            if (!clickedSearchBox) g_citySearchFocused = false;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_CHAR: {
            if (g_activeTab == 2 && g_citySearchFocused) {
                wchar_t ch = (wchar_t)wp;
                if (ch == L'\r') {
                    TriggerWeatherCitySearch(hwnd);
                } else if (ch == L'\b') {
                    if (!g_cityQuery.empty()) g_cityQuery.pop_back();
                } else if (ch == 22) { // Ctrl+V paste
                    if (OpenClipboard(hwnd)) {
                        if (HANDLE hData = GetClipboardData(CF_UNICODETEXT)) {
                            if (const wchar_t* txt = static_cast<const wchar_t*>(GlobalLock(hData))) {
                                for (const wchar_t* p = txt; *p && g_cityQuery.size() < 48; ++p) {
                                    if (*p >= 32) g_cityQuery.push_back(*p);
                                }
                                GlobalUnlock(hData);
                            }
                        }
                        CloseClipboard();
                    }
                } else if (ch >= 32 && g_cityQuery.size() < 48) {
                    g_cityQuery.push_back(ch);
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;
        }
        case WM_SETTINGS_WEATHER_RESULTS:
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            g_scrollY = std::clamp(g_scrollY - (delta > 0 ? 48.0f : -48.0f), 0.0f, g_maxScrollY);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_SETTINGS_SELECT_TAB:
            g_activeTab = std::clamp((int)wp, 0, 4);
            g_scrollY = 0.0f;
            SetForegroundWindow(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            g_sRt.Reset();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void SettingsThreadMain(int initialTab) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, g_sD2d.GetAddressOf());
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                        reinterpret_cast<IUnknown**>(g_sDwrite.GetAddressOf()));

    if (g_sDwrite) {
        g_sDwrite->CreateTextFormat(L"Segoe UI Variable", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                    DWRITE_FONT_STRETCH_NORMAL, 21.0f, L"en-us", &g_fTitle);
        g_sDwrite->CreateTextFormat(L"Segoe UI Variable", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                    DWRITE_FONT_STRETCH_NORMAL, 18.0f, L"en-us", &g_fBrand);
        g_sDwrite->CreateTextFormat(L"Segoe UI Variable", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                    DWRITE_FONT_STRETCH_NORMAL, 13.5f, L"en-us", &g_fBody);
        g_sDwrite->CreateTextFormat(L"Segoe UI Variable", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                    DWRITE_FONT_STRETCH_NORMAL, 11.5f, L"en-us", &g_fSmall);
        g_sDwrite->CreateTextFormat(L"Segoe UI Variable", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                    DWRITE_FONT_STRETCH_NORMAL, 12.5f, L"en-us", &g_fCenter);
        g_sDwrite->CreateTextFormat(L"Segoe UI Variable", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                    DWRITE_FONT_STRETCH_NORMAL, 10.5f, L"en-us", &g_fCenterSmall);
        if (g_fCenter) {
            g_fCenter->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            g_fCenter->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
        if (g_fCenterSmall) {
            g_fCenterSmall->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            g_fCenterSmall->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }

    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = SettingsWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kSettingsClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(101));
    RegisterClassExW(&wc);

    int savedW = std::clamp(Wh_GetIntValue(L"SettingsWinW", 880), 700, 1280);
    int savedH = std::clamp(Wh_GetIntValue(L"SettingsWinH", 620), 500, 960);
    int sx = (GetSystemMetrics(SM_CXSCREEN) - savedW) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - savedH) / 2;

    g_activeTab = std::clamp(initialTab, 0, 4);
    g_scrollY = 0.0f;

    HWND hwnd = CreateWindowExW(
        0, kSettingsClass, L"Notchly Studio — Settings",
        WS_OVERLAPPEDWINDOW,
        sx, sy, savedW, savedH, nullptr, nullptr, wc.hInstance, nullptr);

    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
    int corner = 2;
    DwmSetWindowAttribute(hwnd, 33, &corner, sizeof(corner));

    {
        std::lock_guard<std::mutex> lock(g_settingsMtx);
        g_settingsHwnd = hwnd;
    }

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    SetForegroundWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    {
        std::lock_guard<std::mutex> lock(g_settingsMtx);
        g_settingsHwnd = nullptr;
    }
    g_fTitle.Reset();
    g_fBrand.Reset();
    g_fBody.Reset();
    g_fSmall.Reset();
    g_fCenter.Reset();
    g_fCenterSmall.Reset();
    g_sRt.Reset();
    g_sDwrite.Reset();
    g_sD2d.Reset();
    UnregisterClassW(kSettingsClass, GetModuleHandleW(nullptr));
    CoUninitialize();
    g_settingsOpen.store(false);
}

} // namespace

void NotchlySettings_Open(int initialTab) {
    if (g_settingsOpen.load()) {
        std::lock_guard<std::mutex> lock(g_settingsMtx);
        if (g_settingsHwnd && IsWindow(g_settingsHwnd)) {
            ShowWindow(g_settingsHwnd, SW_RESTORE);
            PostMessageW(g_settingsHwnd, WM_SETTINGS_SELECT_TAB, (WPARAM)initialTab, 0);
            return;
        }
    }
    if (g_settingsThread.joinable()) g_settingsThread.join();
    g_settingsOpen.store(true);
    g_settingsThread = std::thread(SettingsThreadMain, initialTab);
}

void NotchlySettings_Close() {
    {
        std::lock_guard<std::mutex> lock(g_settingsMtx);
        if (g_settingsHwnd && IsWindow(g_settingsHwnd)) {
            PostMessageW(g_settingsHwnd, WM_CLOSE, 0, 0);
        }
    }
    if (g_settingsThread.joinable()) g_settingsThread.join();
    g_settingsOpen.store(false);
}

bool NotchlySettings_IsOpen() {
    return g_settingsOpen.load();
}
