// ============================================================================
// Notchly v2.0 - Native Direct2D Frameless/Mica Settings Studio
// Instant-open, zero-WebView2, live-apply settings dashboard with 6 tabs,
// 14 animated skin cards, macOS Dock controls, and EN/FA/Fingilish support.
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

struct HitItem {
    D2D1_RECT_F rc{};
    int kind = 0; // 1=tab, 2=toggle, 3=choice, 4=skin, 5=slider, 6=action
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
    uint32_t c1;
    uint32_t c2;
};

constexpr SkinDef kSkins[] = {
    {L"none",      L"Clean / Glass", L"\u0633\u0627\u062F\u0647 / \u0634\u06CC\u0634\u0647\u200C\u0627\u06CC", 0x262936, 0x101218},
    {L"nebula",    L"Nebula",        L"\u0633\u062D\u0627\u0628\u06CC",             0xA83DFA, 0x389EFA},
    {L"venom",     L"Venom",         L"\u0648\u0646\u0648\u0645",                   0x1AD95C, 0x0D6B3D},
    {L"storm",     L"Storm Cloud",   L"\u0627\u0628\u0631 \u0637\u0648\u0641\u0627\u0646\u06CC", 0x6180C7, 0xB3CCFF},
    {L"water",     L"Water",         L"\u0622\u0628",                               0x14A8FA, 0x0DE6D1},
    {L"lava",      L"Lava",          L"\u06AF\u062F\u0627\u0632\u0647",             0xFA4714, 0xFAAD1A},
    {L"ice",       L"Ice",           L"\u06CC\u062E",                               0x8FE0FF, 0x4799F2},
    {L"cyber",     L"Cyber",         L"\u0633\u0627\u06CC\u0628\u0631",             0xFA24A3, 0x1AEBFB},
    {L"ember",     L"Ember",         L"\u0627\u062E\u06AF\u0631",                   0xF57514, 0xD62924},
    {L"reactor",   L"Reactor",       L"\u0631\u0627\u06A9\u062A\u0648\u0631",       0x14F5D1, 0x297AFA},
    {L"crimson",   L"Crimson",       L"\u0642\u0631\u0645\u0632 \u0622\u062A\u0634\u06CC\u0646", 0xEB1A3D, 0x8A0D52},
    {L"nightsky",  L"Night Sky",     L"\u0622\u0633\u0645\u0627\u0646 \u0634\u0628", 0x2E47B8, 0x8552DB},
    {L"aurora",    L"Aurora",        L"\u0634\u0641\u0642 \u0642\u0637\u0628\u06CC", 0x29F0A3, 0x8A42F5},
    {L"neonpulse", L"Neon Pulse",    L"\u0646\u0628\u0636 \u0646\u0626\u0648\u0646", 0x6B61FF, 0xFA42C7},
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

ComPtr<ID2D1Factory> g_sD2d;
ComPtr<IDWriteFactory> g_sDwrite;
ComPtr<ID2D1HwndRenderTarget> g_sRt;
ComPtr<IDWriteTextFormat> g_fTitle;
ComPtr<IDWriteTextFormat> g_fSection;
ComPtr<IDWriteTextFormat> g_fBody;
ComPtr<IDWriteTextFormat> g_fSmall;
ComPtr<IDWriteTextFormat> g_fCenter;

D2D1_COLOR_F RgbF(uint32_t rgb, float a = 1.0f) {
    return D2D1::ColorF(((rgb >> 16) & 0xFF) / 255.0f,
                        ((rgb >> 8) & 0xFF) / 255.0f,
                        (rgb & 0xFF) / 255.0f, a);
}

bool IsPersianUi() {
    std::wstring lang = NotchlyStore::GetString(L"Modules.Language", L"en");
    return lang == L"fa";
}

bool IsFingilishUi() {
    std::wstring lang = NotchlyStore::GetString(L"Modules.Language", L"en");
    return lang == L"fingilish";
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

    // Rich deep-obsidian Studio backdrop gradient
    {
        D2D1_GRADIENT_STOP stops[2] = {
            {0.0f, D2D1::ColorF(0.055f, 0.062f, 0.095f, 1.0f)},
            {1.0f, D2D1::ColorF(0.032f, 0.036f, 0.056f, 1.0f)}
        };
        ComPtr<ID2D1GradientStopCollection> sc;
        ComPtr<ID2D1LinearGradientBrush> bg;
        g_sRt->CreateGradientStopCollection(stops, 2, &sc);
        g_sRt->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, 0), D2D1::Point2F(W, H)), sc.Get(), &bg);
        g_sRt->FillRectangle(D2D1::RectF(0, 0, W, H), bg.Get());
    }

    ComPtr<ID2D1SolidColorBrush> bSidebar, bCard, bCardHover, bBorder, bAccent, bAccentSoft, bText, bMuted, bGreen, bTrack;
    g_sRt->CreateSolidColorBrush(D2D1::ColorF(0.08f, 0.09f, 0.14f, 0.92f), &bSidebar);
    g_sRt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 0.055f), &bCard);
    g_sRt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 0.105f), &bCardHover);
    g_sRt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 0.11f), &bBorder);
    g_sRt->CreateSolidColorBrush(RgbF(0x4CC9F0, 1.0f), &bAccent);
    g_sRt->CreateSolidColorBrush(RgbF(0x4CC9F0, 0.22f), &bAccentSoft);
    g_sRt->CreateSolidColorBrush(D2D1::ColorF(0.96f, 0.97f, 1.0f, 0.98f), &bText);
    g_sRt->CreateSolidColorBrush(D2D1::ColorF(0.66f, 0.70f, 0.78f, 0.90f), &bMuted);
    g_sRt->CreateSolidColorBrush(RgbF(0x30D158, 1.0f), &bGreen);
    g_sRt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 0.16f), &bTrack);

    auto ptIn = [&](const D2D1_RECT_F& r) {
        return g_mousePt.x >= r.left && g_mousePt.x <= r.right &&
               g_mousePt.y >= r.top && g_mousePt.y <= r.bottom;
    };

    // === Left Sidebar ===
    const float sideW = 212.0f;
    g_sRt->FillRectangle(D2D1::RectF(0, 0, sideW, H), bSidebar.Get());
    g_sRt->DrawLine(D2D1::Point2F(sideW, 0), D2D1::Point2F(sideW, H), bBorder.Get(), 1.0f);

    // Brand header
    {
        std::wstring brand = L"Notchly Studio";
        std::wstring ver = L"v2.0.0  •  Native Direct2D";
        g_sRt->DrawTextW(brand.c_str(), (UINT32)brand.size(), g_fTitle.Get(),
                         D2D1::RectF(20, 20, sideW - 16, 48), bText.Get());
        g_sRt->DrawTextW(ver.c_str(), (UINT32)ver.size(), g_fSmall.Get(),
                         D2D1::RectF(20, 48, sideW - 16, 68), bMuted.Get());
    }

    const wchar_t* tabLabels[6] = {
        Tr(L"Shape & Motion",     L"\u0634\u06A9\u0644 \u0648 \u062D\u0631\u06A9\u062A",         L"Shape & Motion"),
        Tr(L"Themes & Skins",     L"\u062A\u0645 \u0648 \u0627\u0633\u06A9\u06CC\u0646\u200C\u0647\u0627", L"Themes & Skins"),
        Tr(L"Island Modules",     L"\u0645\u0627\u0698\u0648\u0644\u200C\u0647\u0627\u06CC \u0627\u06CC\u0644\u0646\u062F", L"Modules"),
        Tr(L"macOS Bottom Dock",  L"\u062F\u0627\u06A9 \u0645\u06A9 (\u067E\u0627\u06CC\u06CC\u0646)", L"macOS Dock"),
        Tr(L"Language & Shamsi",  L"\u0632\u0628\u0627\u0646 \u0648 \u062A\u0642\u0648\u06CC\u0645 \u0634\u0645\u0633\u06CC", L"Zaban & Shamsi"),
        Tr(L"System & Updates",   L"\u0633\u06CC\u0633\u062A\u0645 \u0648 \u0622\u067E\u062F\u06CC\u062A", L"System & Update"),
    };

    for (int i = 0; i < 6; ++i) {
        D2D1_RECT_F tr = D2D1::RectF(14, 86.0f + i * 44.0f, sideW - 14, 122.0f + i * 44.0f);
        bool active = (g_activeTab == i);
        bool hov = ptIn(tr);
        if (active) {
            g_sRt->FillRoundedRectangle(D2D1::RoundedRect(tr, 10, 10), bAccentSoft.Get());
            g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(tr, 10, 10), bAccent.Get(), 1.0f);
        } else if (hov) {
            g_sRt->FillRoundedRectangle(D2D1::RoundedRect(tr, 10, 10), bCard.Get());
        }
        g_sRt->DrawTextW(tabLabels[i], (UINT32)wcslen(tabLabels[i]), g_fBody.Get(),
                         D2D1::RectF(tr.left + 14, tr.top + 8, tr.right - 10, tr.bottom - 6),
                         active ? bText.Get() : bMuted.Get());
        g_hits.push_back({tr, 1, L"", L"", i, 0, 0});
    }

    // Live-apply indicator badge at bottom of sidebar
    {
        D2D1_RECT_F badge = D2D1::RectF(14, H - 52, sideW - 14, H - 16);
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(badge, 10, 10), bCard.Get());
        g_sRt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(badge.left + 16, (badge.top + badge.bottom) * 0.5f), 4.5f, 4.5f), bGreen.Get());
        const wchar_t* liveTxt = Tr(L"Changes apply live", L"\u062A\u063A\u06CC\u06CC\u0631\u0627\u062A \u0622\u0646\u06CC \u0627\u0639\u0645\u0627\u0644 \u0645\u06CC\u200C\u0634\u0648\u0646\u062F", L"Live apply faale");
        g_sRt->DrawTextW(liveTxt, (UINT32)wcslen(liveTxt), g_fSmall.Get(),
                         D2D1::RectF(badge.left + 28, badge.top + 9, badge.right - 8, badge.bottom - 6), bMuted.Get());
    }

    // === Right Scrollable Content Pane ===
    const float cLeft = sideW + 26.0f;
    const float cRight = W - 26.0f;
    const float cW = cRight - cLeft;

    g_sRt->PushAxisAlignedClip(D2D1::RectF(sideW + 1, 0, W, H), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    float y = 24.0f - g_scrollY;

    auto drawHeader = [&](const wchar_t* title, const wchar_t* sub) {
        g_sRt->DrawTextW(title, (UINT32)wcslen(title), g_fTitle.Get(),
                         D2D1::RectF(cLeft, y, cRight, y + 30), bText.Get());
        y += 30.0f;
        g_sRt->DrawTextW(sub, (UINT32)wcslen(sub), g_fSmall.Get(),
                         D2D1::RectF(cLeft, y, cRight, y + 20), bMuted.Get());
        y += 30.0f;
    };

    auto drawToggle = [&](const wchar_t* label, const wchar_t* desc, const wchar_t* key, bool isStartup = false) {
        const float h = 56.0f;
        D2D1_RECT_F card = D2D1::RectF(cLeft, y, cRight, y + h);
        bool hov = ptIn(card);
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(card, 12, 12), hov ? bCardHover.Get() : bCard.Get());
        g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(card, 12, 12), bBorder.Get(), 0.9f);
        g_sRt->DrawTextW(label, (UINT32)wcslen(label), g_fBody.Get(),
                         D2D1::RectF(cLeft + 16, y + 9, cRight - 84, y + 30), bText.Get());
        g_sRt->DrawTextW(desc, (UINT32)wcslen(desc), g_fSmall.Get(),
                         D2D1::RectF(cLeft + 16, y + 30, cRight - 84, y + 50), bMuted.Get());

        bool on = isStartup ? NotchlyApp_GetLaunchAtStartup() : (NotchlyStore::GetInt(key, 0) != 0);
        D2D1_RECT_F sw = D2D1::RectF(cRight - 60, y + 16, cRight - 16, y + 40);
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(sw, 12, 12), on ? bGreen.Get() : bTrack.Get());
        float knobX = on ? (sw.right - 12.0f) : (sw.left + 12.0f);
        g_sRt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(knobX, (sw.top + sw.bottom) * 0.5f), 9.0f, 9.0f), bText.Get());

        g_hits.push_back({card, 2, key, isStartup ? L"__startup__" : L"", on ? 0 : 1, 0, 0});
        y += h + 10.0f;
    };

    auto drawChoices = [&](const wchar_t* label, const wchar_t* key,
                           const std::vector<std::pair<std::wstring, std::wstring>>& opts) {
        const float h = 76.0f;
        D2D1_RECT_F card = D2D1::RectF(cLeft, y, cRight, y + h);
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(card, 12, 12), bCard.Get());
        g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(card, 12, 12), bBorder.Get(), 0.9f);
        g_sRt->DrawTextW(label, (UINT32)wcslen(label), g_fBody.Get(),
                         D2D1::RectF(cLeft + 16, y + 10, cRight - 16, y + 30), bText.Get());

        std::wstring cur = NotchlyStore::GetString(key, opts[0].first.c_str());
        int n = (int)opts.size();
        float gap = 8.0f;
        float btnW = (cW - 32.0f - gap * (n - 1)) / (float)n;
        for (int i = 0; i < n; ++i) {
            D2D1_RECT_F br = D2D1::RectF(cLeft + 16.0f + i * (btnW + gap), y + 36.0f,
                                         cLeft + 16.0f + i * (btnW + gap) + btnW, y + 66.0f);
            bool sel = (_wcsicmp(cur.c_str(), opts[i].first.c_str()) == 0);
            bool hov = ptIn(br);
            g_sRt->FillRoundedRectangle(D2D1::RoundedRect(br, 8, 8),
                                        sel ? bAccentSoft.Get() : (hov ? bCardHover.Get() : bTrack.Get()));
            if (sel) g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(br, 8, 8), bAccent.Get(), 1.1f);
            g_sRt->DrawTextW(opts[i].second.c_str(), (UINT32)opts[i].second.size(), g_fCenter.Get(),
                             br, sel ? bText.Get() : bMuted.Get());
            g_hits.push_back({br, 3, key, opts[i].first, 0, 0, 0});
        }
        y += h + 10.0f;
    };

    auto drawSlider = [&](const wchar_t* label, const wchar_t* key, int minV, int maxV, const wchar_t* suffix) {
        const float h = 66.0f;
        D2D1_RECT_F card = D2D1::RectF(cLeft, y, cRight, y + h);
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(card, 12, 12), bCard.Get());
        g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(card, 12, 12), bBorder.Get(), 0.9f);
        int val = std::clamp(NotchlyStore::GetInt(key, minV), minV, maxV);
        std::wstring valStr = std::to_wstring(val) + suffix;
        g_sRt->DrawTextW(label, (UINT32)wcslen(label), g_fBody.Get(),
                         D2D1::RectF(cLeft + 16, y + 10, cRight - 90, y + 30), bText.Get());
        g_sRt->DrawTextW(valStr.c_str(), (UINT32)valStr.size(), g_fBody.Get(),
                         D2D1::RectF(cRight - 84, y + 10, cRight - 16, y + 30), bAccent.Get());

        D2D1_RECT_F track = D2D1::RectF(cLeft + 16, y + 40, cRight - 16, y + 48);
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(track, 4, 4), bTrack.Get());
        float frac = (float)(val - minV) / (float)std::max(1, maxV - minV);
        float fillX = track.left + (track.right - track.left) * frac;
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(track.left, track.top, fillX, track.bottom), 4, 4), bAccent.Get());
        g_sRt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(fillX, (track.top + track.bottom) * 0.5f), 8.0f, 8.0f), bText.Get());

        D2D1_RECT_F hitRc = D2D1::RectF(track.left - 6, track.top - 10, track.right + 6, track.bottom + 10);
        g_hits.push_back({hitRc, 5, key, L"", val, minV, maxV});
        y += h + 10.0f;
    };

    auto drawActionBtn = [&](const wchar_t* label, const wchar_t* actionId, bool accentStyle = false) {
        const float h = 44.0f;
        D2D1_RECT_F btn = D2D1::RectF(cLeft, y, cRight, y + h);
        bool hov = ptIn(btn);
        g_sRt->FillRoundedRectangle(D2D1::RoundedRect(btn, 10, 10),
                                    accentStyle ? (hov ? bAccent.Get() : bAccentSoft.Get()) : (hov ? bCardHover.Get() : bCard.Get()));
        g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(btn, 10, 10), accentStyle ? bAccent.Get() : bBorder.Get(), 1.0f);
        g_sRt->DrawTextW(label, (UINT32)wcslen(label), g_fCenter.Get(), btn, bText.Get());
        g_hits.push_back({btn, 6, actionId, L"", 0, 0, 0});
        y += h + 10.0f;
    };

    // === Render Active Tab Content ===
    if (g_activeTab == 0) {
        drawHeader(Tr(L"Shape & Motion", L"\u0634\u06A9\u0644 \u0648 \u062D\u0631\u06A9\u062A"),
                   Tr(L"Switch between Apple iPhone Pill, MacBook Notch cutout, and Windows 11 Flyout.",
                      L"\u062A\u063A\u06CC\u06CC\u0631 \u062D\u0627\u0644\u062A \u0628\u06CC\u0646 \u06A9\u067E\u0633\u0648\u0644 \u0622\u06CC\u0641\u0648\u0646\u060C \u0646\u0627\u0686 \u0645\u06A9\u200C\u0628\u0648\u06A9 \u0648 \u0648\u06CC\u0646\u062F\u0648\u0632 \u06F1\u06F1."));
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
        drawChoices(Tr(L"Screen Position", L"\u0645\u0648\u0642\u0639\u06CC\u062A \u0631\u0648\u06CC \u0635\u0641\u062D\u0647"), L"Appearance.Position", {
            {L"top-center",    L"Top Center"},
            {L"top-left",      L"Top Left"},
            {L"top-right",     L"Top Right"},
            {L"bottom-center", L"Bottom"}
        });
        drawChoices(Tr(L"Spring Physics Style", L"\u0641\u06CC\u0632\u06CC\u06A9 \u0641\u0646\u0631\u06CC \u0627\u0646\u06CC\u0645\u06CC\u0634\u0646"), L"Animations.AnimationStyle", {
            {L"default", L"Apple Spring"},
            {L"bouncy",  L"Bouncy"},
            {L"snappy",  L"Snappy"},
            {L"smooth",  L"Smooth"}
        });
        drawSlider(Tr(L"Pill Opacity", L"\u0634\u0641\u0627\u0641\u06CC\u062A \u0627\u06CC\u0644\u0646\u062F"), L"Themes.PillOpacity", 35, 100, L"%");
        drawToggle(Tr(L"Expand on Hover", L"\u0628\u0627\u0632 \u0634\u062F\u0646 \u0628\u0627 \u062D\u0631\u06A9\u062A \u0645\u0648\u0633"),
                   Tr(L"Automatically expand dashboard when hovering the pill", L"\u0628\u0627 \u0628\u0631\u062F\u0646 \u0645\u0648\u0633 \u0631\u0648\u06CC \u0627\u06CC\u0644\u0646\u062F \u0628\u0647\u200C\u0635\u0648\u0631\u062A \u062E\u0648\u062F\u06A9\u0627\u0631 \u0628\u0627\u0632 \u0634\u0648\u062F"),
                   L"Behavior.ExpandOnHover");
        drawToggle(Tr(L"Auto-Hide in Fullscreen", L"\u0645\u062E\u0641\u06CC \u062F\u0631 \u062D\u0627\u0644\u062A \u062A\u0645\u0627\u0645\u200C\u0635\u0641\u062D\u0647"),
                   Tr(L"Hide the island automatically while gaming or watching videos", L"\u062F\u0631 \u0628\u0627\u0632\u06CC\u200C\u0647\u0627 \u0648 \u0648\u06CC\u062F\u06CC\u0648\u0647\u0627\u06CC \u062A\u0645\u0627\u0645\u200C\u0635\u0641\u062D\u0647 \u0628\u0647\u200C\u0635\u0648\u0631\u062A \u062E\u0648\u062F\u06A9\u0627\u0631 \u0645\u062E\u0641\u06CC \u0634\u0648\u062F"),
                   L"Behavior.AutoHideFullscreen");
        drawToggle(Tr(L"Ultra-Thin Strip Mode", L"\u062D\u0627\u0644\u062A \u0646\u0648\u0627\u0631 \u0628\u0627\u0631\u06CC\u06A9"),
                   Tr(L"Rest as a minimal top edge strip until hovered", L"\u062F\u0631 \u062D\u0627\u0644\u062A \u0639\u0627\u062F\u06CC \u0641\u0642\u0637 \u06CC\u06A9 \u0646\u0648\u0627\u0631 \u0628\u0627\u0631\u06CC\u06A9 \u0628\u0627\u0644\u0627\u06CC \u0635\u0641\u062D\u0647 \u0628\u0627\u0634\u062F"),
                   L"Appearance.StripMode");
    } else if (g_activeTab == 1) {
        drawHeader(Tr(L"Themes & Animated Skins", L"\u062A\u0645\u200C\u0647\u0627 \u0648 \u0627\u0633\u06A9\u06CC\u0646\u200C\u0647\u0627\u06CC \u0645\u062A\u062D\u0631\u06A9"),
                   Tr(L"14 hardware-accelerated Direct2D Notchly skins plus 8 base color palettes.",
                      L"\u06F1\u06F4 \u0627\u0633\u06A9\u06CC\u0646 \u0645\u062A\u062D\u0631\u06A9 Direct2D \u0627\u062E\u062A\u0635\u0627\u0635\u06CC Notchly \u0628\u0647\u200C\u0647\u0645\u0631\u0627\u0647 \u067E\u0627\u0644\u062A\u200C\u0647\u0627\u06CC \u0631\u0646\u06AF\u06CC."));

        drawChoices(Tr(L"Base Color Palette", L"\u067E\u0627\u0644\u062A \u0631\u0646\u06AF \u067E\u0627\u06CC\u0647"), L"Themes.ThemePreset", {
            {L"obsidian", L"Obsidian"},
            {L"graphite", L"Graphite"},
            {L"midnight", L"Midnight"},
            {L"aurora",   L"Aurora"},
            {L"snow",     L"Snow"}
        });

        // Skin card grid (3 columns)
        std::wstring curSkin = NotchlyStore::GetString(L"Notchly.Skin", L"none");
        const int cols = 3;
        const float gap = 10.0f;
        const float cardW = (cW - gap * (cols - 1)) / cols;
        const float cardH = 62.0f;
        for (int i = 0; i < (int)ARRAYSIZE(kSkins); ++i) {
            int r = i / cols, c = i % cols;
            float sx = cLeft + c * (cardW + gap);
            float sy = y + r * (cardH + gap);
            D2D1_RECT_F sr = D2D1::RectF(sx, sy, sx + cardW, sy + cardH);
            bool sel = (curSkin == kSkins[i].id);

            D2D1_GRADIENT_STOP st[2] = {
                {0.0f, RgbF(kSkins[i].c1, sel ? 0.55f : 0.30f)},
                {1.0f, RgbF(kSkins[i].c2, sel ? 0.45f : 0.22f)}
            };
            ComPtr<ID2D1GradientStopCollection> sc;
            ComPtr<ID2D1LinearGradientBrush> gb;
            g_sRt->CreateGradientStopCollection(st, 2, &sc);
            g_sRt->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(D2D1::Point2F(sx, sy), D2D1::Point2F(sx + cardW, sy + cardH)),
                sc.Get(), &gb);
            g_sRt->FillRoundedRectangle(D2D1::RoundedRect(sr, 12, 12), gb.Get());
            g_sRt->DrawRoundedRectangle(D2D1::RoundedRect(sr, 12, 12),
                                        sel ? bAccent.Get() : bBorder.Get(), sel ? 1.8f : 0.9f);

            const wchar_t* sName = IsPersianUi() ? kSkins[i].nameFa : kSkins[i].nameEn;
            g_sRt->DrawTextW(sName, (UINT32)wcslen(sName), g_fCenter.Get(), sr, bText.Get());
            g_hits.push_back({sr, 4, L"Notchly.Skin", kSkins[i].id, 0, 0, 0});
        }
        int rows = ((int)ARRAYSIZE(kSkins) + cols - 1) / cols;
        y += rows * (cardH + gap) + 8.0f;

        drawToggle(Tr(L"Material Depth Shading", L"\u0633\u0627\u06CC\u0647\u200C\u0631\u0648\u0634\u0646 \u0639\u0645\u0642\u06CC"),
                   Tr(L"Subtle Apple specular sheen and album-art accent bloom", L"\u0646\u0648\u0631\u067E\u0631\u062F\u0627\u0632\u06CC \u0634\u06CC\u0634\u0647\u200C\u0627\u06CC \u0648 \u062A\u0627\u0628\u0634 \u0631\u0646\u06AF \u06A9\u0627\u0648\u0631 \u0622\u0647\u0646\u06AF"),
                   L"Themes.MaterialDepth");
        drawToggle(Tr(L"Soft Drop Shadow", L"\u0633\u0627\u06CC\u0647 \u0646\u0631\u0645 \u0627\u0637\u0631\u0627\u0641 \u0627\u06CC\u0644\u0646\u062F"),
                   Tr(L"Floating ambient depth shadow beneath the pill", L"\u0633\u0627\u06CC\u0647 \u0634\u0646\u0627\u0648\u0631 \u0632\u06CC\u0631 \u06A9\u067E\u0633\u0648\u0644"),
                   L"Themes.DropShadow");
    } else if (g_activeTab == 2) {
        drawHeader(Tr(L"Island Modules", L"\u0645\u0627\u0698\u0648\u0644\u200C\u0647\u0627 \u0648 \u0627\u0645\u06A9\u0627\u0646\u0627\u062A"),
                   Tr(L"Enable or disable dashboards, smart media controls, and privacy indicators.",
                      L"\u0641\u0639\u0627\u0644 \u06CC\u0627 \u063A\u06CC\u0631\u0641\u0639\u0627\u0644 \u06A9\u0631\u062F\u0646 \u062F\u0627\u0634\u0628\u0648\u0631\u062F\u0647\u0627 \u0648 \u0642\u0627\u0628\u0644\u06CC\u062A\u200C\u0647\u0627\u06CC \u0647\u0648\u0634\u0645\u0646\u062F."));
        drawToggle(Tr(L"macOS Control Center Tab", L"\u062A\u0628 Control Center \u0645\u06A9"),
                   Tr(L"Quick Wi-Fi, Bluetooth, Night Light, Dock toggle & Screenshot inside Island", L"\u062F\u0633\u062A\u0631\u0633\u06CC \u0633\u0631\u06CC\u0639 \u0648\u0627\u06CC\u200C\u0641\u0627\u06CC\u060C \u0628\u0644\u0648\u062A\u0648\u062B\u060C \u0646\u0648\u0631 \u0634\u0628 \u0648 \u062F\u0627\u06A9"),
                   L"Notchly.ControlCenterModule");
        drawToggle(Tr(L"Per-App Media Volume Scroll", L"\u06A9\u0646\u062A\u0631\u0644 \u0648\u0644\u0648\u0645 \u0627\u062E\u062A\u0635\u0627\u0635\u06CC \u0622\u0647\u0646\u06AF \u0628\u0627 \u0627\u0633\u06A9\u0631\u0648\u0644"),
                   Tr(L"Scrolling on the media pill adjusts only the playing app (WASAPI), not whole Windows", L"\u0627\u0633\u06A9\u0631\u0648\u0644 \u0631\u0648\u06CC \u0645\u0648\u0632\u06CC\u06A9 \u0641\u0642\u0637 \u0635\u062F\u0627\u06CC \u0647\u0645\u0627\u0646 \u0628\u0631\u0646\u0627\u0645\u0647 \u0631\u0627 \u06A9\u0645 \u0648 \u0632\u06CC\u0627\u062F \u0645\u06CC\u200C\u06A9\u0646\u062F"),
                   L"Notchly.PerAppMediaScroll");
        drawToggle(Tr(L"Suppress YouTube & Shorts Popups", L"\u0633\u0627\u06CC\u0644\u0646\u062A \u0647\u0648\u0634\u0645\u0646\u062F \u06CC\u0648\u062A\u06CC\u0648\u0628 \u0648 \u0634\u0648\u0631\u062A"),
                   Tr(L"Stop browser YouTube/Shorts/TikTok videos from auto-expanding the island", L"\u062C\u0644\u0648\u06AF\u06CC\u0631\u06CC \u0627\u0632 \u0628\u0627\u0644\u0627 \u0648 \u067E\u0627\u06CC\u06CC\u0646 \u0631\u0641\u062A\u0646 \u0627\u06CC\u0644\u0646\u062F \u0647\u0646\u06AF\u0627\u0645 \u062F\u06CC\u062F\u0646 \u06CC\u0648\u062A\u06CC\u0648\u0628 \u0648 \u0634\u0648\u0631\u062A"),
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
                   Tr(L"Live local temperature, humidity, and wind conditions", L"\u062F\u0645\u0627\u060C \u0631\u0637\u0648\u0628\u062A \u0648 \u0628\u0627\u062F \u0628\u0647\u200C\u0635\u0648\u0631\u062A \u0632\u0646\u062F\u0647"),
                   L"Modules.Weather");
        drawToggle(Tr(L"Camera & Mic Privacy Dots", L"\u0646\u0642\u0627\u0637 \u062D\u0631\u06CC\u0645 \u062E\u0635\u0648\u0635\u06CC (\u062F\u0648\u0631\u0628\u06CC\u0646 \u0648 \u0645\u06CC\u06A9\u0631\u0648\u0641\u0648\u0646)"),
                   Tr(L"Green dot when camera is active, orange dot when mic is active", L"\u0646\u0642\u0637\u0647 \u0633\u0628\u0632 \u0628\u0631\u0627\u06CC \u062F\u0648\u0631\u0628\u06CC\u0646 \u0648 \u0646\u0627\u0631\u0646\u062C\u06CC \u0628\u0631\u0627\u06CC \u0645\u06CC\u06A9\u0631\u0648\u0641\u0648\u0646"),
                   L"Indicators.PrivacyDots");
    } else if (g_activeTab == 3) {
        drawHeader(Tr(L"Optional macOS Floating Dock", L"\u062F\u0627\u06A9 \u0634\u0646\u0627\u0648\u0631 \u0645\u06A9 (\u0627\u062E\u062A\u06CC\u0627\u0631\u06CC)"),
                   Tr(L"A sleek Direct2D glass dock at the bottom of your screen — toggle ON or OFF anytime.",
                      L"\u062F\u0627\u06A9 \u0634\u06CC\u0634\u0647\u200C\u0627\u06CC \u0634\u0628\u06CC\u0647 \u0645\u06A9 \u062F\u0631 \u067E\u0627\u06CC\u06CC\u0646 \u0635\u0641\u062D\u0647 \u06A9\u0647 \u0647\u0631 \u0632\u0645\u0627\u0646 \u0628\u062E\u0648\u0627\u0647\u06CC\u062F \u062E\u0627\u0645\u0648\u0634 \u06CC\u0627 \u0631\u0648\u0634\u0646 \u0645\u06CC\u200C\u0634\u0648\u062F."));
        drawToggle(Tr(L"Enable Bottom macOS Dock", L"\u0641\u0639\u0627\u0644\u200C\u0633\u0627\u0632\u06CC \u062F\u0627\u06A9 \u0645\u06A9 \u067E\u0627\u06CC\u06CC\u0646 \u0635\u0641\u062D\u0647"),
                   Tr(L"Uses zero CPU/RAM when turned OFF. Right-click any dock icon to pin/unpin.", L"\u0648\u0642\u062A\u06CC \u062E\u0627\u0645\u0648\u0634 \u0628\u0627\u0634\u062F \u0647\u06CC\u0686 \u0645\u0635\u0631\u0641\u06CC \u0646\u062F\u0627\u0631\u062F. \u0628\u0627 \u06A9\u0644\u06CC\u06A9 \u0631\u0627\u0633\u062A \u0631\u0648\u06CC \u0622\u06CC\u06A9\u0648\u0646\u200C\u0647\u0627 \u067E\u06CC\u0646 \u06A9\u0646\u06CC\u062F."),
                   L"Notchly.DockEnabled");
        drawToggle(Tr(L"macOS Hover Magnification", L"\u0628\u0632\u0631\u06AF\u200C\u0646\u0645\u0627\u06CC\u06CC \u0641\u0646\u0631\u06CC \u0622\u06CC\u06A9\u0648\u0646\u200C\u0647\u0627"),
                   Tr(L"Smooth Apple wave zoom effect as your cursor glides across icons", L"\u0627\u0641\u06A9\u062A \u0645\u0648\u062C\u06CC \u0628\u0632\u0631\u06AF \u0634\u062F\u0646 \u0622\u06CC\u06A9\u0648\u0646\u200C\u0647\u0627 \u0632\u06CC\u0631 \u0645\u0648\u0633"),
                   L"Notchly.DockMagnify");
        drawToggle(Tr(L"Auto-Hide Dock Until Bottom Edge", L"\u0645\u062E\u0641\u06CC \u062E\u0648\u062F\u06A9\u0627\u0631 \u062F\u0627\u06A9"),
                   Tr(L"Slide dock off-screen until your cursor touches the bottom edge", L"\u062A\u0627 \u0632\u0645\u0627\u0646\u06CC \u06A9\u0647 \u0645\u0648\u0633 \u0628\u0647 \u067E\u0627\u06CC\u06CC\u0646 \u0635\u0641\u062D\u0647 \u0646\u0631\u0648\u062F \u0645\u062E\u0641\u06CC \u0628\u0645\u0627\u0646\u062F"),
                   L"Notchly.DockAutoHide");
        drawToggle(Tr(L"Hide Dock in Fullscreen Apps", L"\u0645\u062E\u0641\u06CC \u062F\u0631 \u0628\u0627\u0632\u06CC \u0648 \u062A\u0645\u0627\u0645\u200C\u0635\u0641\u062D\u0647"),
                   Tr(L"Automatically hide the dock while playing games or fullscreen videos", L"\u0645\u062E\u0641\u06CC \u0634\u062F\u0646 \u062E\u0648\u062F\u06A9\u0627\u0631 \u062F\u0631 \u0628\u0631\u0646\u0627\u0645\u0647\u200C\u0647\u0627\u06CC \u062A\u0645\u0627\u0645\u200C\u0635\u0641\u062D\u0647"),
                   L"Notchly.DockHideFullscreen");
        drawSlider(Tr(L"Dock Icon Size", L"\u0627\u0646\u062F\u0627\u0632\u0647 \u0622\u06CC\u06A9\u0648\u0646\u200C\u0647\u0627\u06CC \u062F\u0627\u06A9"), L"Notchly.DockIconSize", 34, 62, L" px");
        drawSlider(Tr(L"Dock Glass Opacity", L"\u0634\u0641\u0627\u0641\u06CC\u062A \u0634\u06CC\u0634\u0647 \u062F\u0627\u06A9"), L"Notchly.DockOpacity", 35, 100, L"%");
    } else if (g_activeTab == 4) {
        drawHeader(Tr(L"Language, Persian & Smart Copy", L"\u0632\u0628\u0627\u0646\u060C \u062A\u0642\u0648\u06CC\u0645 \u0634\u0645\u0633\u06CC \u0648 \u06A9\u067E\u06CC \u0647\u0648\u0634\u0645\u0646\u062F"),
                   Tr(L"Switch UI language between English, Persian (فارسی), and Fingilish + Shamsi calendar.",
                      L"\u062A\u063A\u06CC\u06CC\u0631 \u0632\u0628\u0627\u0646 \u0628\u0631\u0646\u0627\u0645\u0647\u060C \u062A\u0642\u0648\u06CC\u0645 \u0634\u0645\u0633\u06CC (\u062C\u0644\u0627\u0644\u06CC) \u0648 \u062A\u0628\u062F\u06CC\u0644 \u0647\u0648\u0634\u0645\u0646\u062F \u06A9\u0644\u06CC\u067E\u200C\u0628\u0648\u0631\u062F."));
        drawChoices(Tr(L"Interface Language", L"\u0632\u0628\u0627\u0646 \u0631\u0627\u0628\u0637 \u06A9\u0627\u0631\u0628\u0631\u06CC"), L"Modules.Language", {
            {L"en",        L"English"},
            {L"fa",        L"\u0641\u0627\u0631\u0633\u06CC"},
            {L"fingilish", L"Fingilish"},
            {L"auto",      L"Auto"}
        });
        drawToggle(Tr(L"Shamsi (Jalali) Calendar", L"\u062A\u0642\u0648\u06CC\u0645 \u0634\u0645\u0633\u06CC (\u062C\u0644\u0627\u0644\u06CC)"),
                   Tr(L"Display Solar Hijri months, weekdays, and grid inside the Calendar dashboard", L"\u0646\u0645\u0627\u06CC\u0634 \u0645\u0627\u0647\u200C\u0647\u0627 \u0648 \u062C\u062F\u0648\u0644 \u06A9\u0627\u0645\u0644 \u062A\u0642\u0648\u06CC\u0645 \u0634\u0645\u0633\u06CC \u062F\u0631 \u0627\u06CC\u0644\u0646\u062F"),
                   L"Notchly.ShamsiCalendar");
        drawToggle(Tr(L"Smart Copy Engine", L"\u0645\u0648\u062A\u0648\u0631 \u06A9\u067E\u06CC \u0647\u0648\u0634\u0645\u0646\u062F (Smart Copy)"),
                   Tr(L"Auto-detect Gregorian<->Shamsi dates, math equations, HEX colors & URLs when copied", L"\u062A\u0634\u062E\u06CC\u0635 \u062E\u0648\u062F\u06A9\u0627\u0631 \u062A\u0627\u0631\u06CC\u062E \u0634\u0645\u0633\u06CC/\u0645\u06CC\u0644\u0627\u062F\u06CC\u060C \u0645\u062D\u0627\u0633\u0628\u0627\u062A \u0631\u06CC\u0627\u0636\u06CC \u0648 \u06A9\u062F \u0631\u0646\u06AF"),
                   L"Notchly.SmartCopy");
        drawToggle(Tr(L"Show Seconds on Clock", L"\u0646\u0645\u0627\u06CC\u0634 \u062B\u0627\u0646\u06CC\u0647 \u062F\u0631 \u0633\u0627\u0639\u062A"),
                   Tr(L"Include seconds in the Idle clock view", L"\u0646\u0645\u0627\u06CC\u0634 \u062B\u0627\u0646\u06CC\u0647\u200C\u0634\u0645\u0627\u0631 \u0631\u0648\u06CC \u0633\u0627\u0639\u062A \u0627\u06CC\u0644\u0646\u062F"),
                   L"Modules.ShowSeconds");
    } else if (g_activeTab == 5) {
        drawHeader(Tr(L"System, Updates & About", L"\u0633\u06CC\u0633\u062A\u0645\u060C \u0622\u067E\u062F\u06CC\u062A \u0648 \u062F\u0631\u0628\u0627\u0631\u0647"),
                   Tr(L"Notchly v2.0.0 — Pure Native C++ / Direct2D Engine (MIT License).",
                      L"Notchly v2.0.0 — \u0645\u0648\u062A\u0648\u0631 \u0646\u06CC\u062A\u06CC\u0648 C++ / Direct2D (\u0644\u0627\u06CC\u0633\u0646\u0633 MIT)."));
        drawToggle(Tr(L"Launch at Windows Startup", L"\u0627\u062C\u0631\u0627\u06CC \u062E\u0648\u062F\u06A9\u0627\u0631 \u0628\u0627 \u0648\u06CC\u0646\u062F\u0648\u0632"),
                   Tr(L"Start Notchly automatically whenever you sign in", L"\u0627\u062C\u0631\u0627\u06CC \u062E\u0648\u062F\u06A9\u0627\u0631 \u067E\u0633 \u0627\u0632 \u0631\u0648\u0634\u0646 \u0634\u062F\u0646 \u0633\u06CC\u0633\u062A\u0645"),
                   L"Notchly.LaunchAtStartup", true);
        drawToggle(Tr(L"Auto-Check GitHub Updates", L"\u0628\u0631\u0631\u0633\u06CC \u062E\u0648\u062F\u06A9\u0627\u0631 \u0622\u067E\u062F\u06CC\u062A\u200C\u0647\u0627"),
                   Tr(L"Check AmirAbbas8585/Notchly releases silently on launch", L"\u0686\u06A9 \u06A9\u0631\u062F\u0646 \u062E\u0648\u062F\u06A9\u0627\u0631 \u0646\u0633\u062E\u0647\u200C\u0647\u0627\u06CC \u062C\u062F\u06CC\u062F \u062F\u0631 \u06AF\u06CC\u062A\u200C\u0647\u0627\u0628"),
                   L"Notchly.AutoCheckUpdates");
        drawActionBtn(Tr(L"Check for Updates Now", L"\u0628\u0631\u0631\u0633\u06CC \u0622\u067E\u062F\u06CC\u062A \u0627\u0644\u0627\u0646"), L"check_update", true);
        drawActionBtn(Tr(L"Open Quick Notes File", L"\u0628\u0627\u0632 \u06A9\u0631\u062F\u0646 \u0641\u0627\u06CC\u0644 \u06CC\u0627\u062F\u062F\u0627\u0634\u062A\u200C\u0647\u0627"), L"open_notes");
        drawActionBtn(Tr(L"Open Settings Folder (%APPDATA%\\Notchly)", L"\u0628\u0627\u0632 \u06A9\u0631\u062F\u0646 \u067E\u0648\u0634\u0647 \u062A\u0646\u0638\u06CC\u0645\u0627\u062A"), L"open_folder");
        drawActionBtn(Tr(L"Open GitHub Repository", L"\u0635\u0641\u062D\u0647 \u06AF\u06CC\u062A\u200C\u0647\u0627\u0628 Notchly"), L"open_github");
    }

    const float totalContentH = (y + g_scrollY) + 24.0f;
    g_maxScrollY = std::max(0.0f, totalContentH - H);
    g_scrollY = std::clamp(g_scrollY, 0.0f, g_maxScrollY);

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
            if (g_sRt) {
                g_sRt->Resize(D2D1::SizeU(LOWORD(lp), HIWORD(lp)));
            }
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
                        }
                        NotchlyStore::SaveSettings();
                        NotchlyApp_ApplyAllSettings();
                    } else if (h.kind == 6) {
                        if (h.key == L"check_update") NotchlyApp_CheckForUpdatesAsync(false);
                        else if (h.key == L"open_notes") NotchlyNotes_OpenQuickAddDialog(hwnd);
                        else if (h.key == L"open_folder") ShellExecuteW(hwnd, L"open", NotchlyStore::GetStorageDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                        else if (h.key == L"open_github") ShellExecuteW(hwnd, L"open", L"https://github.com/AmirAbbas8585/Notchly", nullptr, nullptr, SW_SHOWNORMAL);
                    }
                    InvalidateRect(hwnd, nullptr, FALSE);
                    break;
                }
            }
            return 0;
        }
        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            g_scrollY = std::clamp(g_scrollY - (delta > 0 ? 44.0f : -44.0f), 0.0f, g_maxScrollY);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_SETTINGS_SELECT_TAB:
            g_activeTab = std::clamp((int)wp, 0, 5);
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
                                    DWRITE_FONT_STRETCH_NORMAL, 20.0f, L"en-us", &g_fTitle);
        g_sDwrite->CreateTextFormat(L"Segoe UI Variable", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                    DWRITE_FONT_STRETCH_NORMAL, 15.0f, L"en-us", &g_fSection);
        g_sDwrite->CreateTextFormat(L"Segoe UI Variable", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                    DWRITE_FONT_STRETCH_NORMAL, 13.5f, L"en-us", &g_fBody);
        g_sDwrite->CreateTextFormat(L"Segoe UI Variable", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                    DWRITE_FONT_STRETCH_NORMAL, 11.5f, L"en-us", &g_fSmall);
        g_sDwrite->CreateTextFormat(L"Segoe UI Variable", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                    DWRITE_FONT_STRETCH_NORMAL, 12.5f, L"en-us", &g_fCenter);
        if (g_fCenter) {
            g_fCenter->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            g_fCenter->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }

    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = SettingsWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kSettingsClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(101));
    RegisterClassExW(&wc);

    int savedW = std::clamp(Wh_GetIntValue(L"SettingsWinW", 840), 680, 1280);
    int savedH = std::clamp(Wh_GetIntValue(L"SettingsWinH", 600), 480, 960);
    int sx = (GetSystemMetrics(SM_CXSCREEN) - savedW) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - savedH) / 2;

    g_activeTab = std::clamp(initialTab, 0, 5);
    g_scrollY = 0.0f;

    HWND hwnd = CreateWindowExW(
        0, kSettingsClass, L"Notchly Studio — Settings",
        WS_OVERLAPPEDWINDOW,
        sx, sy, savedW, savedH, nullptr, nullptr, wc.hInstance, nullptr);

    // Enable Win11 Dark Titlebar & Rounded Corners
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark, sizeof(dark));
    int corner = 2 /*DWMWCP_ROUND*/;
    DwmSetWindowAttribute(hwnd, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &corner, sizeof(corner));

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
    g_fSection.Reset();
    g_fBody.Reset();
    g_fSmall.Reset();
    g_fCenter.Reset();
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
