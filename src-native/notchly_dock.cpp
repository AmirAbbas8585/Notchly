// ============================================================================
// Notchly v2.0 - Optional Native Direct2D + DWM Acrylic Floating macOS Dock
// Clean-room MIT implementation inspired by macOS Dock & Mac Island Dock UX.
// Completely toggleable ON/OFF at runtime with zero overhead when disabled.
// ============================================================================
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <psapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "wh_shim.h"
#include "notchly_ext.h"

using Microsoft::WRL::ComPtr;

namespace {

constexpr wchar_t kDockClassName[] = L"Notchly.MacDock.v2";
constexpr UINT WM_DOCK_RELOAD = WM_APP + 0x510;
constexpr UINT WM_DOCK_STOP = WM_APP + 0x511;

struct DockAppItem {
    std::wstring id;        // lowercase exe path
    std::wstring exePath;
    std::wstring label;
    bool pinned = false;
    bool running = false;
    bool active = false;
    HWND primaryHwnd = nullptr;
    float animScale = 1.0f;
    float animLift = 0.0f;
    float centerX = 0.0f;
    float drawSize = 46.0f;
};

struct DockConfig {
    bool enabled = false;
    bool autoHide = false;
    bool hideFullscreen = true;
    bool magnify = true;
    int iconSize = 46;
    int opacity = 86;
    std::wstring skin = L"none";
};

std::atomic<bool> g_dockRunning{false};
std::atomic<bool> g_dockStopRequested{false};
std::thread g_dockThread;
std::mutex g_dockMtx;
HWND g_dockHwnd = nullptr;
DockConfig g_dockCfg;

// D2D & WIC resources (owned exclusively by dock thread)
ComPtr<ID2D1Factory> g_d2dFactory;
ComPtr<IDWriteFactory> g_dwriteFactory;
ComPtr<IWICImagingFactory> g_wicFactory;
ComPtr<ID2D1DCRenderTarget> g_dcTarget;
ComPtr<IDWriteTextFormat> g_tooltipFormat;

HDC g_memDc = nullptr;
HBITMAP g_dib = nullptr;
HBITMAP g_oldBmp = nullptr;
void* g_dibBits = nullptr;
int g_bufW = 0;
int g_bufH = 0;

std::vector<std::wstring> g_pinnedPaths;
std::vector<DockAppItem> g_items;
std::unordered_map<std::wstring, ComPtr<ID2D1Bitmap>> g_iconCache;

bool g_mouseInside = false;
POINT g_mouseLocal = {-1000, -1000};
int g_hoveredIdx = -1;
float g_hideOffset = 0.0f;  // 0 = fully visible, 1 = slid off-screen
int g_dockWidth = 420;
int g_dockHeight = 96;
int g_dockLeft = 0;
int g_dockTop = 0;
int g_monLeft = 0;
int g_monTop = 0;
int g_monW = 1920;
int g_monH = 1080;

DockConfig ReadDockConfig() {
    DockConfig c;
    c.enabled = NotchlyStore::GetInt(L"Notchly.DockEnabled", 0) != 0;
    c.autoHide = NotchlyStore::GetInt(L"Notchly.DockAutoHide", 0) != 0;
    c.hideFullscreen = NotchlyStore::GetInt(L"Notchly.DockHideFullscreen", 1) != 0;
    c.magnify = NotchlyStore::GetInt(L"Notchly.DockMagnify", 1) != 0;
    c.iconSize = std::clamp(NotchlyStore::GetInt(L"Notchly.DockIconSize", 46), 34, 62);
    c.opacity = std::clamp(NotchlyStore::GetInt(L"Notchly.DockOpacity", 86), 35, 100);
    c.skin = NotchlyStore::GetString(L"Notchly.Skin", L"none");
    return c;
}

std::wstring ToLowerW(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(), towlower);
    return s;
}

std::wstring BaseNameNoExt(const std::wstring& path) {
    size_t sl = path.find_last_of(L"\\/");
    std::wstring name = (sl == std::wstring::npos) ? path : path.substr(sl + 1);
    size_t dot = name.rfind(L'.');
    if (dot != std::wstring::npos) name.resize(dot);
    if (!name.empty()) name[0] = (wchar_t)towupper(name[0]);
    return name;
}

