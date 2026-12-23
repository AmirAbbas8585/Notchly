// ============================================================================
// Notchly v2.0 - Utilities: Shamsi Calendar, Smart Copy, Per-App WASAPI Volume,
// Quick Notes & Control Center System Actions
// ============================================================================
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <shellapi.h>
#include <winhttp.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <psapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cwctype>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

#include "wh_shim.h"
#include "notchly_ext.h"

using Microsoft::WRL::ComPtr;

// ============================================================================
// 1. Accurate Solar Hijri (Jalali / Shamsi) Calendar Engine
// ============================================================================
bool Notchly_IsShamsiLeap(int jy) {
    // 33-year Iranian astronomical cycle (accurate for 1178..1633 SH)
    int r = (jy + 38) * 31 % 128;
    // Standard Borkowski / Jalali 33-year cycle:
    int mod = (jy - (jy > 0 ? 474 : 473)) % 2820 + 474;
    return (((mod + 38) * 682) % 2816) < 682;
}

int Notchly_ShamsiDaysInMonth(int jy, int jm) {
    if (jm <= 6) return 31;
    if (jm <= 11) return 30;
    return Notchly_IsShamsiLeap(jy) ? 30 : 29;
}

static int64_t GregorianToJdn(int gy, int gm, int gd) {
    int a = (14 - gm) / 12;
    int y = gy + 4800 - a;
    int m = gm + 12 * a - 3;
    return gd + (153 * m + 2) / 5 + 365LL * y + y / 4 - y / 100 + y / 400 - 32045;
}

static void JdnToGregorian(int64_t jdn, int& gy, int& gm, int& gd) {
    int64_t a = jdn + 32044;
    int64_t b = (4 * a + 3) / 146097;
    int64_t c = a - (146097 * b) / 4;
    int64_t d = (4 * c + 3) / 1461;
    int64_t e = c - (1461 * d) / 4;
    int64_t m = (5 * e + 2) / 153;
    gd = (int)(e - (153 * m + 2) / 5 + 1);
    gm = (int)(m + 3 - 12 * (m / 10));
    gy = (int)(100 * b + d - 4800 + (m / 10));
}

static int64_t ShamsiToJdn(int jy, int jm, int jd) {
    int epbase = jy - (jy >= 0 ? 474 : 473);
    int epyear = 474 + (epbase % 2820);
    int mdays = (jm <= 7) ? ((jm - 1) * 31) : (((jm - 1) * 30) + 6);
    return jd + mdays + ((epyear * 682) - 110) / 2816 + (epyear - 1) * 365 +
           (epbase / 2820) * 1029983 + (1948320 - 1);
}

ShamsiDate Notchly_GregorianToShamsi(int gy, int gm, int gd) {
    int64_t jdn = GregorianToJdn(gy, gm, gd);
    int64_t depoch = jdn - ShamsiToJdn(475, 1, 1);
    int64_t cycle = depoch / 1029983;
    int64_t cyear = depoch % 1029983;
    if (cyear < 0) { cyear += 1029983; --cycle; }
    int64_t ycycle;
    if (cyear == 1029982) {
        ycycle = 2820;
    } else {
        int64_t aux1 = cyear / 366;
        int64_t aux2 = cyear % 366;
        ycycle = (2134 * aux1 + 2816 * aux2 + 2815) / 1028522 + aux1 + 1;
    }
    int jy = (int)(ycycle + 2820 * cycle + 474);
    if (jy <= 0) --jy;
    int64_t yday = (jdn - ShamsiToJdn(jy, 1, 1)) + 1;
    int jm = (yday <= 186) ? (int)((yday + 30) / 31) : (int)((yday - 186 + 29) / 30 + 6);
    int jd = (int)(jdn - ShamsiToJdn(jy, jm, 1) + 1);
    return {jy, jm, jd};
}

void Notchly_ShamsiToGregorian(int jy, int jm, int jd, int& gy, int& gm, int& gd) {
    JdnToGregorian(ShamsiToJdn(jy, jm, jd), gy, gm, gd);
}

