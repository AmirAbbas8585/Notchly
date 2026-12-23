#pragma once

#include <windows.h>
#include <shlobj.h>
#include <algorithm>
#include <cstdarg>

#ifndef WH_MOD_ID
#define WH_MOD_ID L"notchly"
#endif
#ifndef WH_MOD_VERSION
#define WH_MOD_VERSION L"3.1.1"
#endif
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

// Compatibility typedef for MinGW WINBOOL if present
#ifndef WINBOOL
using WINBOOL = BOOL;
#endif

// ============================================================================
// Notchly v2.0 Standalone Settings & State Store (Replaces Windhawk API)
// Persisted as UTF-8 JSON under %APPDATA%\Notchly\settings.json & state.json
// ============================================================================
namespace NotchlyStore {

struct StoreData {
    std::mutex mtx;
    std::unordered_map<std::wstring, std::wstring> strings;
    std::unordered_map<std::wstring, int> ints;
    std::unordered_map<std::wstring, int> stateInts;
    std::wstring storageDir;
    bool initialized = false;
};

inline StoreData& Get() {
    static StoreData s;
    return s;
}

inline std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

inline std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

inline std::string EscapeJson(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '\"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", (unsigned)c);
                    out += buf;
                } else {
                    out.push_back((char)c);
                }
        }
    }
    return out;
}