void LoadPinnedApps() {
    g_pinnedPaths.clear();
    std::wstring file = NotchlyStore::GetStorageDir() + L"\\dock_pins.txt";
    std::ifstream ifs(file, std::ios::binary);
    if (ifs.is_open()) {
        std::string line;
        while (std::getline(ifs, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            std::wstring wp = NotchlyStore::Utf8ToWide(line);
            if (!wp.empty() && GetFileAttributesW(wp.c_str()) != INVALID_FILE_ATTRIBUTES) {
                g_pinnedPaths.push_back(wp);
            }
        }
    }
    if (g_pinnedPaths.empty()) {
        // Curated sensible default pinned Windows apps
        const wchar_t* candidates[] = {
            L"C:\\Windows\\explorer.exe",
            L"C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe",
            L"C:\\Program Files (x86)\\Microsoft\\Edge\\Application\\msedge.exe",
            L"C:\\Windows\\System32\\WindowsPowerShell\\v1.0\\powershell.exe",
            L"C:\\Windows\\System32\\notepad.exe",
        };
        for (const wchar_t* c : candidates) {
            if (GetFileAttributesW(c) != INVALID_FILE_ATTRIBUTES) {
                g_pinnedPaths.push_back(c);
            }
        }
    }
}

void SavePinnedApps() {
    std::wstring file = NotchlyStore::GetStorageDir() + L"\\dock_pins.txt";
    std::ofstream ofs(file, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return;
    for (const auto& p : g_pinnedPaths) {
        ofs << NotchlyStore::WideToUtf8(p) << "\n";
    }
}

bool IsFullscreenForeground() {
    QUERY_USER_NOTIFICATION_STATE qns{};
    if (SUCCEEDED(SHQueryUserNotificationState(&qns))) {
        if (qns == QUNS_RUNNING_D3D_FULL_SCREEN || qns == QUNS_PRESENTATION_MODE) {
            return true;
        }
    }
    HWND fg = GetForegroundWindow();
    if (!fg || fg == g_dockHwnd || fg == NotchlyIsland_GetHwnd()) return false;
    wchar_t cls[64] = {};
    GetClassNameW(fg, cls, ARRAYSIZE(cls));
    if (wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0 ||
        wcscmp(cls, L"Shell_TrayWnd") == 0) return false;

    // A normal maximized desktop window (even when taskbar is auto-hidden) has WS_THICKFRAME / WS_CAPTION
    LONG_PTR style = GetWindowLongPtrW(fg, GWL_STYLE);
    if ((style & WS_CAPTION) == WS_CAPTION || IsZoomed(fg)) {
        // Only treat maximized browser/player as fullscreen if it explicitly dropped borders/caption (F11 / video fullscreen)
        if ((style & WS_THICKFRAME) != 0 || (style & WS_SYSMENU) != 0) {
            // Check exact client rect == monitor rect (F11 fullscreen covers 100% including 0-border)
            RECT crc{};
            GetClientRect(fg, &crc);
            HMONITOR mon = MonitorFromWindow(fg, MONITOR_DEFAULTTOPRIMARY);
            MONITORINFO mi{sizeof(mi)};
            if (GetMonitorInfoW(mon, &mi)) {
                int mw = mi.rcMonitor.right - mi.rcMonitor.left;
                int mh = mi.rcMonitor.bottom - mi.rcMonitor.top;
                // Normal maximized window has non-client frame or slightly shorter client area
                if (crc.right < mw || crc.bottom < mh) return false;
                if ((style & WS_CAPTION) == WS_CAPTION) return false;
            }
        }
    }

    RECT rc{};
    if (!GetWindowRect(fg, &rc)) return false;
    HMONITOR mon = MonitorFromWindow(fg, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    if (!GetMonitorInfoW(mon, &mi)) return false;
    return rc.left <= mi.rcMonitor.left && rc.top <= mi.rcMonitor.top &&
           rc.right >= mi.rcMonitor.right && rc.bottom >= mi.rcMonitor.bottom &&
           (style & WS_CAPTION) == 0;
}

bool IsAltTabWindow(HWND hwnd) {
    if (!IsWindowVisible(hwnd)) return false;
    if (hwnd == g_dockHwnd || hwnd == NotchlyIsland_GetHwnd()) return false;
    LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if (ex & WS_EX_TOOLWINDOW) return false;
    if (GetWindow(hwnd, GW_OWNER) != nullptr && !(ex & WS_EX_APPWINDOW)) return false;
    int cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0) {
        return false;
    }
    wchar_t title[128] = {};
    if (GetWindowTextW(hwnd, title, ARRAYSIZE(title)) <= 0) return false;
    return true;
}

std::wstring GetExePathForHwnd(HWND hwnd) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (!pid) return {};
    HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hp) return {};
    wchar_t buf[MAX_PATH] = {};
    DWORD sz = MAX_PATH;
    std::wstring out;
    if (QueryFullProcessImageNameW(hp, 0, buf, &sz)) out = buf;
    CloseHandle(hp);
    return out;
}