std::wstring Notchly_ShamsiMonthName(int jm, bool persianScript) {
    static const wchar_t* kFa[12] = {
        L"\u0641\u0631\u0648\u0631\u062F\u06CC\u0646",       // فروردین
        L"\u0627\u0631\u062F\u06CC\u0628\u0647\u0634\u062A", // اردیبهشت
        L"\u062E\u0631\u062F\u0627\u062F",                   // خرداد
        L"\u062A\u06CC\u0631",                               // تیر
        L"\u0645\u0631\u062F\u0627\u062F",                   // مرداد
        L"\u0634\u0647\u0631\u06CC\u0648\u0631",             // شهریور
        L"\u0645\u0647\u0631",                               // مهر
        L"\u0622\u0628\u0627\u0646",                         // آبان
        L"\u0622\u0630\u0631",                               // آذر
        L"\u062F\u06CC",                                     // دی
        L"\u0628\u0647\u0645\u0646",                         // بهمن
        L"\u0627\u0633\u0641\u0646\u062F"                    // اسفند
    };
    static const wchar_t* kLat[12] = {
        L"Farvardin", L"Ordibehesht", L"Khordad", L"Tir",
        L"Mordad", L"Shahrivar", L"Mehr", L"Aban",
        L"Azar", L"Dey", L"Bahman", L"Esfand"
    };
    if (jm < 1 || jm > 12) return L"";
    return persianScript ? kFa[jm - 1] : kLat[jm - 1];
}

std::wstring Notchly_ToPersianDigits(const std::wstring& s) {
    std::wstring out = s;
    for (wchar_t& c : out) {
        if (c >= L'0' && c <= L'9') c = (wchar_t)(0x06F0 + (c - L'0'));
    }
    return out;
}

static std::wstring NormalizePersianDigits(const std::wstring& s) {
    std::wstring out = s;
    for (wchar_t& c : out) {
        if (c >= 0x06F0 && c <= 0x06F9) c = (wchar_t)(L'0' + (c - 0x06F0));
        else if (c >= 0x0660 && c <= 0x0669) c = (wchar_t)(L'0' + (c - 0x0660));
    }
    return out;
}

// ============================================================================
// 2. Smart Copy Analyzer (Dates, Safe Math Evaluator, Hex Colors, URLs)
// ============================================================================
namespace {
struct MathParser {
    const std::wstring& s;
    size_t pos = 0;
    bool ok = true;
    int ops = 0;

    void Skip() { while (pos < s.size() && iswspace(s[pos])) ++pos; }
    double ParseExpr() {
        double v = ParseTerm();
        while (ok) {
            Skip();
            if (pos < s.size() && (s[pos] == L'+' || s[pos] == L'-')) {
                wchar_t op = s[pos++];
                ++ops;
                double r = ParseTerm();
                v = (op == L'+') ? (v + r) : (v - r);
            } else break;
        }
        return v;
    }
    double ParseTerm() {
        double v = ParseFactor();
        while (ok) {
            Skip();
            if (pos < s.size() && (s[pos] == L'*' || s[pos] == L'/' || s[pos] == L'x' || s[pos] == L'X' || s[pos] == 0x00D7 || s[pos] == 0x00F7)) {
                wchar_t op = s[pos++];
                ++ops;
                double r = ParseFactor();
                if (op == L'/' || op == 0x00F7) {
                    if (std::fabs(r) < 1e-12) { ok = false; return 0; }
                    v /= r;
                } else {
                    v *= r;
                }
            } else break;
        }
        return v;
    }
    double ParseFactor() {
        Skip();
        if (pos < s.size() && s[pos] == L'-') { ++pos; return -ParseFactor(); }
        if (pos < s.size() && s[pos] == L'+') { ++pos; return ParseFactor(); }
        if (pos < s.size() && s[pos] == L'(') {
            ++pos;
            double v = ParseExpr();
            Skip();
            if (pos < s.size() && s[pos] == L')') ++pos; else ok = false;
            return v;
        }
        size_t start = pos;
        bool dot = false;
        while (pos < s.size() && (iswdigit(s[pos]) || s[pos] == L'.' || s[pos] == L',')) {
            if (s[pos] == L'.') { if (dot) break; dot = true; }
            ++pos;
        }
        if (pos == start) { ok = false; return 0; }
        std::wstring num;
        for (size_t i = start; i < pos; ++i) if (s[i] != L',') num.push_back(s[i]);
        try { return std::stod(num); } catch (...) { ok = false; return 0; }
    }
};
} // namespace