inline bool ParseJsonString(const std::string& src, size_t& pos, std::string& out) {
    if (pos >= src.size() || src[pos] != '\"') return false;
    ++pos;
    out.clear();
    while (pos < src.size()) {
        char c = src[pos++];
        if (c == '\"') return true;
        if (c == '\\' && pos < src.size()) {
            char e = src[pos++];
            switch (e) {
                case '\"': out.push_back('\"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u':
                    if (pos + 4 <= src.size()) {
                        unsigned code = 0;
                        for (int i = 0; i < 4; ++i) {
                            char h = src[pos++];
                            code <<= 4;
                            if (h >= '0' && h <= '9') code |= (h - '0');
                            else if (h >= 'a' && h <= 'f') code |= (h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') code |= (h - 'A' + 10);
                        }
                        wchar_t wc = (wchar_t)code;
                        out += WideToUtf8(std::wstring(1, wc));
                    }
                    break;
                default: out.push_back(e); break;
            }
        } else {
            out.push_back(c);
        }
    }
    return false;
}

inline void SkipWs(const std::string& src, size_t& pos) {
    while (pos < src.size() && (src[pos] == ' ' || src[pos] == '\t' || src[pos] == '\r' || src[pos] == '\n')) {
        ++pos;
    }
}

inline void LoadFlatJsonObject(
    const std::wstring& filePath,
    std::unordered_map<std::wstring, std::wstring>* strMap,
    std::unordered_map<std::wstring, int>* intMap) {
    std::ifstream ifs(filePath, std::ios::binary);
    if (!ifs.is_open()) return;
    std::ostringstream oss;
    oss << ifs.rdbuf();
    std::string src = oss.str();
    size_t pos = 0;
    // Strip UTF-8 BOM if present
    if (src.size() >= 3 && (unsigned char)src[0] == 0xEF && (unsigned char)src[1] == 0xBB && (unsigned char)src[2] == 0xBF) {
        pos = 3;
    }
    SkipWs(src, pos);
    if (pos >= src.size() || src[pos] != '{') return;
    ++pos;
    while (pos < src.size()) {
        SkipWs(src, pos);
        if (pos >= src.size() || src[pos] == '}') break;
        if (src[pos] == ',') { ++pos; continue; }
        std::string key;
        if (!ParseJsonString(src, pos, key)) break;
        SkipWs(src, pos);
        if (pos >= src.size() || src[pos] != ':') break;
        ++pos;
        SkipWs(src, pos);
        if (pos >= src.size()) break;
        std::wstring wkey = Utf8ToWide(key);
        if (src[pos] == '\"') {
            std::string val;
            if (!ParseJsonString(src, pos, val)) break;
            if (strMap) (*strMap)[wkey] = Utf8ToWide(val);
        } else if (src.compare(pos, 4, "true") == 0) {
            pos += 4;
            if (intMap) (*intMap)[wkey] = 1;
        } else if (src.compare(pos, 5, "false") == 0) {
            pos += 5;
            if (intMap) (*intMap)[wkey] = 0;
        } else if (src[pos] == '-' || (src[pos] >= '0' && src[pos] <= '9')) {
            size_t start = pos;
            if (src[pos] == '-') ++pos;
            while (pos < src.size() && ((src[pos] >= '0' && src[pos] <= '9') || src[pos] == '.')) ++pos;
            int iv = std::atoi(src.substr(start, pos - start).c_str());
            if (intMap) (*intMap)[wkey] = iv;
        } else {
            // Skip unknown token
            while (pos < src.size() && src[pos] != ',' && src[pos] != '}') ++pos;
        }
    }
}

inline void SeedDefaultsUnlocked(StoreData& s) {
    auto defStr = [&](const wchar_t* k, const wchar_t* v) { s.strings[k] = v; };
    auto defInt = [&](const wchar_t* k, int v) { s.ints[k] = v; };

    // === Dynamic-Island-for-Windows base defaults (108 settings) ===
    defStr(L"Appearance.Position", L"top-center");
    defStr(L"Appearance.TargetMonitor", L"primary");
    defInt(L"Appearance.OffsetX", 0);
    defInt(L"Appearance.OffsetY", 0);
    defInt(L"Appearance.SeparateExpandedOffsetY", 0);
    defInt(L"Appearance.OffsetYExpanded", 0);
    defInt(L"Appearance.BorderMergedMode", 0);
    defStr(L"Appearance.ShapeStyle", L"default");
    defInt(L"Appearance.StripMode", 0);
    defStr(L"Appearance.StripSensitivity", L"medium");
    defStr(L"Appearance.ProgressStyle", L"slim");
    defStr(L"Appearance.SpectrumStyle", L"bars");
    defStr(L"Appearance.SizeScale", L"1.0");
    defInt(L"Appearance.AutoDpiScale", 1);

    defInt(L"Behavior.AlwaysOnTop", 1);
    defInt(L"Behavior.ExpandOnHover", 1);
    defStr(L"Behavior.AutoHideIdleSeconds", L"0");
    defInt(L"Behavior.AutoHideFullscreen", 1);
    defInt(L"Behavior.UnhideOnHover", 1);
    defStr(L"Behavior.UnhideHoverDelayMs", L"500");

    defStr(L"Animations.TargetFPS", L"auto");
    defStr(L"Animations.AnimationStyle", L"default");
    defStr(L"Animations.AnimationSpeed", L"normal");
    defInt(L"Animations.ExpandedMediaTransitions", 1);
    defInt(L"Animations.PillCoverSpin", 1);

    defStr(L"Themes.ThemePreset", L"obsidian");
    defInt(L"Themes.PillOpacity", 96);
    defInt(L"Themes.TintIntensity", 72);
    defStr(L"Themes.BackdropMaterial", L"acrylic");
    defInt(L"Themes.BackdropFillOpacity", 82);
    defInt(L"Themes.BackdropTint", 58);
    defInt(L"Themes.MaterialDepth", 1);
    defInt(L"Themes.DropShadow", 1);
    defInt(L"Themes.AccentBloom", 100);
    defInt(L"Themes.TextScale", 100);
    defStr(L"Themes.AccentColorMode", L"auto");
    defStr(L"Themes.CustomAccentHex", L"#4CC9F0");
    defStr(L"Themes.CalendarAccent", L"red");
    defInt(L"Themes.ClockAccentGlow", 1);
    defStr(L"Themes.FontFamily", L"");
    defStr(L"Themes.ContourBorderMode", L"default");
    defStr(L"Themes.ContourBorderHex", L"#1E1E22");
    defStr(L"Themes.PillBgColor", L"#08080A");
    defStr(L"Themes.TextPrimaryColor", L"#FFFFFF");
    defStr(L"Themes.TextSecondaryColor", L"#9B9BA5");

    defInt(L"Indicators.PrivacyDots", 1);
    defInt(L"Indicators.PrivacyDotsMic", 1);
    defStr(L"Indicators.PrivacyDotsMicHex", L"#FF9500");
    defInt(L"Indicators.PrivacyDotsCam", 1);
    defStr(L"Indicators.PrivacyDotsCamHex", L"#34C759");

    defInt(L"Modules.Media", 1);
    defInt(L"Modules.MediaAutoExpand", 0);
    defInt(L"Modules.MediaPillClock", 0);
    defInt(L"Modules.Volume", 1);
    defInt(L"Modules.Brightness", 1);
    defInt(L"Modules.CapsLock", 1);
    defInt(L"Modules.Battery", 1);
    defInt(L"Modules.BluetoothIndicator", 1);
    defInt(L"Modules.BluetoothShowBattery", 1);
    defInt(L"Modules.Progress", 1);
    defInt(L"Modules.TimerModule", 1);
    defInt(L"Modules.Clipboard", 1);
    defInt(L"Modules.StatusCountdownProgress", 0);
    defInt(L"Modules.DoNotDisturbIndicator", 1);
    defInt(L"Modules.NotificationRespectDnD", 0);
    defInt(L"Modules.HardwareMonitorModule", 1);
    defInt(L"Modules.GameOverlay", 0);
    defInt(L"Modules.ShowMetricText", 0);
    defInt(L"Modules.Weather", 1);
    defStr(L"Modules.WeatherCity", L"");
    defStr(L"Modules.WeatherLat", L"");
    defStr(L"Modules.WeatherLon", L"");
    defInt(L"Modules.WeatherFahrenheit", 0);
    defInt(L"Modules.MediaTabLyrics", 0);
    defInt(L"Modules.Lyrics", 1);
    defInt(L"Modules.LyricsVisualizer", 1);
    defInt(L"Modules.KaraokeLyrics", 0);
    defInt(L"Modules.KaraokeLetterGlow", 1);
    defInt(L"Modules.LyricsOffsetMs", 0);
    defInt(L"Modules.LyricsOffsetBluetoothMs", 0);
    defInt(L"Modules.LyricsNeighborLinesVisible", 0);
    defInt(L"Modules.LyricsCache", 1);
    defStr(L"Modules.LyricsCacheMaxMB", L"25");
    defStr(L"Modules.Language", L"en");
    defStr(L"Modules.ClockFormat", L"system");
    defInt(L"Modules.ShowSeconds", 0);
    defStr(L"Modules.DateFormat", L"");
    defInt(L"Modules.DateFirst", 0);
    defStr(L"Modules.FirstDayOfWeek", L"auto");
    defInt(L"Modules.QuickLookup", 1);
    defInt(L"Modules.FileTrayModule", 1);
    defInt(L"Modules.FileTrayMaxItems", 10);
    defStr(L"Modules.FileTrayNavigation", L"pager");
    defInt(L"Modules.FileTrayPersist", 1);
    defStr(L"Modules.MediaExpandBlocklist", L"");
    defInt(L"Modules.GameOverlayShowFps", 1);
    defInt(L"Modules.GameOverlayShowCpu", 1);
    defInt(L"Modules.GameOverlayShowGpu", 1);
    defInt(L"Modules.GameOverlayShowRam", 1);
    defInt(L"Modules.GameOverlayShowDisk", 1);
    defInt(L"Modules.GameOverlayCompact", 0);
    defInt(L"Modules.SongRecognition", 1);
    defStr(L"Modules.SongRecognitionSource", L"system");
    defStr(L"Modules.SongRecognitionSeconds", L"8");

    defInt(L"Shortcuts.HideShowHotkeyEnabled", 1);
    defStr(L"Shortcuts.HideShowModifiers", L"ctrl_alt");
    defStr(L"Shortcuts.HideShowKey", L"D");
    defStr(L"Shortcuts.LookupModifiers", L"ctrl_alt");
    defStr(L"Shortcuts.LookupKey", L"Space");
    defStr(L"Shortcuts.SongIdModifiers", L"ctrl_alt");
    defStr(L"Shortcuts.SongIdKey", L"R");

    // === Notchly v3.0 Exclusive Settings ===
    defStr(L"Notchly.Skin", L"obsidian");         // obsidian, glass, intelligence, ambient, tilt3d, aurora2d
    defStr(L"Notchly.TabOrder", L"media,calendar,weather,hardware,files,control,lyrics");
    defInt(L"Notchly.ControlCenterModule", 1);    // macOS Control Center dashboard tab in Island
    defInt(L"Notchly.NotesModule", 1);            // Quick Notes & Reminders
    defInt(L"Notchly.ShamsiCalendar", 0);         // Jalali/Shamsi calendar mode (left-click calendar toggles!)
    defInt(L"Notchly.SmartCopy", 1);              // Smart Copy (Gregorian<->Shamsi, Math, Hex Color, URL)
    defInt(L"Notchly.AdaptivePerfMode", 1);       // Auto-throttle FPS & glow effects under heavy CPU/GPU load
    defInt(L"Notchly.SuppressYouTubeShorts", 1);  // Suppress YouTube / Shorts / TikTok transient video popups
    defInt(L"Notchly.AutoHideOnVideo", 1);        // Auto-hide island while watching YouTube / Anime / Video players
    defInt(L"Notchly.LaunchAtStartup", 0);        // HKCU Run entry
    defInt(L"Notchly.AutoCheckUpdates", 1);       // GitHub Releases auto-updater
    defInt(L"Notchly.SilentAutoUpdate", 1);       // Automatically download & silent-install (/S) new releases
}

inline void EnsureInitializedUnlocked(StoreData& s) {
    if (s.initialized) return;
    wchar_t appData[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, appData))) {
        s.storageDir = std::wstring(appData) + L"\\Notchly";
    } else {
        s.storageDir = L".\\NotchlyData";
    }
    CreateDirectoryW(s.storageDir.c_str(), nullptr);
    SeedDefaultsUnlocked(s);
    LoadFlatJsonObject(s.storageDir + L"\\settings.json", &s.strings, &s.ints);
    LoadFlatJsonObject(s.storageDir + L"\\state.json", nullptr, &s.stateInts);
    s.initialized = true;
}