void RefreshDockItems() {
    std::vector<DockAppItem> next;
    std::unordered_map<std::wstring, size_t> idToIndex;

    // 1. Pinned items first
    for (const auto& p : g_pinnedPaths) {
        std::wstring id = ToLowerW(p);
        if (idToIndex.count(id)) continue;
        DockAppItem item;
        item.id = id;
        item.exePath = p;
        item.label = BaseNameNoExt(p);
        item.pinned = true;
        idToIndex[id] = next.size();
        next.push_back(std::move(item));
    }

    // 2. Running top-level windows
    struct EnumCtx {
        std::vector<DockAppItem>* items;
        std::unordered_map<std::wstring, size_t>* map;
        HWND fg;
    } ctx{&next, &idToIndex, GetForegroundWindow()};

    EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
        auto* c = reinterpret_cast<EnumCtx*>(lp);
        if (!IsAltTabWindow(hwnd)) return TRUE;
        std::wstring exe = GetExePathForHwnd(hwnd);
        if (exe.empty()) return TRUE;
        std::wstring id = ToLowerW(exe);
        // Ignore Notchly itself & ApplicationFrameHost placeholders without icon
        if (id.find(L"notchly.exe") != std::wstring::npos) return TRUE;
        auto it = c->map->find(id);
        if (it != c->map->end()) {
            auto& item = (*c->items)[it->second];
            item.running = true;
            if (!item.primaryHwnd || hwnd == c->fg) item.primaryHwnd = hwnd;
            if (hwnd == c->fg) item.active = true;
        } else if (c->items->size() < 18) {
            DockAppItem item;
            item.id = id;
            item.exePath = exe;
            item.label = BaseNameNoExt(exe);
            item.running = true;
            item.active = (hwnd == c->fg);
            item.primaryHwnd = hwnd;
            (*c->map)[id] = c->items->size();
            c->items->push_back(std::move(item));
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));

    // Preserve animation state from previous items
    for (auto& ni : next) {
        for (const auto& oi : g_items) {
            if (oi.id == ni.id) {
                ni.animScale = oi.animScale;
                ni.animLift = oi.animLift;
                break;
            }
        }
    }
    g_items = std::move(next);
}

