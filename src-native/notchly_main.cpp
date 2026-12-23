// ============================================================================
// Notchly v2.0 - Standalone Native Windows Application Entrypoint
// Manages Single-Instance Mutex, System Tray, Island Engine, Optional macOS
// Floating Dock, Native Settings Studio, and GitHub Releases Auto-Updater.
// ============================================================================
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <shellapi.h>
#include <winhttp.h>

#include <atomic>
#include <cstdio>
#include <fstream>
#include <string>
#include <thread>

#include "wh_shim.h"
#include "notchly_ext.h"

namespace {

constexpr wchar_t kHostClass[] = L"Notchly.HostWindow.v2";
constexpr wchar_t kMutexName[] = L"Local\\Notchly_v2_SingleInstanceMutex";
constexpr UINT WM_TRAY_ICON = WM_APP + 0x700;
constexpr UINT WM_APP_EXIT = WM_APP + 0x701;
constexpr UINT WM_APP_RELOAD_ALL = WM_APP + 0x702;
constexpr UINT kTrayIconId = 1001;

UINT g_wmShowSettings = 0;
UINT g_wmTaskbarCreated = 0;
HWND g_hostHwnd = nullptr;
NOTIFYICONDATAW g_nid{};
std::atomic<bool> g_updateInFlight{false};

void AddTrayIcon(HWND hwnd) {
    ZeroMemory(&g_nid, sizeof(g_nid));
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = hwnd;
    g_nid.uID = kTrayIconId;
    g_nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAY_ICON;
    g_nid.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101));
    if (!g_nid.hIcon) g_nid.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(g_nid.szTip, L"Notchly v2.0 — Dynamic Island for Windows");
    Shell_NotifyIconW(NIM_ADD, &g_nid);
}

void RemoveTrayIcon() {
    if (g_nid.hWnd) {
        Shell_NotifyIconW(NIM_DELETE, &g_nid);
        g_nid.hWnd = nullptr;
    }
}

void ShowTrayMenu(HWND hwnd) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    AppendMenuW(menu, MF_STRING, 1, L"Notchly Settings Studio...");
    SetMenuDefaultItem(menu, 1, FALSE);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 2, L"Show / Hide Island");
    const bool peekOn = (NotchlyStore::GetString(L"Behavior.AutoHideIdleSeconds", L"0") == L"-1");
    AppendMenuW(menu, MF_STRING | (peekOn ? MF_CHECKED : 0), 3, L"Auto-Hide (Hover Top Edge)");

    std::wstring curShape = NotchlyStore::GetString(L"Appearance.ShapeStyle", L"default");
    HMENU shapeMenu = CreatePopupMenu();
    AppendMenuW(shapeMenu, MF_STRING | (curShape == L"default" ? MF_CHECKED : 0), 10, L"iPhone Pill");
    AppendMenuW(shapeMenu, MF_STRING | (curShape == L"notch" ? MF_CHECKED : 0), 11, L"MacBook Notch");
    AppendMenuW(shapeMenu, MF_STRING | (curShape == L"windows11" ? MF_CHECKED : 0), 12, L"Windows 11 Flyout");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)shapeMenu, L"Shape");

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (NotchlyApp_GetLaunchAtStartup() ? MF_CHECKED : 0), 5, L"Launch at Startup");
    AppendMenuW(menu, MF_STRING, 6, L"Check for Updates...");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 9, L"Exit Notchly");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
    DestroyMenu(menu);
    PostMessageW(hwnd, WM_NULL, 0, 0);

    switch (cmd) {
        case 1: NotchlySettings_Open(0); break;
        case 2: NotchlyIsland_ToggleVisibility(); break;
        case 3: {
            const bool curPeek = (NotchlyStore::GetString(L"Behavior.AutoHideIdleSeconds", L"0") != L"0");
            NotchlyStore::SetString(L"Behavior.AutoHideIdleSeconds", curPeek ? L"0" : L"-1");
            NotchlyStore::SetInt(L"Behavior.UnhideOnHover", 1);
            NotchlyStore::SaveSettings();
            NotchlyApp_ApplyAllSettings();
            break;
        }
        case 4: NotchlyNotes_OpenQuickAddDialog(hwnd); break;
        case 5: NotchlyApp_SetLaunchAtStartup(!NotchlyApp_GetLaunchAtStartup()); break;
        case 6: NotchlyApp_CheckForUpdatesAsync(false); break;
        case 9: NotchlyApp_RequestExit(); break;
        case 10:
        case 11:
        case 12: {
            const wchar_t* s = (cmd == 11) ? L"notch" : ((cmd == 12) ? L"windows11" : L"default");
            NotchlyStore::SetString(L"Appearance.ShapeStyle", s);
            Wh_SetIntValue(L"W11StyleOverride", -1);
            Wh_SetIntValue(L"NotchStyleOverride", -1);
            NotchlyStore::SaveSettings();
            NotchlyApp_ApplyAllSettings();
            break;
        }
    }
}