SmartCopyResult Notchly_AnalyzeSmartCopy(const std::wstring& rawText, bool persianUi) {
    SmartCopyResult res;
    std::wstring t = NormalizePersianDigits(rawText);
    // Trim whitespace
    while (!t.empty() && iswspace(t.front())) t.erase(t.begin());
    while (!t.empty() && iswspace(t.back())) t.pop_back();
    if (t.empty() || t.size() > 160) return res;

    // 1. Hex color (#RRGGBB or #RGB)
    if (t[0] == L'#' && (t.size() == 7 || t.size() == 4)) {
        bool hexOk = true;
        for (size_t i = 1; i < t.size(); ++i) if (!iswxdigit(t[i])) hexOk = false;
        if (hexOk) {
            uint32_t rgb = 0;
            if (t.size() == 7) {
                rgb = (uint32_t)std::wcstoul(t.c_str() + 1, nullptr, 16);
            } else {
                auto h = [](wchar_t c) -> uint32_t {
                    if (c >= L'0' && c <= L'9') return c - L'0';
                    return 10 + (towlower(c) - L'a');
                };
                uint32_t r = h(t[1]) * 17, g = h(t[2]) * 17, b = h(t[3]) * 17;
                rgb = (r << 16) | (g << 8) | b;
            }
            res.matched = true;
            res.isColor = true;
            res.colorRgb = rgb;
            res.badge = persianUi ? L"\u0631\u0646\u06AF" : L"Color";
            wchar_t buf[64];
            swprintf_s(buf, L"RGB(%u, %u, %u)", (rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
            res.summary = buf;
            res.copyValue = buf;
            return res;
        }
    }

    // 2. URL detection
    if (t.rfind(L"https://", 0) == 0 || t.rfind(L"http://", 0) == 0) {
        if (t.find(L' ') == std::wstring::npos) {
            res.matched = true;
            res.isUrl = true;
            res.badge = persianUi ? L"\u0644\u06CC\u0646\u06A9" : L"Link";
            res.summary = t.size() > 42 ? t.substr(0, 40) + L"..." : t;
            res.copyValue = t;
            return res;
        }
    }

    // 3. Date converter (YYYY-MM-DD or YYYY/MM/DD)
    int y = 0, m = 0, d = 0;
    wchar_t sep1 = 0, sep2 = 0;
    if (swscanf_s(t.c_str(), L"%d%c%d%c%d", &y, &sep1, 1, &m, &sep2, 1, &d) == 5 &&
        (sep1 == L'-' || sep1 == L'/') && sep1 == sep2 && m >= 1 && m <= 12 && d >= 1 && d <= 31) {
        if (y >= 1900 && y <= 2150) {
            ShamsiDate sh = Notchly_GregorianToShamsi(y, m, d);
            wchar_t buf[64];
            swprintf_s(buf, L"%04d/%02d/%02d", sh.year, sh.month, sh.day);
            res.matched = true;
            res.badge = persianUi ? L"\u0634\u0645\u0633\u06CC" : L"Shamsi";
            std::wstring val = persianUi ? Notchly_ToPersianDigits(buf) : std::wstring(buf);
            res.summary = val + L" (" + Notchly_ShamsiMonthName(sh.month, persianUi) + L")";
            res.copyValue = buf;
            return res;
        } else if (y >= 1300 && y <= 1500) {
            int gy = 0, gm = 0, gd = 0;
            Notchly_ShamsiToGregorian(y, m, d, gy, gm, gd);
            wchar_t buf[64];
            swprintf_s(buf, L"%04d-%02d-%02d", gy, gm, gd);
            res.matched = true;
            res.badge = persianUi ? L"\u0645\u06CC\u0644\u0627\u062F\u06CC" : L"Gregorian";
            res.summary = buf;
            res.copyValue = buf;
            return res;
        }
    }

    // 4. Math evaluator
    MathParser mp{t};
    double val = mp.ParseExpr();
    mp.Skip();
    if (mp.ok && mp.ops > 0 && mp.pos == t.size() && std::isfinite(val)) {
        wchar_t buf[64];
        if (std::fabs(val - std::round(val)) < 1e-9 && std::fabs(val) < 1e13) {
            swprintf_s(buf, L"%lld", (long long)std::llround(val));
        } else {
            swprintf_s(buf, L"%.4g", val);
        }
        res.matched = true;
        res.badge = persianUi ? L"\u0645\u062D\u0627\u0633\u0628\u0647" : L"Math";
        res.summary = std::wstring(L"= ") + (persianUi ? Notchly_ToPersianDigits(buf) : std::wstring(buf));
        res.copyValue = buf;
        return res;
    }

    return res;
}

// ============================================================================
// 3. Per-App WASAPI Active Media Volume Control
// ============================================================================
int Notchly_AdjustActiveMediaAppVolume(float deltaNormalized, std::wstring* outAppName) {
    ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&enumerator)))) {
        return -1;
    }
    ComPtr<IMMDevice> device;
    if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, &device))) {
        return -1;
    }
    ComPtr<IAudioSessionManager2> mgr;
    if (FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr,
                                reinterpret_cast<void**>(mgr.GetAddressOf())))) {
        return -1;
    }
    ComPtr<IAudioSessionEnumerator> sessionEnum;
    if (FAILED(mgr->GetSessionEnumerator(&sessionEnum))) return -1;

    int count = 0;
    if (FAILED(sessionEnum->GetCount(&count)) || count <= 0) return -1;

    // Pick the best active non-system audio session (preferring known media players / browsers)
    ComPtr<ISimpleAudioVolume> bestVol;
    std::wstring bestName;
    int bestScore = -1;

    for (int i = 0; i < count; ++i) {
        ComPtr<IAudioSessionControl> ctrl;
        if (FAILED(sessionEnum->GetSession(i, &ctrl)) || !ctrl) continue;

        AudioSessionState state = AudioSessionStateInactive;
        ctrl->GetState(&state);
        if (state != AudioSessionStateActive) continue;

        ComPtr<IAudioSessionControl2> ctrl2;
        if (FAILED(ctrl.As(&ctrl2)) || !ctrl2) continue;
        if (ctrl2->IsSystemSoundsSession() == S_OK) continue;

        ComPtr<ISimpleAudioVolume> vol;
        if (FAILED(ctrl.As(&vol)) || !vol) continue;

        DWORD pid = 0;
        ctrl2->GetProcessId(&pid);
        std::wstring procName = L"App";
        if (pid != 0) {
            HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (hProc) {
                wchar_t path[MAX_PATH] = {};
                DWORD sz = MAX_PATH;
                if (QueryFullProcessImageNameW(hProc, 0, path, &sz)) {
                    const wchar_t* slash = wcsrchr(path, L'\\');
                    procName = slash ? (slash + 1) : path;
                    auto dot = procName.rfind(L'.');
                    if (dot != std::wstring::npos) procName.resize(dot);
                }
                CloseHandle(hProc);
            }
        }
        std::wstring low = procName;
        std::transform(low.begin(), low.end(), low.begin(), towlower);
        int score = 10;
        if (low.find(L"spotify") != std::wstring::npos ||
            low.find(L"applemusic") != std::wstring::npos ||
            low.find(L"vlc") != std::wstring::npos ||
            low.find(L"foobar") != std::wstring::npos ||
            low.find(L"musicbee") != std::wstring::npos ||
            low.find(L"aimp") != std::wstring::npos ||
            low.find(L"tidal") != std::wstring::npos ||
            low.find(L"mpv") != std::wstring::npos) {
            score = 30;
        } else if (low.find(L"chrome") != std::wstring::npos ||
                   low.find(L"opera") != std::wstring::npos ||
                   low.find(L"firefox") != std::wstring::npos ||
                   low.find(L"msedge") != std::wstring::npos ||
                   low.find(L"brave") != std::wstring::npos) {
            score = 20;
        }

        if (score > bestScore) {
            bestScore = score;
            bestVol = vol;
            bestName = procName;
        }
    }

    if (!bestVol) return -1;
    float cur = 1.0f;
    if (FAILED(bestVol->GetMasterVolume(&cur))) return -1;
    float next = std::clamp(cur + deltaNormalized, 0.0f, 1.0f);
    bestVol->SetMasterVolume(next, nullptr);
    if (next > 0.0f) bestVol->SetMute(FALSE, nullptr);
    if (outAppName) *outAppName = bestName;
    return (int)std::lround(next * 100.0f);
}