ComPtr<ID2D1Bitmap> GetOrLoadIconBitmap(const DockAppItem& item) {
    auto it = g_iconCache.find(item.id);
    if (it != g_iconCache.end()) return it->second;
    if (!g_wicFactory || !g_dcTarget) return nullptr;

    HICON hIcon = nullptr;
    if (item.primaryHwnd && IsWindow(item.primaryHwnd)) {
        hIcon = (HICON)SendMessageW(item.primaryHwnd, WM_GETICON, ICON_BIG, 0);
        if (!hIcon) hIcon = (HICON)GetClassLongPtrW(item.primaryHwnd, GCLP_HICON);
        if (hIcon) hIcon = CopyIcon(hIcon);
    }
    if (!hIcon) {
        SHFILEINFOW sfi{};
        if (SHGetFileInfoW(item.exePath.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON)) {
            hIcon = sfi.hIcon;
        }
    }
    if (!hIcon) return nullptr;

    ComPtr<IWICBitmap> wicBmp;
    ComPtr<ID2D1Bitmap> d2dBmp;
    if (SUCCEEDED(g_wicFactory->CreateBitmapFromHICON(hIcon, &wicBmp))) {
        ComPtr<IWICFormatConverter> conv;
        if (SUCCEEDED(g_wicFactory->CreateFormatConverter(&conv))) {
            if (SUCCEEDED(conv->Initialize(wicBmp.Get(), GUID_WICPixelFormat32bppPBGRA,
                                           WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
                g_dcTarget->CreateBitmapFromWicBitmap(conv.Get(), nullptr, &d2dBmp);
            }
        }
    }
    DestroyIcon(hIcon);
    if (d2dBmp) g_iconCache[item.id] = d2dBmp;
    return d2dBmp;
}

void EnsureBackbuffer(int w, int h) {
    if (w == g_bufW && h == g_bufH && g_memDc && g_dib) return;
    if (g_memDc) {
        SelectObject(g_memDc, g_oldBmp);
        DeleteObject(g_dib);
        DeleteDC(g_memDc);
        g_memDc = nullptr;
        g_dib = nullptr;
        g_oldBmp = nullptr;
    }
    HDC screen = GetDC(nullptr);
    g_memDc = CreateCompatibleDC(screen);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h; // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    g_dib = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &g_dibBits, nullptr, 0);
    g_oldBmp = (HBITMAP)SelectObject(g_memDc, g_dib);
    ReleaseDC(nullptr, screen);
    g_bufW = w;
    g_bufH = h;
}

D2D1_COLOR_F SkinAccentColor(const std::wstring& skin) {
    if (skin == L"nebula")    return D2D1::ColorF(0.68f, 0.36f, 0.98f, 1.0f);
    if (skin == L"venom")     return D2D1::ColorF(0.18f, 0.88f, 0.42f, 1.0f);
    if (skin == L"water")     return D2D1::ColorF(0.16f, 0.72f, 0.98f, 1.0f);
    if (skin == L"lava")      return D2D1::ColorF(0.98f, 0.34f, 0.14f, 1.0f);
    if (skin == L"ice")       return D2D1::ColorF(0.54f, 0.88f, 1.0f, 1.0f);
    if (skin == L"cyber")     return D2D1::ColorF(0.98f, 0.18f, 0.68f, 1.0f);
    if (skin == L"ember")     return D2D1::ColorF(0.98f, 0.58f, 0.12f, 1.0f);
    if (skin == L"reactor")   return D2D1::ColorF(0.10f, 0.95f, 0.85f, 1.0f);
    if (skin == L"crimson")   return D2D1::ColorF(0.94f, 0.18f, 0.28f, 1.0f);
    if (skin == L"aurora")    return D2D1::ColorF(0.24f, 0.92f, 0.72f, 1.0f);
    if (skin == L"neonpulse") return D2D1::ColorF(0.45f, 0.48f, 1.0f, 1.0f);
    return D2D1::ColorF(0.30f, 0.78f, 0.96f, 1.0f);
}

void UpdateDockLayoutAndRender(float dt) {
    if (!g_dockHwnd || !g_dcTarget) return;

    // Monitor bounds (primary monitor work area / full monitor)
    HMONITOR mon = MonitorFromWindow(g_dockHwnd, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    if (GetMonitorInfoW(mon, &mi)) {
        g_monLeft = mi.rcMonitor.left;
        g_monTop = mi.rcMonitor.top;
        g_monW = mi.rcMonitor.right - mi.rcMonitor.left;
        g_monH = mi.rcMonitor.bottom - mi.rcMonitor.top;
    }

    // Check cursor position globally for auto-hide wake & smooth hover
    POINT cur{};
    GetCursorPos(&cur);
    g_mouseLocal.x = cur.x - g_dockLeft;
    g_mouseLocal.y = cur.y - g_dockTop;
    bool nearBottomEdge = (cur.y >= g_monTop + g_monH - 12 &&
                           cur.x >= g_dockLeft - 40 && cur.x <= g_dockLeft + g_dockWidth + 40);
    bool overDock = (g_mouseLocal.x >= 0 && g_mouseLocal.x <= g_dockWidth &&
                     g_mouseLocal.y >= 16 && g_mouseLocal.y <= g_dockHeight);
    g_mouseInside = overDock;

    bool shouldHide = (g_dockCfg.hideFullscreen && IsFullscreenForeground()) ||
                      (g_dockCfg.autoHide && !overDock && !nearBottomEdge);
    float targetHide = shouldHide ? 1.0f : 0.0f;
    g_hideOffset += (targetHide - g_hideOffset) * std::min(1.0f, dt * 11.0f);
    if (std::fabs(g_hideOffset - targetHide) < 0.002f) g_hideOffset = targetHide;

    int count = (int)g_items.size();
    if (count == 0) return;

    float baseIcon = (float)g_dockCfg.iconSize;
    float padX = 18.0f;
    float gap = 10.0f;
    float maxMag = g_dockCfg.magnify ? 1.46f : 1.0f;

    // Update per-item magnification smoothly
    g_hoveredIdx = -1;
    float totalIconsW = 0.0f;
    for (int i = 0; i < count; ++i) {
        float targetScale = 1.0f;
        float targetLift = 0.0f;
        if (overDock && g_hideOffset < 0.2f) {
            float dist = std::fabs((float)g_mouseLocal.x - g_items[i].centerX);
            float sigma = baseIcon * 1.45f;
            float gauss = std::exp(-(dist * dist) / (2.0f * sigma * sigma));
            targetScale = 1.0f + (maxMag - 1.0f) * gauss;
            targetLift = 11.0f * gauss;
            if (dist < (baseIcon * g_items[i].animScale) * 0.55f) {
                g_hoveredIdx = i;
            }
        }
        float k = std::min(1.0f, dt * 16.0f);
        g_items[i].animScale += (targetScale - g_items[i].animScale) * k;
        g_items[i].animLift += (targetLift - g_items[i].animLift) * k;
        g_items[i].drawSize = baseIcon * g_items[i].animScale;
        totalIconsW += g_items[i].drawSize + (i > 0 ? gap : 0.0f);
    }

    int pillW = (int)std::ceil(totalIconsW + padX * 2.0f);
    int winW = std::min(g_monW - 24, std::max(pillW + 48, 260));
    int winH = (int)std::ceil(baseIcon * maxMag) + 64;
    g_dockWidth = winW;
    g_dockHeight = winH;

    // Position centered at bottom of screen (just above bottom edge; offset by taskbar if visible? Let's float cleanly 10px above workarea bottom!)
    int bottomAnchor = mi.rcWork.bottom - 8;
    // If Windows taskbar is auto-hidden or user puts dock at bottom, float cleanly
    int baseTop = bottomAnchor - winH;
    int slidePx = (int)std::lround(g_hideOffset * (winH + 24));
    g_dockLeft = g_monLeft + (g_monW - winW) / 2;
    g_dockTop = baseTop + slidePx;

    EnsureBackbuffer(winW, winH);
    RECT bindRc{0, 0, winW, winH};
    if (FAILED(g_dcTarget->BindDC(g_memDc, &bindRc))) return;

    g_dcTarget->BeginDraw();
    g_dcTarget->Clear(D2D1::ColorF(0, 0, 0, 0));

    float pillHeight = baseIcon + 18.0f;
    float pillLeft = (winW - pillW) * 0.5f;
    float pillTop = (float)winH - pillHeight - 10.0f;
    D2D1_ROUNDED_RECT pillRR = D2D1::RoundedRect(
        D2D1::RectF(pillLeft, pillTop, pillLeft + pillW, pillTop + pillHeight),
        20.0f, 20.0f);

    float alpha = (float)g_dockCfg.opacity / 100.0f;
    D2D1_COLOR_F accent = SkinAccentColor(g_dockCfg.skin);

    // 1. Soft outer drop shadow
    for (int s = 3; s >= 1; --s) {
        ComPtr<ID2D1SolidColorBrush> shBrush;
        g_dcTarget->CreateSolidColorBrush(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.10f * alpha), &shBrush);
        D2D1_ROUNDED_RECT sr = D2D1::RoundedRect(
            D2D1::RectF(pillLeft - s * 1.5f, pillTop + s * 1.5f,
                        pillLeft + pillW + s * 1.5f, pillTop + pillHeight + s * 2.5f),
            21.0f, 21.0f);
        g_dcTarget->FillRoundedRectangle(sr, shBrush.Get());
    }

    // 2. Frosted dark macOS glass pill gradient
    D2D1_GRADIENT_STOP stops[2] = {
        {0.0f, D2D1::ColorF(0.11f, 0.12f, 0.16f, 0.86f * alpha)},
        {1.0f, D2D1::ColorF(0.05f, 0.06f, 0.09f, 0.94f * alpha)}
    };
    ComPtr<ID2D1GradientStopCollection> stopCol;
    ComPtr<ID2D1LinearGradientBrush> bgBrush;
    g_dcTarget->CreateGradientStopCollection(stops, 2, &stopCol);
    g_dcTarget->CreateLinearGradientBrush(
        D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, pillTop), D2D1::Point2F(0, pillTop + pillHeight)),
        stopCol.Get(), &bgBrush);
    g_dcTarget->FillRoundedRectangle(pillRR, bgBrush.Get());

    // 3. Subtle skin-tinted top sheen + crisp glass border
    ComPtr<ID2D1SolidColorBrush> borderBrush;
    g_dcTarget->CreateSolidColorBrush(
        D2D1::ColorF(
            0.65f + accent.r * 0.35f,
            0.68f + accent.g * 0.32f,
            0.75f + accent.b * 0.25f,
            0.26f),
        &borderBrush);
    g_dcTarget->DrawRoundedRectangle(pillRR, borderBrush.Get(), 1.15f);

    // 4. Draw app icons + macOS active dot + hover tooltip
    float x = pillLeft + padX;
    for (int i = 0; i < count; ++i) {
        auto& item = g_items[i];
        float sz = item.drawSize;
        item.centerX = x + sz * 0.5f;
        float iconY = (pillTop + pillHeight - 10.0f) - sz - item.animLift;

        // Soft icon reflection tile behind hovered icon
        if (i == g_hoveredIdx) {
            ComPtr<ID2D1SolidColorBrush> glow;
            g_dcTarget->CreateSolidColorBrush(D2D1::ColorF(accent.r, accent.g, accent.b, 0.22f), &glow);
            g_dcTarget->FillRoundedRectangle(
                D2D1::RoundedRect(D2D1::RectF(x - 3, iconY - 3, x + sz + 3, iconY + sz + 3), 12.0f, 12.0f),
                glow.Get());
        }

        ComPtr<ID2D1Bitmap> bmp = GetOrLoadIconBitmap(item);
        if (bmp) {
            g_dcTarget->DrawBitmap(bmp.Get(), D2D1::RectF(x, iconY, x + sz, iconY + sz),
                                   1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        } else {
            ComPtr<ID2D1SolidColorBrush> fb;
            g_dcTarget->CreateSolidColorBrush(D2D1::ColorF(0.32f, 0.36f, 0.48f, 0.9f), &fb);
            g_dcTarget->FillRoundedRectangle(
                D2D1::RoundedRect(D2D1::RectF(x + 2, iconY + 2, x + sz - 2, iconY + sz - 2), 10.0f, 10.0f),
                fb.Get());
        }

        // Running indicator dot underneath icon
        if (item.running) {
            ComPtr<ID2D1SolidColorBrush> dotBrush;
            g_dcTarget->CreateSolidColorBrush(
                item.active ? accent : D2D1::ColorF(0.88f, 0.90f, 0.95f, 0.80f),
                &dotBrush);
            float r = item.active ? 2.6f : 2.0f;
            g_dcTarget->FillEllipse(
                D2D1::Ellipse(D2D1::Point2F(item.centerX, pillTop + pillHeight - 5.0f), r, r),
                dotBrush.Get());
        }

        x += sz + gap;
    }

    // 5. Floating macOS Tooltip pill above hovered icon
    if (g_hoveredIdx >= 0 && g_hoveredIdx < count && g_tooltipFormat) {
        const auto& hov = g_items[g_hoveredIdx];
        float tipW = std::clamp((float)hov.label.size() * 7.8f + 22.0f, 54.0f, 170.0f);
        float tipH = 24.0f;
        float tipX = std::clamp(hov.centerX - tipW * 0.5f, 8.0f, (float)winW - tipW - 8.0f);
        float tipY = 4.0f;
        D2D1_ROUNDED_RECT tipRR = D2D1::RoundedRect(
            D2D1::RectF(tipX, tipY, tipX + tipW, tipY + tipH), 8.0f, 8.0f);
        ComPtr<ID2D1SolidColorBrush> tipBg, tipBorder, tipTxt;
        g_dcTarget->CreateSolidColorBrush(D2D1::ColorF(0.08f, 0.09f, 0.13f, 0.92f), &tipBg);
        g_dcTarget->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 0.18f), &tipBorder);
        g_dcTarget->CreateSolidColorBrush(D2D1::ColorF(0.96f, 0.97f, 1.0f, 0.98f), &tipTxt);
        g_dcTarget->FillRoundedRectangle(tipRR, tipBg.Get());
        g_dcTarget->DrawRoundedRectangle(tipRR, tipBorder.Get(), 1.0f);
        g_dcTarget->DrawTextW(hov.label.c_str(), (UINT32)hov.label.size(), g_tooltipFormat.Get(),
                              D2D1::RectF(tipX + 6, tipY + 2, tipX + tipW - 6, tipY + tipH - 2),
                              tipTxt.Get());
    }

    g_dcTarget->EndDraw();

    POINT ptSrc{0, 0};
    POINT ptDst{g_dockLeft, g_dockTop};
    SIZE szWnd{winW, winH};
    BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_dockHwnd, nullptr, &ptDst, &szWnd, g_memDc, &ptSrc, 0, &bf, ULW_ALPHA);
}