inline void SaveSettings() {
    auto& s = Get();
    std::lock_guard<std::mutex> lock(s.mtx);
    EnsureInitializedUnlocked(s);
    std::wstring path = s.storageDir + L"\\settings.json";
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return;
    ofs << "{\n";
    bool first = true;
    std::vector<std::wstring> strKeys;
    strKeys.reserve(s.strings.size());
    for (const auto& kv : s.strings) strKeys.push_back(kv.first);
    std::sort(strKeys.begin(), strKeys.end());
    for (const auto& k : strKeys) {
        if (!first) ofs << ",\n";
        first = false;
        ofs << "  \"" << EscapeJson(WideToUtf8(k)) << "\": \"" << EscapeJson(WideToUtf8(s.strings[k])) << "\"";
    }
    std::vector<std::wstring> intKeys;
    intKeys.reserve(s.ints.size());
    for (const auto& kv : s.ints) intKeys.push_back(kv.first);
    std::sort(intKeys.begin(), intKeys.end());
    for (const auto& k : intKeys) {
        if (!first) ofs << ",\n";
        first = false;
        ofs << "  \"" << EscapeJson(WideToUtf8(k)) << "\": " << s.ints[k];
    }
    ofs << "\n}\n";
}

inline void SaveStateUnlocked(StoreData& s) {
    std::wstring path = s.storageDir + L"\\state.json";
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return;
    ofs << "{\n";
    bool first = true;
    for (const auto& kv : s.stateInts) {
        if (!first) ofs << ",\n";
        first = false;
        ofs << "  \"" << EscapeJson(WideToUtf8(kv.first)) << "\": " << kv.second;
    }
    ofs << "\n}\n";
}