static bool ParseVersionTuple(const std::string& tag, int& maj, int& min, int& pat) {
    size_t i = 0;
    while (i < tag.size() && (tag[i] == 'v' || tag[i] == 'V')) ++i;
    maj = min = pat = 0;
    return std::sscanf(tag.c_str() + i, "%d.%d.%d", &maj, &min, &pat) >= 2;
}

static bool IsNewerVersion(const std::string& remoteTag, const char* localVer) {
    int r1, r2, r3, l1, l2, l3;
    if (!ParseVersionTuple(remoteTag, r1, r2, r3) || !ParseVersionTuple(localVer, l1, l2, l3)) return false;
    if (r1 != l1) return r1 > l1;
    if (r2 != l2) return r2 > l2;
    return r3 > l3;
}

static std::string ExtractJsonField(const std::string& json, const std::string& field) {
    std::string needle = "\"" + field + "\"";
    size_t p = json.find(needle);
    if (p == std::string::npos) return {};
    p = json.find(':', p + needle.size());
    if (p == std::string::npos) return {};
    p = json.find('\"', p + 1);
    if (p == std::string::npos) return {};
    size_t end = json.find('\"', p + 1);
    if (end == std::string::npos) return {};
    return json.substr(p + 1, end - p - 1);
}

static bool DownloadFileWinHttp(const std::wstring& url, const std::wstring& destPath) {
    URL_COMPONENTSW uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256] = {};
    wchar_t path[1024] = {};
    uc.lpszHostName = host; uc.dwHostNameLength = ARRAYSIZE(host);
    uc.lpszUrlPath = path;  uc.dwUrlPathLength = ARRAYSIZE(path);
    if (!WinHttpCrackUrl(url.c_str(), (DWORD)url.size(), 0, &uc)) return false;

    HINTERNET hSess = WinHttpOpen(L"Notchly/3.1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!hSess) return false;
    WinHttpSetTimeouts(hSess, 8000, 10000, 10000, 30000);

    bool ok = false;
    HINTERNET hConn = WinHttpConnect(hSess, host, uc.nPort ? uc.nPort : INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (hConn) {
        DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
        HINTERNET hReq = WinHttpOpenRequest(hConn, L"GET", path, nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
        if (hReq) {
            DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
            WinHttpSetOption(hReq, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));
            if (WinHttpSendRequest(hReq, nullptr, 0, nullptr, 0, 0, 0) &&
                WinHttpReceiveResponse(hReq, nullptr)) {
                DWORD status = 0, ssz = sizeof(status);
                WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                    WINHTTP_HEADER_NAME_BY_INDEX, &status, &ssz, WINHTTP_NO_HEADER_INDEX);
                if (status == 200) {
                    std::ofstream ofs(destPath, std::ios::binary | std::ios::trunc);
                    if (ofs.is_open()) {
                        size_t totalBytes = 0;
                        char magic[2] = {};
                        DWORD avail = 0;
                        while (WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
                            std::string chunk(avail, '\0');
                            DWORD read = 0;
                            if (WinHttpReadData(hReq, chunk.data(), avail, &read) && read > 0) {
                                if (totalBytes == 0 && read >= 2) { magic[0] = chunk[0]; magic[1] = chunk[1]; }
                                ofs.write(chunk.data(), read);
                                totalBytes += read;
                            } else break;
                        }
                        ofs.close();
                        // Verify valid Windows PE executable ('MZ') and > 100 KB
                        ok = (totalBytes > 100 * 1024 && magic[0] == 'M' && magic[1] == 'Z');
                    }
                }
            }
            WinHttpCloseHandle(hReq);
        }
        WinHttpCloseHandle(hConn);
    }
    WinHttpCloseHandle(hSess);
    if (!ok) DeleteFileW(destPath.c_str());
    return ok;
}

