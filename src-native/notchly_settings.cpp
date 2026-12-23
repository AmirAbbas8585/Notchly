// ============================================================================
// Notchly v3.0 — On-Demand macOS Sequoia WebView2 Settings Studio
// Spawns Edge WebView2 ONLY when Settings Studio is opened, and completely
// destroys the controller on close so background WebView2 RAM usage is 0 MB.
// Statically linked with WebView2LoaderStatic.lib (single standalone .exe).
// ============================================================================
#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>
#include <shlobj.h>
#include <wrl/client.h>

#include <atomic>
#include <cstdlib>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "vendor/WebView2.h"
#include "wh_shim.h"
#include "notchly_ext.h"

using Microsoft::WRL::ComPtr;

namespace {

constexpr wchar_t kStudioClass[] = L"NotchlySettingsStudioV3";
constexpr int kStudioHtmlResId = 201;
constexpr UINT WM_STUDIO_POST_JSON = WM_APP + 21;

struct StudioState {
    HWND hwnd = nullptr;
    int initialTab = 0;
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> webview;
    EventRegistrationToken webMsgToken{};
    bool webMsgRegistered = false;
};

StudioState g_studio;
std::mutex g_pendingJsonMtx;
std::vector<std::wstring> g_pendingJson;

// Minimal ref-counted COM callback template (no WIL dependency)
template <typename Interface, typename Fn>
class SimpleCallback final : public Interface {
    std::atomic<ULONG> ref_{1};
    Fn fn_;
public:
    explicit SimpleCallback(Fn fn) : fn_(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(Interface)) {
            *ppv = static_cast<Interface*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = --ref_;
        if (r == 0) delete this;
        return r;
    }
    template <typename... Args>
    HRESULT STDMETHODCALLTYPE Invoke(Args... args) {
        return fn_(args...);
    }
};

// Concrete COM handlers required by WebView2.h
class EnvCompletedHandler final : public ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler {
    std::atomic<ULONG> ref_{1};
    HWND hwnd_;
public:
    explicit EnvCompletedHandler(HWND h) : hwnd_(h) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler)) {
            *ppv = static_cast<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --ref_; if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT result, ICoreWebView2Environment* env) override;
};

class ControllerCompletedHandler final : public ICoreWebView2CreateCoreWebView2ControllerCompletedHandler {
    std::atomic<ULONG> ref_{1};
    HWND hwnd_;
public:
    explicit ControllerCompletedHandler(HWND h) : hwnd_(h) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler)) {
            *ppv = static_cast<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --ref_; if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT result, ICoreWebView2Controller* controller) override;
};

class WebMessageHandler final : public ICoreWebView2WebMessageReceivedEventHandler {
    std::atomic<ULONG> ref_{1};
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(ICoreWebView2WebMessageReceivedEventHandler)) {
            *ppv = static_cast<ICoreWebView2WebMessageReceivedEventHandler*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --ref_; if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* sender, ICoreWebView2WebMessageReceivedEventArgs* args) override;
};

std::string JsonQuoteW(const std::wstring& w) {
    return "\"" + NotchlyStore::EscapeJson(NotchlyStore::WideToUtf8(w)) + "\"";
}

void PostJsonToWebView(const std::wstring& json) {
    if (g_studio.webview) {
        g_studio.webview->PostWebMessageAsJson(json.c_str());
    }
}

void PostJsonFromAnyThread(const std::string& utf8Json) {
    HWND h = g_studio.hwnd;
    if (!h || !IsWindow(h)) return;
    {
        std::lock_guard<std::mutex> lock(g_pendingJsonMtx);
        g_pendingJson.push_back(NotchlyStore::Utf8ToWide(utf8Json));
    }
    PostMessageW(h, WM_STUDIO_POST_JSON, 0, 0);
}