inline std::wstring GetString(const wchar_t* name, const wchar_t* defVal = L"") {
    auto& s = Get();
    std::lock_guard<std::mutex> lock(s.mtx);
    EnsureInitializedUnlocked(s);
    auto it = s.strings.find(name);
    return (it != s.strings.end()) ? it->second : std::wstring(defVal);
}

inline int GetInt(const wchar_t* name, int defVal = 0) {
    auto& s = Get();
    std::lock_guard<std::mutex> lock(s.mtx);
    EnsureInitializedUnlocked(s);
    auto it = s.ints.find(name);
    return (it != s.ints.end()) ? it->second : defVal;
}

inline void SetString(const wchar_t* name, const std::wstring& val) {
    auto& s = Get();
    std::lock_guard<std::mutex> lock(s.mtx);
    EnsureInitializedUnlocked(s);
    s.strings[name] = val;
}

inline void SetInt(const wchar_t* name, int val) {
    auto& s = Get();
    std::lock_guard<std::mutex> lock(s.mtx);
    EnsureInitializedUnlocked(s);
    s.ints[name] = val;
}

inline std::wstring GetStorageDir() {
    auto& s = Get();
    std::lock_guard<std::mutex> lock(s.mtx);
    EnsureInitializedUnlocked(s);
    return s.storageDir;
}

} // namespace NotchlyStore