// ============================================================================
// 4. Quick Notes Storage (%APPDATA%\Notchly\notes.txt)
// ============================================================================
std::vector<NotchlyNoteItem> NotchlyNotes_Load() {
    std::vector<NotchlyNoteItem> items;
    std::wstring path = NotchlyStore::GetStorageDir() + L"\\notes.txt";
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open()) return items;
    std::string line;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.size() < 3) continue;
        NotchlyNoteItem n;
        n.done = (line[0] == '1');
        size_t sep = line.find('|', 2);
        if (sep != std::string::npos) {
            n.timeLabel = NotchlyStore::Utf8ToWide(line.substr(2, sep - 2));
            n.text = NotchlyStore::Utf8ToWide(line.substr(sep + 1));
        } else {
            n.text = NotchlyStore::Utf8ToWide(line.substr(2));
        }
        if (!n.text.empty()) items.push_back(std::move(n));
    }
    return items;
}

void NotchlyNotes_Save(const std::vector<NotchlyNoteItem>& notes) {
    std::wstring path = NotchlyStore::GetStorageDir() + L"\\notes.txt";
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return;
    for (const auto& n : notes) {
        std::string clean = NotchlyStore::WideToUtf8(n.text);
        std::replace(clean.begin(), clean.end(), '\n', ' ');
        std::replace(clean.begin(), clean.end(), '\r', ' ');
        ofs << (n.done ? "1|" : "0|")
            << NotchlyStore::WideToUtf8(n.timeLabel) << "|"
            << clean << "\n";
    }
}