void RunUpdateCheck(bool silent) {
    HINTERNET hSess = WinHttpOpen(L"Notchly/3.1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!hSess) { g_updateInFlight = false; return; }

    std::string body;
    HINTERNET hConn = WinHttpConnect(hSess, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (hConn) {
        HINTERNET hReq = WinHttpOpenRequest(hConn, L"GET", L"/repos/AmirAbbas8585/Notchly/releases/latest",
                                            nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
        if (hReq) {
            if (WinHttpSendRequest(hReq, L"Accept: application/vnd.github+json\r\n", -1L, nullptr, 0, 0, 0) &&
                WinHttpReceiveResponse(hReq, nullptr)) {
                DWORD avail = 0;
                while (WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
                    std::string chunk(avail, '\0');
                    DWORD read = 0;
                    if (WinHttpReadData(hReq, chunk.data(), avail, &read) && read > 0) {
                        body.append(chunk.data(), read);
                    } else break;
                }
            }
            WinHttpCloseHandle(hReq);
        }
        WinHttpCloseHandle(hConn);
    }
    WinHttpCloseHandle(hSess);

    std::string tag = ExtractJsonField(body, "tag_name");
    if (!tag.empty() && IsNewerVersion(tag, "3.1.0")) {
        const bool silentAutoInstall = (NotchlyStore::GetInt(L"Notchly.SilentAutoUpdate", 1) != 0);
        bool proceed = silent && silentAutoInstall;
        if (!proceed) {
            std::wstring msg = L"Notchly " + NotchlyStore::Utf8ToWide(tag) +
                               L" is available!\n\nDownload and install automatically now?";
            proceed = (MessageBoxW(nullptr, msg.c_str(), L"Notchly Auto-Update", MB_YESNO | MB_ICONINFORMATION) == IDYES);
        }
        if (proceed) {
            wchar_t tempDir[MAX_PATH] = {};
            GetTempPathW(ARRAYSIZE(tempDir), tempDir);
            std::wstring setupPath = std::wstring(tempDir) + L"Notchly-Update-Setup.exe";
            std::wstring dlUrl = L"https://github.com/AmirAbbas8585/Notchly/releases/download/" +
                                 NotchlyStore::Utf8ToWide(tag) + L"/Notchly-Setup.exe";
            if (DownloadFileWinHttp(dlUrl, setupPath)) {
                // Launch silent NSIS installer (/S) which cleanly updates Notchly.exe and relaunches automatically
                HINSTANCE hRes = ShellExecuteW(nullptr, L"open", setupPath.c_str(), L"/S", nullptr, SW_HIDE);
                if (reinterpret_cast<INT_PTR>(hRes) > 32) {
                    NotchlyApp_RequestExit();
                    g_updateInFlight = false;
                    return;
                }
            }
            if (!silent) {
                MessageBoxW(nullptr, L"Automatic download failed. Please check your internet connection and try again.",
                            L"Notchly Auto-Update", MB_OK | MB_ICONWARNING);
            }
        }
    } else if (!silent) {
        MessageBoxW(nullptr, L"You are running the latest version of Notchly (v2.3.0).",
                    L"Notchly — Up to Date", MB_OK | MB_ICONINFORMATION);
    }
    g_updateInFlight = false;
}

LRESULT CALLBACK HostWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == g_wmShowSettings && g_wmShowSettings != 0) {
        NotchlySettings_Open(0);
        return 0;
    }
    if (msg == g_wmTaskbarCreated && g_wmTaskbarCreated != 0) {
        AddTrayIcon(hwnd);
        return 0;
    }
    switch (msg) {
        case WM_TRAY_ICON:
            if (lp == WM_RBUTTONUP) {
                ShowTrayMenu(hwnd);
            } else if (lp == WM_LBUTTONDBLCLK) {
                NotchlySettings_Open(0);
            }
            return 0;
        case WM_APP_RELOAD_ALL:
            NotchlyIsland_ReloadSettings();
            return 0;
        case WM_APP_EXIT:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            RemoveTrayIcon();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

void NotchlyApp_ApplyAllSettings() {
    if (g_hostHwnd && IsWindow(g_hostHwnd)) {
        PostMessageW(g_hostHwnd, WM_APP_RELOAD_ALL, 0, 0);
    } else {
        NotchlyIsland_ReloadSettings();
    }
}

void NotchlyApp_RequestExit() {
    if (g_hostHwnd && IsWindow(g_hostHwnd)) {
        PostMessageW(g_hostHwnd, WM_APP_EXIT, 0, 0);
    }
}

void NotchlyApp_CheckForUpdatesAsync(bool silentIfUpToDate) {
    if (g_updateInFlight.exchange(true)) return;
    std::thread(RunUpdateCheck, silentIfUpToDate).detach();
}

void NotchlyApp_SetLaunchAtStartup(bool enable) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS) {
        if (enable) {
            wchar_t exePath[MAX_PATH] = {};
            GetModuleFileNameW(nullptr, exePath, MAX_PATH);
            std::wstring quoted = std::wstring(L"\"") + exePath + L"\"";
            RegSetValueExW(hKey, L"Notchly", 0, REG_SZ,
                           reinterpret_cast<const BYTE*>(quoted.c_str()),
                           (DWORD)((quoted.size() + 1) * sizeof(wchar_t)));
        } else {
            RegDeleteValueW(hKey, L"Notchly");
        }
        RegCloseKey(hKey);
    }
    NotchlyStore::SetInt(L"Notchly.LaunchAtStartup", enable ? 1 : 0);
    NotchlyStore::SaveSettings();
}

bool NotchlyApp_GetLaunchAtStartup() {
    HKEY hKey = nullptr;
    bool exists = false;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        exists = (RegQueryValueExW(hKey, L"Notchly", nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS);
        RegCloseKey(hKey);
    }
    return exists;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR cmdLine, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    // Enable native Windows 11 Immersive Dark Mode for all popup menus (Island right-click & Tray)
    if (HMODULE hUx = LoadLibraryW(L"uxtheme.dll")) {
        using SetPreferredAppMode_t = int(WINAPI*)(int);
        using FlushMenuThemes_t = void(WINAPI*)();
        auto pSetMode = reinterpret_cast<SetPreferredAppMode_t>(GetProcAddress(hUx, MAKEINTRESOURCEA(135)));
        auto pFlush = reinterpret_cast<FlushMenuThemes_t>(GetProcAddress(hUx, MAKEINTRESOURCEA(136)));
        if (pSetMode) pSetMode(2 /*ForceDark*/);
        if (pFlush) pFlush();
    }

    g_wmShowSettings = RegisterWindowMessageW(L"Notchly_v2_ShowSettings");
    g_wmTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

    HANDLE hMutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (!hMutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (hMutex) CloseHandle(hMutex);
        // Existing Notchly instance is running -> pop open Settings Studio!
        PostMessageW(HWND_BROADCAST, g_wmShowSettings, 0, 0);
        return 0;
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    // Ensure settings.json exists on first launch
    NotchlyStore::GetString(L"Appearance.ShapeStyle", L"default");
    NotchlyStore::SaveSettings();

    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = HostWndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = kHostClass;
    RegisterClassExW(&wc);

    g_hostHwnd = CreateWindowExW(0, kHostClass, L"Notchly Host", 0,
                                 0, 0, 0, 0, nullptr, nullptr, hInstance, nullptr);
    AddTrayIcon(g_hostHwnd);

    // Start Core Native Direct2D Island Engine
    NotchlyIsland_Start();

    // Optional CLI flags (--settings opens Settings Studio immediately)
    if (cmdLine && wcsstr(cmdLine, L"--settings") != nullptr) {
        NotchlySettings_Open(0);
    }

    // Silent background GitHub update check
    if (NotchlyStore::GetInt(L"Notchly.AutoCheckUpdates", 1) != 0) {
        NotchlyApp_CheckForUpdatesAsync(true);
    }

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    NotchlySettings_Close();
    NotchlyIsland_Stop();

    CoUninitialize();
    CloseHandle(hMutex);
    return 0;
}