// ============================================================================
// Windhawk API Shim Functions (used directly by notchly_island.cpp)
// ============================================================================
inline void Wh_Log(PCWSTR fmt, ...) {
#ifdef _DEBUG
    wchar_t buf[1024];
    va_list args;
    va_start(args, fmt);
    _vsnwprintf_s(buf, ARRAYSIZE(buf), _TRUNCATE, fmt, args);
    va_end(args);
    OutputDebugStringW(L"[Notchly] ");
    OutputDebugStringW(buf);
    OutputDebugStringW(L"\n");
#else
    (void)fmt;
#endif
}

inline int Wh_GetIntSetting(PCWSTR name, ...) {
    return NotchlyStore::GetInt(name, 0);
}

inline PCWSTR Wh_GetStringSetting(PCWSTR name, ...) {
    std::wstring val = NotchlyStore::GetString(name, L"");
    wchar_t* copy = new wchar_t[val.size() + 1];
    std::wmemcpy(copy, val.c_str(), val.size() + 1);
    return copy;
}

inline void Wh_FreeStringSetting(PCWSTR value) {
    delete[] value;
}

inline int Wh_GetIntValue(PCWSTR name, int defaultValue) {
    auto& s = NotchlyStore::Get();
    std::lock_guard<std::mutex> lock(s.mtx);
    NotchlyStore::EnsureInitializedUnlocked(s);
    auto it = s.stateInts.find(name);
    return (it != s.stateInts.end()) ? it->second : defaultValue;
}

inline BOOL Wh_SetIntValue(PCWSTR name, int value) {
    auto& s = NotchlyStore::Get();
    std::lock_guard<std::mutex> lock(s.mtx);
    NotchlyStore::EnsureInitializedUnlocked(s);
    s.stateInts[name] = value;
    NotchlyStore::SaveStateUnlocked(s);
    return TRUE;
}

inline size_t Wh_GetModStoragePath(PWSTR buffer, size_t bufferSize) {
    std::wstring dir = NotchlyStore::GetStorageDir();
    if (!buffer || bufferSize == 0) return dir.size();
    if (dir.size() + 1 > bufferSize) return 0;
    std::wmemcpy(buffer, dir.c_str(), dir.size() + 1);
    return dir.size();
}