std::string BuildInitPayloadJson() {
    std::ostringstream oss;
    oss << "{\"type\":\"init\",\"tab\":" << g_studio.initialTab << ",\"settings\":{";
    const wchar_t* strKeys[] = {
        L"Modules.Language",
        L"Appearance.Position",
        L"Appearance.ShapeStyle",
        L"Appearance.SizeScale",
        L"Behavior.AutoHideIdleSeconds",
        L"Behavior.UnhideHoverDelayMs",
        L"Animations.TargetFPS",
        L"Themes.ThemePreset",
        L"Notchly.Skin",
        L"Notchly.TabOrder",
        L"Modules.WeatherCity",
        L"Modules.WeatherLat",
        L"Modules.WeatherLon",
    };
    const wchar_t* intKeys[] = {
        L"Notchly.LaunchAtStartup",
        L"Notchly.SilentAutoUpdate",
        L"Appearance.OffsetY",
        L"Themes.PillOpacity",
        L"Themes.DropShadow",
        L"Behavior.AutoHideFullscreen",
        L"Notchly.AutoHideOnVideo",
        L"Notchly.SuppressYouTubeShorts",
        L"Behavior.ExpandOnHover",
        L"Behavior.AlwaysOnTop",
        L"Modules.Media",
        L"Modules.Lyrics",
        L"Modules.KaraokeLyrics",
        L"Modules.LyricsVisualizer",
        L"Modules.LyricsNeighborLinesVisible",
        L"Modules.SongRecognition",
        L"Modules.Weather",
        L"Modules.WeatherFahrenheit",
        L"Notchly.ShamsiCalendar",
        L"Modules.ShowSeconds",
        L"Modules.Clipboard",
        L"Notchly.SmartCopy",
        L"Notchly.AdaptivePerfMode",
        L"Notchly.ControlCenterModule",
        L"Modules.HardwareMonitorModule",
        L"Modules.FileTrayModule",
        L"Modules.TimerModule",
        L"Indicators.PrivacyDots",
    };
    bool first = true;
    for (const wchar_t* k : strKeys) {
        if (!first) oss << ",";
        first = false;
        oss << JsonQuoteW(k) << ":" << JsonQuoteW(NotchlyStore::GetString(k, L""));
    }
    for (const wchar_t* k : intKeys) {
        if (!first) oss << ",";
        first = false;
        int val = (wcscmp(k, L"Notchly.LaunchAtStartup") == 0)
            ? (NotchlyApp_GetLaunchAtStartup() ? 1 : 0)
            : NotchlyStore::GetInt(k, 0);
        oss << JsonQuoteW(k) << ":" << val;
    }
    oss << "}}";
    return oss.str();
}

std::string BuildNotesJson() {
    auto notes = NotchlyNotes_Load();
    std::ostringstream oss;
    oss << "{\"type\":\"notes\",\"items\":[";
    for (size_t i = 0; i < notes.size(); ++i) {
        if (i > 0) oss << ",";
        oss << "{\"text\":" << JsonQuoteW(notes[i].text)
            << ",\"timeLabel\":" << JsonQuoteW(notes[i].timeLabel)
            << ",\"done\":" << (notes[i].done ? "true" : "false") << "}";
    }
    oss << "]}";
    return oss.str();
}

std::string BuildClipHistoryJson() {
    auto items = NotchlyClip_GetHistory();
    std::ostringstream oss;
    oss << "{\"type\":\"clipHistory\",\"items\":[";
    for (size_t i = 0; i < items.size(); ++i) {
        if (i > 0) oss << ",";
        const auto& c = items[i];
        oss << "{\"text\":" << JsonQuoteW(c.text)
            << ",\"appName\":" << JsonQuoteW(c.appName)
            << ",\"timeLabel\":" << JsonQuoteW(c.timeLabel)
            << ",\"smartBadge\":" << JsonQuoteW(c.smartBadge)
            << ",\"smartSummary\":" << JsonQuoteW(c.smartSummary)
            << ",\"smartCopyValue\":" << JsonQuoteW(c.smartCopyValue)
            << ",\"isUrl\":" << (c.isUrl ? "true" : "false") << "}";
    }
    oss << "]}";
    return oss.str();
}