void ActivateDockItem(int idx) {
    if (idx < 0 || idx >= (int)g_items.size()) return;
    const auto& item = g_items[idx];
    if (item.running && item.primaryHwnd && IsWindow(item.primaryHwnd)) {
        if (IsIconic(item.primaryHwnd)) {
            ShowWindow(item.primaryHwnd, SW_RESTORE);
            SetForegroundWindow(item.primaryHwnd);
        } else if (GetForegroundWindow() == item.primaryHwnd) {
            ShowWindow(item.primaryHwnd, SW_MINIMIZE);
        } else {
            SetForegroundWindow(item.primaryHwnd);
        }
    } else {
        ShellExecuteW(nullptr, L"open", item.exePath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

void ShowDockContextMenu(HWND hwnd, int idx) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    if (idx >= 0 && idx < (int)g_items.size()) {
        const auto& item = g_items[idx];
        AppendMenuW(menu, MF_STRING, 1, item.pinned ? L"Unpin from Dock" : L"Pin to Dock");
        AppendMenuW(menu, MF_STRING, 2, L"Open New Window");
        if (item.running && item.primaryHwnd) {
            AppendMenuW(menu, MF_STRING, 3, L"Close Window");
        }
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    }
    AppendMenuW(menu, MF_STRING, 10, L"Notchly Settings Studio...");
    AppendMenuW(menu, MF_STRING, 11, L"Disable macOS Dock");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
    DestroyMenu(menu);

    if (cmd == 1 && idx >= 0 && idx < (int)g_items.size()) {
        std::wstring targetId = g_items[idx].id;
        std::wstring targetPath = g_items[idx].exePath;
        auto it = std::find_if(g_pinnedPaths.begin(), g_pinnedPaths.end(),
                               [&](const std::wstring& p) { return ToLowerW(p) == targetId; });
        if (it != g_pinnedPaths.end()) g_pinnedPaths.erase(it);
        else g_pinnedPaths.push_back(targetPath);
        SavePinnedApps();
        RefreshDockItems();
    } else if (cmd == 2 && idx >= 0 && idx < (int)g_items.size()) {
        ShellExecuteW(nullptr, L"open", g_items[idx].exePath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    } else if (cmd == 3 && idx >= 0 && idx < (int)g_items.size() && g_items[idx].primaryHwnd) {
        PostMessageW(g_items[idx].primaryHwnd, WM_CLOSE, 0, 0);
    } else if (cmd == 10) {
        NotchlySettings_Open(3);
    } else if (cmd == 11) {
        NotchlyStore::SetInt(L"Notchly.DockEnabled", 0);
        NotchlyStore::SaveSettings();
        NotchlyApp_ApplyAllSettings();
    }
}

LRESULT CALLBACK DockWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_LBUTTONUP:
            if (g_hoveredIdx >= 0) ActivateDockItem(g_hoveredIdx);
            return 0;
        case WM_RBUTTONUP:
            ShowDockContextMenu(hwnd, g_hoveredIdx);
            return 0;
        case WM_DOCK_RELOAD:
            g_dockCfg = ReadDockConfig();
            RefreshDockItems();
            return 0;
        case WM_DOCK_STOP:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void DockThreadMain() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, g_d2dFactory.GetAddressOf());
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                        reinterpret_cast<IUnknown**>(g_dwriteFactory.GetAddressOf()));
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                     IID_PPV_ARGS(&g_wicFactory));

    if (g_d2dFactory) {
        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.0f, 96.0f);
        g_d2dFactory->CreateDCRenderTarget(&props, &g_dcTarget);
    }
    if (g_dwriteFactory) {
        g_dwriteFactory->CreateTextFormat(L"Segoe UI Variable", nullptr,
                                          DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                          DWRITE_FONT_STRETCH_NORMAL, 12.0f, L"en-us", &g_tooltipFormat);
        if (g_tooltipFormat) {
            g_tooltipFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            g_tooltipFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }

    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = DockWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kDockClassName;
    wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        kDockClassName, L"Notchly Dock", WS_POPUP,
        0, 0, 420, 96, nullptr, nullptr, wc.hInstance, nullptr);
    {
        std::lock_guard<std::mutex> lock(g_dockMtx);
        g_dockHwnd = hwnd;
    }

    g_dockCfg = ReadDockConfig();
    LoadPinnedApps();
    RefreshDockItems();
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);

    auto lastFrame = std::chrono::steady_clock::now();
    auto lastScan = lastFrame;
    MSG msg{};
    while (!g_dockStopRequested.load()) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                g_dockStopRequested.store(true);
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (g_dockStopRequested.load()) break;

        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - lastFrame).count();
        dt = std::clamp(dt, 0.001f, 0.05f);
        lastFrame = now;

        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastScan).count() >= 1200) {
            RefreshDockItems();
            lastScan = now;
        }

        UpdateDockLayoutAndRender(dt);
        // 60 FPS when hovered/animating, ~12 FPS when idle for near-zero CPU
        bool animating = g_mouseInside || (g_hideOffset > 0.01f && g_hideOffset < 0.99f);
        Sleep(animating ? 15 : 80);
    }

    {
        std::lock_guard<std::mutex> lock(g_dockMtx);
        if (g_dockHwnd && IsWindow(g_dockHwnd)) DestroyWindow(g_dockHwnd);
        g_dockHwnd = nullptr;
    }
    g_iconCache.clear();
    g_tooltipFormat.Reset();
    g_dcTarget.Reset();
    g_wicFactory.Reset();
    g_dwriteFactory.Reset();
    g_d2dFactory.Reset();
    if (g_memDc) {
        SelectObject(g_memDc, g_oldBmp);
        DeleteObject(g_dib);
        DeleteDC(g_memDc);
        g_memDc = nullptr;
        g_dib = nullptr;
        g_oldBmp = nullptr;
    }
    UnregisterClassW(kDockClassName, GetModuleHandleW(nullptr));
    CoUninitialize();
    g_dockRunning.store(false);
}

} // namespace

