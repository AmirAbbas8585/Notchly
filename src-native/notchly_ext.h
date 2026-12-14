#pragma once

#include <windows.h>
#include <string>
#include <vector>

// ============================================================================
// Notchly v2.0 Cross-Module Interface
// ============================================================================
constexpr wchar_t kNotchlyVersion[] = L"2.0.0";
constexpr wchar_t kNotchlyGithubRepo[] = L"AmirAbbas8585/Notchly";

// Island Engine (notchly_island.cpp)
bool NotchlyIsland_Start();
void NotchlyIsland_ReloadSettings();
void NotchlyIsland_Stop();
void NotchlyIsland_ToggleVisibility();
void NotchlyIsland_ShowExpanded(int tabIndex = -1);
void NotchlyIsland_NotifyToast(const std::wstring& title, const std::wstring& body, uint32_t accentRgb = 0x4CC9F0);
HWND NotchlyIsland_GetHwnd();

// Optional macOS Floating Dock (notchly_dock.cpp)
void NotchlyDock_Start();
void NotchlyDock_ReloadSettings();
void NotchlyDock_Stop();
bool NotchlyDock_IsEnabled();

// Native Direct2D Settings Studio (notchly_settings.cpp)
void NotchlySettings_Open(int initialTab = 0);
void NotchlySettings_Close();
bool NotchlySettings_IsOpen();

// Main App Callbacks (notchly_main.cpp)
void NotchlyApp_ApplyAllSettings();
void NotchlyApp_RequestExit();
void NotchlyApp_CheckForUpdatesAsync(bool silentIfUpToDate);
void NotchlyApp_SetLaunchAtStartup(bool enable);
bool NotchlyApp_GetLaunchAtStartup();

// ============================================================================
// Notchly v2.0 Utility Helpers (Shamsi Calendar, Smart Copy, Per-App Volume)
// ============================================================================
struct ShamsiDate {
    int year = 1405;
    int month = 1;
    int day = 1;
};

// Accurate Gregorian -> Solar Hijri (Jalali / Shamsi) conversion
ShamsiDate Notchly_GregorianToShamsi(int gy, int gm, int gd);
// Accurate Solar Hijri (Shamsi) -> Gregorian conversion
void Notchly_ShamsiToGregorian(int jy, int jm, int jd, int& gy, int& gm, int& gd);
int Notchly_ShamsiDaysInMonth(int jy, int jm);
bool Notchly_IsShamsiLeap(int jy);
std::wstring Notchly_ShamsiMonthName(int jm, bool persianScript);
std::wstring Notchly_ToPersianDigits(const std::wstring& s);

// Smart Copy detection result
struct SmartCopyResult {
    bool matched = false;
    std::wstring badge;       // e.g. "Shamsi", "Math", "Color", "Link"
    std::wstring summary;     // e.g. "1405/01/01 (Farvardin)" or "= 60,000"
    std::wstring copyValue;   // value to copy on click (or URL to open)
    bool isUrl = false;
    bool isColor = false;
    uint32_t colorRgb = 0;
};

SmartCopyResult Notchly_AnalyzeSmartCopy(const std::wstring& clipText, bool persianUi);

// Per-App WASAPI Media Volume adjustment (adjusts active media session only, not master)
// Returns new volume [0..100] or -1 if no active media session found.
int Notchly_AdjustActiveMediaAppVolume(float deltaNormalized, std::wstring* outAppName = nullptr);

// Quick Notes storage (%APPDATA%\Notchly\notes.json)
struct NotchlyNoteItem {
    std::wstring text;
    std::wstring timeLabel;
    bool done = false;
};
std::vector<NotchlyNoteItem> NotchlyNotes_Load();
void NotchlyNotes_Save(const std::vector<NotchlyNoteItem>& notes);
void NotchlyNotes_OpenQuickAddDialog(HWND owner);

// System Control Center helpers (Wi-Fi / Bluetooth / Night Light / DND / Power)
bool NotchlyCC_GetWifiEnabled();
void NotchlyCC_ToggleWifi();
bool NotchlyCC_GetBluetoothEnabled();
void NotchlyCC_ToggleBluetooth();
bool NotchlyCC_GetNightLightEnabled();
void NotchlyCC_ToggleNightLight();
void NotchlyCC_OpenSettingsUri(const wchar_t* uri);
void NotchlyCC_TriggerScreenshot();
void NotchlyCC_LockWorkstation();