// Lightweight flat JSON field extractors for messages sent from studio_ui.html
std::string GetJsonStr(const std::string& json, const char* key) {
    std::string needle = std::string("\"") + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return {};
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return {};
    ++pos;
    NotchlyStore::SkipWs(json, pos);
    std::string val;
    if (NotchlyStore::ParseJsonString(json, pos, val)) return val;
    return {};
}

int GetJsonInt(const std::string& json, const char* key, int defVal = 0) {
    std::string needle = std::string("\"") + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return defVal;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return defVal;
    ++pos;
    NotchlyStore::SkipWs(json, pos);
    if (pos >= json.size()) return defVal;
    if (json[pos] == '\"') {
        std::string s;
        if (NotchlyStore::ParseJsonString(json, pos, s)) return std::atoi(s.c_str());
        return defVal;
    }
    return std::atoi(json.c_str() + pos);
}

std::wstring LoadEmbeddedStudioHtml() {
    HMODULE hMod = GetModuleHandleW(nullptr);
    HRSRC hRes = FindResourceW(hMod, MAKEINTRESOURCEW(kStudioHtmlResId), RT_RCDATA);
    if (!hRes) return L"<html><body style='background:#0f0f14;color:#fff;font-family:Segoe UI;padding:30px'>Studio UI resource missing.</body></html>";
    HGLOBAL hMem = LoadResource(hMod, hRes);
    if (!hMem) return {};
    DWORD sz = SizeofResource(hMod, hRes);
    const char* ptr = static_cast<const char*>(LockResource(hMem));
    if (!ptr || sz == 0) return {};
    return NotchlyStore::Utf8ToWide(std::string(ptr, sz));
}

HRESULT STDMETHODCALLTYPE EnvCompletedHandler::Invoke(HRESULT result, ICoreWebView2Environment* env) {
    if (FAILED(result) || !env || !IsWindow(hwnd_)) return S_OK;
    auto* ctrlHandler = new ControllerCompletedHandler(hwnd_);
    env->CreateCoreWebView2Controller(hwnd_, ctrlHandler);
    ctrlHandler->Release();
    return S_OK;
}

HRESULT STDMETHODCALLTYPE ControllerCompletedHandler::Invoke(HRESULT result, ICoreWebView2Controller* controller) {
    if (FAILED(result) || !controller || !IsWindow(hwnd_)) return S_OK;
    g_studio.controller = controller;
    controller->get_CoreWebView2(&g_studio.webview);

    // Match dark macOS Sequoia background immediately (zero white flash!)
    ComPtr<ICoreWebView2Controller2> ctrl2;
    if (SUCCEEDED(controller->QueryInterface(IID_PPV_ARGS(&ctrl2))) && ctrl2) {
        COREWEBVIEW2_COLOR bg{255, 15, 15, 20};
        ctrl2->put_DefaultBackgroundColor(bg);
    }

    RECT rc{};
    GetClientRect(hwnd_, &rc);
    controller->put_Bounds(rc);
    controller->put_IsVisible(TRUE);

    if (g_studio.webview) {
        ComPtr<ICoreWebView2Settings> settings;
        if (SUCCEEDED(g_studio.webview->get_Settings(&settings)) && settings) {
            settings->put_AreDefaultContextMenusEnabled(FALSE);
            settings->put_AreDevToolsEnabled(FALSE);
            settings->put_IsStatusBarEnabled(FALSE);
            settings->put_IsZoomControlEnabled(FALSE);
        }

        auto* msgHandler = new WebMessageHandler();
        if (SUCCEEDED(g_studio.webview->add_WebMessageReceived(msgHandler, &g_studio.webMsgToken))) {
            g_studio.webMsgRegistered = true;
        }
        msgHandler->Release();

        std::wstring html = LoadEmbeddedStudioHtml();
        g_studio.webview->NavigateToString(html.c_str());
    }
    return S_OK;
}