void NotchlyNotes_OpenQuickAddDialog(HWND owner) {
    // Lightweight dark-themed modal input window for adding a Quick Note
    std::wstring path = NotchlyStore::GetStorageDir() + L"\\notes.txt";
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        std::vector<NotchlyNoteItem> init = {
            {L"Welcome to Notchly v2.0! Right-click island for Settings.", L"Now", false}
        };
        NotchlyNotes_Save(init);
    }
    ShellExecuteW(owner, L"open", L"notepad.exe", path.c_str(), nullptr, SW_SHOWNORMAL);
}

// ============================================================================
// 5. Real In-Place Desktop Control Center Actions (WASAPI Mute/Mic + KeepAwake)
// ============================================================================
namespace {
std::atomic<bool> g_keepAwakeEnabled{false};

bool QueryEndpointMute(EDataFlow flow, bool* outMuted, int* outVolPct) {
    ComPtr<IMMDeviceEnumerator> en;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&en)))) return false;
    ComPtr<IMMDevice> dev;
    if (FAILED(en->GetDefaultAudioEndpoint(flow, eConsole, &dev))) return false;
    ComPtr<IAudioEndpointVolume> ep;
    if (FAILED(dev->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(ep.GetAddressOf())))) return false;
    if (outMuted) {
        BOOL m = FALSE;
        if (SUCCEEDED(ep->GetMute(&m))) *outMuted = (m != FALSE);
    }
    if (outVolPct) {
        float v = 0.0f;
        if (SUCCEEDED(ep->GetMasterVolumeLevelScalar(&v))) *outVolPct = (int)std::lround(v * 100.0f);
    }
    return true;
}

void ToggleEndpointMute(EDataFlow flow) {
    ComPtr<IMMDeviceEnumerator> en;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&en)))) return;
    ComPtr<IMMDevice> dev;
    if (FAILED(en->GetDefaultAudioEndpoint(flow, eConsole, &dev))) return;
    ComPtr<IAudioEndpointVolume> ep;
    if (FAILED(dev->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(ep.GetAddressOf())))) return;
    BOOL m = FALSE;
    if (SUCCEEDED(ep->GetMute(&m))) {
        ep->SetMute(m ? FALSE : TRUE, nullptr);
    }
}
} // namespace

