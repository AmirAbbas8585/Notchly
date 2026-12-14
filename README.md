<div align="center">

<img src="src-tauri/icons/icon.ico" width="84" alt="Notchly Logo" />

# Notchly v2.0

**A living, hardware-accelerated Dynamic Island, MacBook Notch & optional macOS Floating Dock for Windows 10 & 11.**

Pure native **C++20 + Direct2D / DirectWrite + real Windows DWM Acrylic** — zero Windhawk required, zero WebView2 bloat, **622 KB** one-click installer, silky 60–360Hz spring physics.

[![Release](https://img.shields.io/github/v/release/AmirAbbas8585/Notchly?style=for-the-badge&color=4cc9f0)](https://github.com/AmirAbbas8585/Notchly/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/AmirAbbas8585/Notchly/total?style=for-the-badge&color=a855f7)](https://github.com/AmirAbbas8585/Notchly/releases)
[![Windows](https://img.shields.io/badge/Windows-10%20%2F%2011%20x64-0078D6?style=for-the-badge&logo=windows)](https://github.com/AmirAbbas8585/Notchly/releases/latest)
[![License](https://img.shields.io/badge/License-MIT-30d158?style=for-the-badge)](LICENSE)

[**Download Installer (622 KB)**](https://github.com/AmirAbbas8585/Notchly/releases/latest/download/Notchly-Setup.exe) · [**Portable EXE**](https://github.com/AmirAbbas8585/Notchly/releases/latest/download/Notchly-Portable.exe) · [**All Releases**](https://github.com/AmirAbbas8585/Notchly/releases)

<br />

<img src="docs/hero.jpg" alt="Notchly v2.0 — MacBook Notch, Nebula Skin, Native Settings Studio & Optional macOS Dock" width="100%" />

</div>

---

## Why Notchly v2.0?

Notchly v2.0 was rebuilt from the ground up on a **native C++ / Direct2D** engine (based on the MIT-licensed [Dynamic-Island-for-Windows](https://github.com/devcode90/Dynamic-Island-for-Windows) core) and expanded with clean-room Apple macOS Island & Dock UX plus Notchly's exclusive skins, Persian/Shamsi tools, and a native Settings Studio.

| Feature | Notchly v1 (WebView2) | **Notchly v2.0 (Native Direct2D)** |
| :--- | :---: | :---: |
| **Rendering Engine** | Chromium / WebView2 | **Hardware-accelerated Direct2D / DirectWrite** |
| **Backdrop Blur** | CSS approximation | **Real Windows DWM Blur & Acrylic** |
| **Refresh Rate** | 60 Hz | **Up to 360Hz+ dynamic spring physics (~0% idle CPU)** |
| **Windhawk Required?** | No | **No — 100% standalone `.exe`** |
| **Installer Size** | ~4+ MB | **622 KB (`Notchly-Setup.exe`)** |
| **Shapes** | Pill only | **iPhone Pill · MacBook Notch · Windows 11 Flyout · Strip Mode** |
| **Bottom macOS Dock** | — | **Optional toggleable Direct2D Floating Dock** |

---

## Dashboards & Capabilities

<div align="center">
  <img src="docs/states.jpg" alt="Notchly v2.0 Dashboards: Control Center, Shamsi Calendar, Hardware Monitor, Live Lyrics, Smart Copy, Privacy Dots" width="100%" />
</div>

<br />

### Apple-Grade Island & Media Experience
- **3 Native Shapes + Strip Mode:** Instantly switch between **iPhone Pill**, **MacBook Notch** cutout, **Windows 11 Flyout**, or ultra-thin **Strip Mode** with real DWM Acrylic/Blur glass.
- **Rich SMTC Media Player:** Live spinning album art, smooth timeline scrubber, animated audio spectrum, and cross-source media switching.
- **Per-App Media Volume on Scroll:** Scroll over the collapsed media pill (or `Shift + Scroll`) to adjust **only the active playing app's WASAPI volume** — not your entire Windows master volume.
- **Smart YouTube & Shorts Suppression:** Automatically prevents noisy browser YouTube/Shorts/TikTok videos from popping the island up and down while keeping dedicated music players responsive.
- **Live Karaoke Lyrics + Shazam Song ID:** Synchronized LRCLIB lyrics with word glow, Bluetooth sync offset, disk cache, and built-in audio song recognition (`Ctrl + Alt + R`).

### macOS Control Center & Optional Bottom Dock
- **macOS Control Center Dashboard:** Built right into the island carousel — quick tiles for **Wi-Fi**, **Bluetooth**, **Night Light**, **macOS Dock ON/OFF**, **Screenshot (`Win+Shift+S`)**, and **Settings Studio**.
- **Optional Toggleable Bottom macOS Floating Dock:** A native Direct2D frosted-glass dock at the bottom of your screen with smooth macOS wave hover magnification, live running apps + pinned favorites, active indicator dots, and true fullscreen auto-hide. Turn it **ON or OFF** in 1 click (uses zero CPU/RAM when off).

### Productivity, Privacy & Persian / Shamsi First-Class Support
- **14 Animated Direct2D Skins:** `Nebula`, `Venom`, `Storm Cloud`, `Water`, `Lava`, `Ice`, `Cyber`, `Ember`, `Reactor`, `Crimson`, `Night Sky`, `Aurora`, `Neon Pulse`, and `Clean / Glass`, plus 8 base color palettes.
- **English, Persian (`فارسی`) & Fingilish + Shamsi (Jalali) Calendar:** Full localized UI and native **Solar Hijri (تقویم شمسی)** calendar hero card + month grid.
- **Smart Copy Clipboard Engine:** Automatically detects copied **Gregorian ⇄ Shamsi dates**, **Math equations**, **HEX color codes**, and **URLs** right inside the clipboard toast.
- **Hardware Monitor & Game Overlay:** Live **CPU, GPU, RAM, Disk, Network**, and optional **FPS Game Overlay**.
- **Privacy Dots:** Pulsing **green dot** when your camera is active and **orange dot** when your microphone is in use.
- **File Tray, Focus Timer, Weather & Quick Lookup:** Drag-and-drop persistent file shelf, Pomodoro timer, live weather (`wttr.in`), and instant Quick Lookup (`Ctrl + Alt + Space`).
- **Native Notchly Settings Studio:** Instant-open Win11 dark Direct2D settings window with 6 tabs, live-apply controls, remembered window size, system tray menu, and GitHub Releases update checker.

---

## Quick Start

1. Download [**Notchly-Setup.exe**](https://github.com/AmirAbbas8585/Notchly/releases/latest/download/Notchly-Setup.exe) (one-click per-user installer — no admin rights required) or [**Notchly-Portable.exe**](https://github.com/AmirAbbas8585/Notchly/releases/latest/download/Notchly-Portable.exe).
2. Run **Notchly** — the island appears at the top of your primary monitor, with a tray icon in your system tray.
3. **Scroll** over the expanded island to glide between dashboards (**Media / Clock → Calendar → Weather → Hardware → File Tray → Control Center → Lyrics**).
4. **Right-click** the island or tray icon to open **Notchly Settings Studio**, switch skins/shapes, or toggle the **Bottom macOS Dock**.

### Default Hotkeys
| Shortcut | Action |
| :--- | :--- |
| `Ctrl + Alt + D` | Hide / Show Island (~0% CPU while hidden) |
| `Ctrl + Alt + Space` | Quick Lookup (Dictionary / Wikipedia) |
| `Ctrl + Alt + R` | Identify Playing Song (Shazam) |
| `Scroll on Media Pill` | Adjust Active Media App Volume (WASAPI) |

> **Tip for Blur & Acrylic:** Make sure Windows **Transparency effects** are enabled in `Settings → Personalization → Colors → Transparency effects` so DWM Acrylic glass renders cleanly behind the pill.

---

## Building From Source

Requires **Visual Studio 2022** (Desktop development with C++) and the **Windows 11 SDK**:

```bat
git clone https://github.com/AmirAbbas8585/Notchly.git
cd Notchly\src-native
build.bat
```

Output binary is produced at `dist\Notchly.exe` (~1.4 MB, statically linked `/MT`).

---

## Credits & License

Notchly is open-source under the [**MIT License**](LICENSE).

- Core native Direct2D island engine based on [**Dynamic-Island-for-Windows**](https://github.com/devcode90/Dynamic-Island-for-Windows) by **Himanshu (`devcode90`)** (MIT License).
- Clean-room macOS Notch, Control Center, and optional Floating Dock UX inspired by Apple macOS and community projects like **Mac Island Dock**.
- Early v1 inspiration from [**Peeky**](https://github.com/raminturne/peeky) by **raminturne** (MIT License).