HRESULT STDMETHODCALLTYPE WebMessageHandler::Invoke(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) {
    LPWSTR raw = nullptr;
    if (FAILED(args->TryGetWebMessageAsString(&raw)) || !raw) return S_OK;
    std::string msg = NotchlyStore::WideToUtf8(raw);
    CoTaskMemFree(raw);

    std::string cmd = GetJsonStr(msg, "cmd");
    if (cmd == "ready") {
        PostJsonToWebView(NotchlyStore::Utf8ToWide(BuildInitPayloadJson()));
    } else if (cmd == "setStr") {
        std::wstring key = NotchlyStore::Utf8ToWide(GetJsonStr(msg, "key"));
        std::wstring val = NotchlyStore::Utf8ToWide(GetJsonStr(msg, "val"));
        if (!key.empty()) {
            NotchlyStore::SetString(key.c_str(), val);
            if (key == L"Appearance.ShapeStyle") {
                Wh_SetIntValue(L"W11StyleOverride", -1);
                Wh_SetIntValue(L"NotchStyleOverride", -1);
            } else if (key == L"Behavior.AutoHideIdleSeconds") {
                NotchlyStore::SetInt(L"Behavior.UnhideOnHover", 1);
            }
            NotchlyStore::SaveSettings();
            NotchlyApp_ApplyAllSettings();
        }
    } else if (cmd == "setInt") {
        std::wstring key = NotchlyStore::Utf8ToWide(GetJsonStr(msg, "key"));
        int val = GetJsonInt(msg, "val", 0);
        if (!key.empty()) {
            if (key == L"Notchly.LaunchAtStartup") {
                NotchlyApp_SetLaunchAtStartup(val != 0);
            } else {
                NotchlyStore::SetInt(key.c_str(), val);
                if (key == L"Behavior.ExpandOnHover") {
                    Wh_SetIntValue(L"ExpandOnHoverOverride", -1);
                } else if (key == L"Themes.PillOpacity") {
                    Wh_SetIntValue(L"PillOpacityOverride", -1);
                }
                NotchlyStore::SaveSettings();
                NotchlyApp_ApplyAllSettings();
            }
        }
    } else if (cmd == "setCity") {
        std::wstring city = NotchlyStore::Utf8ToWide(GetJsonStr(msg, "city"));
        std::wstring lat = NotchlyStore::Utf8ToWide(GetJsonStr(msg, "lat"));
        std::wstring lon = NotchlyStore::Utf8ToWide(GetJsonStr(msg, "lon"));
        NotchlyStore::SetString(L"Modules.WeatherCity", city);
        NotchlyStore::SetString(L"Modules.WeatherLat", lat);
        NotchlyStore::SetString(L"Modules.WeatherLon", lon);
        NotchlyStore::SaveSettings();
        NotchlyApp_ApplyAllSettings();
    } else if (cmd == "searchCity") {
        std::wstring query = NotchlyStore::Utf8ToWide(GetJsonStr(msg, "query"));
        std::thread([query]() {
            auto results = NotchlyWeather_SearchCities(query);
            std::ostringstream oss;
            oss << "{\"type\":\"cityResults\",\"cities\":[";
            for (size_t i = 0; i < results.size(); ++i) {
                if (i > 0) oss << ",";
                oss << "{\"label\":" << JsonQuoteW(results[i].displayLabel)
                    << ",\"lat\":" << results[i].lat
                    << ",\"lon\":" << results[i].lon << "}";
            }
            oss << "]}";
            PostJsonFromAnyThread(oss.str());
        }).detach();
    } else if (cmd == "getClipHistory") {
        PostJsonToWebView(NotchlyStore::Utf8ToWide(BuildClipHistoryJson()));
    } else if (cmd == "copyClip") {
        std::wstring txt = NotchlyStore::Utf8ToWide(GetJsonStr(msg, "text"));
        NotchlyClip_CopyToClipboard(txt);
    } else if (cmd == "clearClipHistory") {
        NotchlyClip_Clear();
    } else if (cmd == "getNotes") {
        PostJsonToWebView(NotchlyStore::Utf8ToWide(BuildNotesJson()));
    } else if (cmd == "addNote") {
        std::wstring txt = NotchlyStore::Utf8ToWide(GetJsonStr(msg, "text"));
        if (!txt.empty()) {
            auto notes = NotchlyNotes_Load();
            SYSTEMTIME st{}; GetLocalTime(&st);
            wchar_t tbuf[16]; swprintf_s(tbuf, L"%02d:%02d", st.wHour, st.wMinute);
            notes.insert(notes.begin(), NotchlyNoteItem{txt, tbuf, false});
            NotchlyNotes_Save(notes);
            PostJsonToWebView(NotchlyStore::Utf8ToWide(BuildNotesJson()));
        }
    } else if (cmd == "toggleNote") {
        int idx = GetJsonInt(msg, "index", -1);
        auto notes = NotchlyNotes_Load();
        if (idx >= 0 && idx < (int)notes.size()) {
            notes[idx].done = !notes[idx].done;
            NotchlyNotes_Save(notes);
            PostJsonToWebView(NotchlyStore::Utf8ToWide(BuildNotesJson()));
        }
    } else if (cmd == "deleteNote") {
        int idx = GetJsonInt(msg, "index", -1);
        auto notes = NotchlyNotes_Load();
        if (idx >= 0 && idx < (int)notes.size()) {
            notes.erase(notes.begin() + idx);
            NotchlyNotes_Save(notes);
            PostJsonToWebView(NotchlyStore::Utf8ToWide(BuildNotesJson()));
        }
    } else if (cmd == "dragWindow") {
        if (g_studio.hwnd) {
            ReleaseCapture();
            SendMessageW(g_studio.hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        }
    } else if (cmd == "winMin") {
        if (g_studio.hwnd) ShowWindow(g_studio.hwnd, SW_MINIMIZE);
    } else if (cmd == "winMax") {
        if (g_studio.hwnd) {
            ShowWindow(g_studio.hwnd, IsZoomed(g_studio.hwnd) ? SW_RESTORE : SW_MAXIMIZE);
        }
    } else if (cmd == "winClose") {
        if (g_studio.hwnd) PostMessageW(g_studio.hwnd, WM_CLOSE, 0, 0);
    } else if (cmd == "testNotif") {
        NotchlyIsland_NotifyToast(L"Notchly v3.0", L"سلام! نوتیفیکیشن فارسی و انگلیسی با موفقیت کار می‌کند");
    } else if (cmd == "checkUpdate") {
        NotchlyApp_CheckForUpdatesAsync(false);
    }
    return S_OK;
}

LRESULT CALLBACK StudioWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_NCCALCSIZE:
            if (wp == TRUE) return 0; // True frameless window with full custom dark titlebar
            break;

        case WM_NCHITTEST: {
            POINT pt{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
            RECT wr{};
            GetWindowRect(hwnd, &wr);
            constexpr int b = 6;
            bool left = pt.x < wr.left + b, right = pt.x >= wr.right - b;
            bool top = pt.y < wr.top + b, bottom = pt.y >= wr.bottom - b;
            if (top && left) return HTTOPLEFT;
            if (top && right) return HTTOPRIGHT;
            if (bottom && left) return HTBOTTOMLEFT;
            if (bottom && right) return HTBOTTOMRIGHT;
            if (left) return HTLEFT;
            if (right) return HTRIGHT;
            if (top) return HTTOP;
            if (bottom) return HTBOTTOM;
            return HTCLIENT;
        }

        case WM_SIZE:
            if (g_studio.controller) {
                RECT rc{};
                GetClientRect(hwnd, &rc);
                g_studio.controller->put_Bounds(rc);
            }
            return 0;

        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
            mmi->ptMinTrackSize.x = 780;
            mmi->ptMinTrackSize.y = 540;
            return 0;
        }

        case WM_STUDIO_POST_JSON: {
            std::vector<std::wstring> batch;
            {
                std::lock_guard<std::mutex> lock(g_pendingJsonMtx);
                batch.swap(g_pendingJson);
            }
            for (const auto& j : batch) {
                PostJsonToWebView(j);
            }
            return 0;
        }

        case WM_CLOSE: {
            RECT wr{};
            if (GetWindowRect(hwnd, &wr)) {
                int w = wr.right - wr.left;
                int h = wr.bottom - wr.top;
                if (w >= 780 && h >= 540) {
                    Wh_SetIntValue(L"SettingsWindowW", w);
                    Wh_SetIntValue(L"SettingsWindowH", h);
                }
            }
            DestroyWindow(hwnd);
            return 0;
        }

        case WM_DESTROY:
            if (g_studio.webview && g_studio.webMsgRegistered) {
                g_studio.webview->remove_WebMessageReceived(g_studio.webMsgToken);
                g_studio.webMsgRegistered = false;
            }
            if (g_studio.controller) {
                g_studio.controller->Close();
                g_studio.controller.Reset();
            }
            g_studio.webview.Reset();
            g_studio.hwnd = nullptr;
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

void NotchlySettings_Open(int initialTab) {
    g_studio.initialTab = initialTab;
    if (g_studio.hwnd && IsWindow(g_studio.hwnd)) {
        ShowWindow(g_studio.hwnd, SW_RESTORE);
        SetForegroundWindow(g_studio.hwnd);
        return;
    }

    static bool s_registered = false;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!s_registered) {
        WNDCLASSEXW wc{sizeof(wc)};
        wc.lpfnWndProc = StudioWndProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(101));
        wc.hbrBackground = CreateSolidBrush(RGB(15, 15, 20));
        wc.lpszClassName = kStudioClass;
        RegisterClassExW(&wc);
        s_registered = true;
    }

    int winW = Wh_GetIntValue(L"SettingsWindowW", 940);
    int winH = Wh_GetIntValue(L"SettingsWindowH", 680);
    if (winW < 780 || winW > 2200) winW = 940;
    if (winH < 540 || winH > 1400) winH = 680;

    int sx = (GetSystemMetrics(SM_CXSCREEN) - winW) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - winH) / 2;

    HWND hwnd = CreateWindowExW(
        0, kStudioClass, L"Notchly Settings Studio",
        WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX,
        sx, sy, winW, winH,
        nullptr, nullptr, hInst, nullptr);
    if (!hwnd) return;

    g_studio.hwnd = hwnd;

    // Native Windows 11 rounded corners + dark mode shadow
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark, sizeof(dark));
    DWORD cornerPref = 2 /*DWMWCP_ROUND*/;
    DwmSetWindowAttribute(hwnd, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &cornerPref, sizeof(cornerPref));

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    SetForegroundWindow(hwnd);

    wchar_t localApp[MAX_PATH] = {};
    std::wstring userDataDir;
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, localApp))) {
        userDataDir = std::wstring(localApp) + L"\\Notchly\\WebView2";
    }

    auto* envHandler = new EnvCompletedHandler(hwnd);
    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
        nullptr,
        userDataDir.empty() ? nullptr : userDataDir.c_str(),
        nullptr,
        envHandler);
    envHandler->Release();
    if (FAILED(hr)) {
        MessageBoxW(hwnd,
                    L"Microsoft Edge WebView2 Runtime is required to display Notchly Settings Studio.",
                    L"Notchly Settings Studio", MB_OK | MB_ICONWARNING);
    }
}

void NotchlySettings_Close() {
    if (g_studio.hwnd && IsWindow(g_studio.hwnd)) {
        PostMessageW(g_studio.hwnd, WM_CLOSE, 0, 0);
    }
}

bool NotchlySettings_IsOpen() {
    return g_studio.hwnd != nullptr && IsWindow(g_studio.hwnd);
}