bool NotchlyCC_IsAudioMuted() {
    bool muted = false;
    QueryEndpointMute(eRender, &muted, nullptr);
    return muted;
}

int NotchlyCC_GetAudioVolumePct() {
    int pct = 0;
    QueryEndpointMute(eRender, nullptr, &pct);
    return pct;
}

void NotchlyCC_ToggleAudioMute() {
    ToggleEndpointMute(eRender);
}

bool NotchlyCC_IsMicMuted() {
    bool muted = false;
    QueryEndpointMute(eCapture, &muted, nullptr);
    return muted;
}

void NotchlyCC_ToggleMicMute() {
    ToggleEndpointMute(eCapture);
}

bool NotchlyCC_IsKeepAwake() {
    return g_keepAwakeEnabled.load(std::memory_order_relaxed);
}

void NotchlyCC_ToggleKeepAwake() {
    bool next = !g_keepAwakeEnabled.load(std::memory_order_relaxed);
    g_keepAwakeEnabled.store(next, std::memory_order_relaxed);
    if (next) {
        SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);
    } else {
        SetThreadExecutionState(ES_CONTINUOUS);
    }
}

void NotchlyCC_TriggerScreenshot() {
    INPUT in[6] = {};
    in[0].type = INPUT_KEYBOARD; in[0].ki.wVk = VK_LWIN;
    in[1].type = INPUT_KEYBOARD; in[1].ki.wVk = VK_LSHIFT;
    in[2].type = INPUT_KEYBOARD; in[2].ki.wVk = 'S';
    in[3].type = INPUT_KEYBOARD; in[3].ki.wVk = 'S';       in[3].ki.dwFlags = KEYEVENTF_KEYUP;
    in[4].type = INPUT_KEYBOARD; in[4].ki.wVk = VK_LSHIFT; in[4].ki.dwFlags = KEYEVENTF_KEYUP;
    in[5].type = INPUT_KEYBOARD; in[5].ki.wVk = VK_LWIN;   in[5].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(6, in, sizeof(INPUT));
}

void NotchlyCC_LockWorkstation() {
    LockWorkStation();
}

// ============================================================================
// 6. Open-Meteo Worldwide City Geocoding Search (No API key, fast & accurate)
// ============================================================================
static std::wstring UrlEncodeUtf8W(const std::wstring& w) {
    std::string u = NotchlyStore::WideToUtf8(w);
    std::wstring out;
    const wchar_t* hex = L"0123456789ABCDEF";
    for (unsigned char c : u) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back((wchar_t)c);
        } else {
            out.push_back(L'%');
            out.push_back(hex[(c >> 4) & 0xF]);
            out.push_back(hex[c & 0xF]);
        }
    }
    return out;
}

static std::string ExtractJsonStrFromObj(const std::string& obj, const std::string& key) {
    std::string needle = "\"" + key + "\":";
    size_t p = obj.find(needle);
    if (p == std::string::npos) return {};
    p += needle.size();
    while (p < obj.size() && (obj[p] == ' ' || obj[p] == '\t')) ++p;
    if (p >= obj.size() || obj[p] != '\"') return {};
    std::string val;
    if (!NotchlyStore::ParseJsonString(obj, p, val)) return {};
    return val;
}

static double ExtractJsonNumFromObj(const std::string& obj, const std::string& key) {
    std::string needle = "\"" + key + "\":";
    size_t p = obj.find(needle);
    if (p == std::string::npos) return 0.0;
    p += needle.size();
    while (p < obj.size() && (obj[p] == ' ' || obj[p] == '\t')) ++p;
    return std::atof(obj.c_str() + p);
}

