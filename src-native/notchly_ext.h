#pragma once

#include <windows.h>
#include <string>
#include <vector>

// ============================================================================
// Notchly v2.0 Cross-Module Interface
// ============================================================================
constexpr wchar_t kNotchlyVersion[] = L"3.0.0";
constexpr wchar_t kNotchlyGithubRepo[] = L"AmirAbbas8585/Notchly";

// Island Engine (notchly_island.cpp)
bool NotchlyIsland_Start();
void NotchlyIsland_ReloadSettings();
void NotchlyIsland_Stop();
void NotchlyIsland_ToggleVisibility();
void NotchlyIsland_ShowExpanded(int tabIndex = -1);
void NotchlyIsland_NotifyToast(const std::wstring& title, const std::wstring& body, uint32_t accentRgb = 0x4CC9F0);
HWND NotchlyIsland_GetHwnd();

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

// Real In-Place Desktop Control Center Actions (zero ms-settings popups!)
bool NotchlyCC_IsAudioMuted();
int  NotchlyCC_GetAudioVolumePct();
void NotchlyCC_ToggleAudioMute();
bool NotchlyCC_IsMicMuted();
void NotchlyCC_ToggleMicMute();
bool NotchlyCC_IsKeepAwake();
void NotchlyCC_ToggleKeepAwake();
void NotchlyCC_TriggerScreenshot();
void NotchlyCC_LockWorkstation();

// Open-Meteo Live Worldwide City Geocoding Search
struct WeatherCityResult {
    std::wstring name;
    std::wstring admin1;
    std::wstring country;
    std::wstring displayLabel; // e.g. "Rasht, Gilan, Iran"
    double lat = 0.0;
    double lon = 0.0;
};
std::vector<WeatherCityResult> NotchlyWeather_SearchCities(const std::wstring& query);

// Persistent Clipboard History (last 12 items with Smart Copy metadata)
struct NotchlyClipEntry {
    std::wstring text;
    std::wstring appName;
    std::wstring timeLabel;
    std::wstring smartBadge;
    std::wstring smartSummary;
    std::wstring smartCopyValue;
    bool isUrl = false;
};
void NotchlyClip_Push(const std::wstring& rawText, const std::wstring& appName, const SmartCopyResult& sc);
std::vector<NotchlyClipEntry> NotchlyClip_GetHistory();
bool NotchlyClip_CopyToClipboard(const std::wstring& text);
void NotchlyClip_Clear();