void NotchlyDock_Start() {
    bool want = NotchlyStore::GetInt(L"Notchly.DockEnabled", 0) != 0;
    if (!want) {
        NotchlyDock_Stop();
        return;
    }
    if (g_dockRunning.load()) {
        NotchlyDock_ReloadSettings();
        return;
    }
    if (g_dockThread.joinable()) g_dockThread.join();
    g_dockStopRequested.store(false);
    g_dockRunning.store(true);
    g_dockThread = std::thread(DockThreadMain);
}

void NotchlyDock_ReloadSettings() {
    bool want = NotchlyStore::GetInt(L"Notchly.DockEnabled", 0) != 0;
    if (!want) {
        NotchlyDock_Stop();
        return;
    }
    if (!g_dockRunning.load()) {
        NotchlyDock_Start();
        return;
    }
    std::lock_guard<std::mutex> lock(g_dockMtx);
    if (g_dockHwnd && IsWindow(g_dockHwnd)) {
        PostMessageW(g_dockHwnd, WM_DOCK_RELOAD, 0, 0);
    }
}

void NotchlyDock_Stop() {
    g_dockStopRequested.store(true);
    {
        std::lock_guard<std::mutex> lock(g_dockMtx);
        if (g_dockHwnd && IsWindow(g_dockHwnd)) {
            PostMessageW(g_dockHwnd, WM_DOCK_STOP, 0, 0);
        }
    }
    if (g_dockThread.joinable()) g_dockThread.join();
    g_dockRunning.store(false);
}

bool NotchlyDock_IsEnabled() {
    return g_dockRunning.load();
}