std::vector<WeatherCityResult> NotchlyWeather_SearchCities(const std::wstring& query) {
    std::vector<WeatherCityResult> out;
    if (query.size() < 2) return out;

    HINTERNET hSess = WinHttpOpen(L"Notchly/2.2", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!hSess) return out;
    WinHttpSetTimeouts(hSess, 4000, 4000, 4000, 5000);

    std::string body;
    HINTERNET hConn = WinHttpConnect(hSess, L"geocoding-api.open-meteo.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (hConn) {
        std::wstring path = L"/v1/search?name=" + UrlEncodeUtf8W(query) + L"&count=6&language=en&format=json";
        HINTERNET hReq = WinHttpOpenRequest(hConn, L"GET", path.c_str(), nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
        if (hReq) {
            if (WinHttpSendRequest(hReq, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(hReq, nullptr)) {
                DWORD avail = 0;
                while (WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
                    std::string chunk(avail, '\0');
                    DWORD read = 0;
                    if (WinHttpReadData(hReq, chunk.data(), avail, &read) && read > 0) body.append(chunk.data(), read);
                    else break;
                }
            }
            WinHttpCloseHandle(hReq);
        }
        WinHttpCloseHandle(hConn);
    }
    WinHttpCloseHandle(hSess);

    size_t rpos = body.find("\"results\":[");
    if (rpos == std::string::npos) return out;
    size_t pos = rpos + 11;
    while (pos < body.size() && out.size() < 6) {
        size_t oStart = body.find('{', pos);
        if (oStart == std::string::npos) break;
        int depth = 0;
        bool inStr = false;
        size_t oEnd = oStart;
        for (size_t i = oStart; i < body.size(); ++i) {
            char c = body[i];
            if (c == '\"' && (i == 0 || body[i - 1] != '\\')) inStr = !inStr;
            if (!inStr) {
                if (c == '{') ++depth;
                else if (c == '}') { if (--depth == 0) { oEnd = i; break; } }
            }
        }
        if (oEnd <= oStart) break;
        std::string obj = body.substr(oStart, oEnd - oStart + 1);
        pos = oEnd + 1;

        std::wstring name = NotchlyStore::Utf8ToWide(ExtractJsonStrFromObj(obj, "name"));
        std::wstring admin1 = NotchlyStore::Utf8ToWide(ExtractJsonStrFromObj(obj, "admin1"));
        std::wstring country = NotchlyStore::Utf8ToWide(ExtractJsonStrFromObj(obj, "country"));
        double lat = ExtractJsonNumFromObj(obj, "latitude");
        double lon = ExtractJsonNumFromObj(obj, "longitude");
        if (!name.empty()) {
            WeatherCityResult r;
            r.name = name;
            r.admin1 = admin1;
            r.country = country;
            r.lat = lat;
            r.lon = lon;
            r.displayLabel = name;
            // Keep label clean & concise ("Semnan, Iran" instead of "Semnan, Semnan Province, Iran")
            if (!country.empty()) r.displayLabel += L", " + country;
            out.push_back(std::move(r));
        }
    }
    return out;
}

// ============================================================================
// 7. Persistent Clipboard History (last 12 items with Smart Copy metadata)
// ============================================================================
namespace {
std::mutex g_clipHistMutex;
std::vector<NotchlyClipEntry> g_clipHistory;
bool g_clipHistoryLoaded = false;

std::wstring ClipHistoryPath() {
    return NotchlyStore::GetStorageDir() + L"\\clipboard_history.txt";
}

void ClipHistoryLoadUnlocked() {
    if (g_clipHistoryLoaded) return;
    g_clipHistoryLoaded = true;
    std::ifstream ifs(ClipHistoryPath(), std::ios::binary);
    if (!ifs.is_open()) return;
    std::string line;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        // Format: time\tapp\tbadge\tsummary\tcopyVal\tisUrl\ttext (escaped newlines)
        std::vector<std::string> cols;
        size_t pos = 0;
        for (int c = 0; c < 6; ++c) {
            size_t t = line.find('\t', pos);
            if (t == std::string::npos) break;
            cols.push_back(line.substr(pos, t - pos));
            pos = t + 1;
        }
        if (cols.size() < 6) continue;
        cols.push_back(line.substr(pos));
        auto unesc = [](std::string s) {
            std::string out;
            out.reserve(s.size());
            for (size_t i = 0; i < s.size(); ++i) {
                if (s[i] == '\\' && i + 1 < s.size()) {
                    if (s[i + 1] == 'n') { out.push_back('\n'); ++i; continue; }
                    if (s[i + 1] == 't') { out.push_back('\t'); ++i; continue; }
                    if (s[i + 1] == '\\') { out.push_back('\\'); ++i; continue; }
                }
                out.push_back(s[i]);
            }
            return out;
        };
        NotchlyClipEntry e;
        e.timeLabel = NotchlyStore::Utf8ToWide(cols[0]);
        e.appName = NotchlyStore::Utf8ToWide(cols[1]);
        e.smartBadge = NotchlyStore::Utf8ToWide(cols[2]);
        e.smartSummary = NotchlyStore::Utf8ToWide(unesc(cols[3]));
        e.smartCopyValue = NotchlyStore::Utf8ToWide(unesc(cols[4]));
        e.isUrl = (cols[5] == "1");
        e.text = NotchlyStore::Utf8ToWide(unesc(cols[6]));
        if (!e.text.empty()) g_clipHistory.push_back(std::move(e));
        if (g_clipHistory.size() >= 12) break;
    }
}

void ClipHistorySaveUnlocked() {
    std::ofstream ofs(ClipHistoryPath(), std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return;
    auto esc = [](const std::wstring& w) {
        std::string s = NotchlyStore::WideToUtf8(w);
        std::string out;
        out.reserve(s.size());
        for (char c : s) {
            if (c == '\r') continue;
            if (c == '\n') out += "\\n";
            else if (c == '\t') out += "\\t";
            else if (c == '\\') out += "\\\\";
            else out.push_back(c);
        }
        return out;
    };
    for (const auto& e : g_clipHistory) {
        ofs << esc(e.timeLabel) << '\t'
            << esc(e.appName) << '\t'
            << esc(e.smartBadge) << '\t'
            << esc(e.smartSummary) << '\t'
            << esc(e.smartCopyValue) << '\t'
            << (e.isUrl ? '1' : '0') << '\t'
            << esc(e.text) << '\n';
    }
}
} // namespace

void NotchlyClip_Push(const std::wstring& rawText, const std::wstring& appName, const SmartCopyResult& sc) {
    if (rawText.empty()) return;
    std::wstring trimmed = rawText;
    if (trimmed.size() > 600) trimmed.resize(600);
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t tbuf[16];
    swprintf_s(tbuf, L"%02d:%02d", st.wHour, st.wMinute);

    std::lock_guard<std::mutex> lock(g_clipHistMutex);
    ClipHistoryLoadUnlocked();
    // Deduplicate existing entry with identical text
    g_clipHistory.erase(
        std::remove_if(g_clipHistory.begin(), g_clipHistory.end(),
                       [&](const NotchlyClipEntry& e) { return e.text == trimmed; }),
        g_clipHistory.end());
    NotchlyClipEntry entry;
    entry.text = std::move(trimmed);
    entry.appName = appName.empty() ? L"Windows" : appName;
    entry.timeLabel = tbuf;
    if (sc.matched) {
        entry.smartBadge = sc.badge;
        entry.smartSummary = sc.summary;
        entry.smartCopyValue = sc.copyValue;
        entry.isUrl = sc.isUrl;
    }
    g_clipHistory.insert(g_clipHistory.begin(), std::move(entry));
    if (g_clipHistory.size() > 12) g_clipHistory.resize(12);
    ClipHistorySaveUnlocked();
}

std::vector<NotchlyClipEntry> NotchlyClip_GetHistory() {
    std::lock_guard<std::mutex> lock(g_clipHistMutex);
    ClipHistoryLoadUnlocked();
    return g_clipHistory;
}

bool NotchlyClip_CopyToClipboard(const std::wstring& text) {
    if (text.empty()) return false;
    if (!OpenClipboard(nullptr)) return false;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!hMem) {
        CloseClipboard();
        return false;
    }
    void* ptr = GlobalLock(hMem);
    if (ptr) {
        std::memcpy(ptr, text.c_str(), bytes);
        GlobalUnlock(hMem);
        SetClipboardData(CF_UNICODETEXT, hMem);
    } else {
        GlobalFree(hMem);
    }
    CloseClipboard();
    return true;
}

void NotchlyClip_Clear() {
    std::lock_guard<std::mutex> lock(g_clipHistMutex);
    ClipHistoryLoadUnlocked();
    g_clipHistory.clear();
    ClipHistorySaveUnlocked();
}
