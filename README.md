<div align="center">

<img src="src-tauri/icons/icon.ico" width="84" alt="Notchly Logo" />

# Notchly v2.1

**A living, hardware-accelerated Dynamic Island & MacBook Notch for Windows 10 & 11.**

Pure native **C++20 + Direct2D / DirectWrite + real Windows DWM Acrylic** — zero Windhawk required, zero WebView2 bloat, **622 KB** one-click installer, silky 60–360Hz spring physics.

[![Release](https://img.shields.io/github/v/release/AmirAbbas8585/Notchly?style=for-the-badge&color=4cc9f0)](https://github.com/AmirAbbas8585/Notchly/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/AmirAbbas8585/Notchly/total?style=for-the-badge&color=a855f7)](https://github.com/AmirAbbas8585/Notchly/releases)
[![Windows](https://img.shields.io/badge/Windows-10%20%2F%2011%20x64-0078D6?style=for-the-badge&logo=windows)](https://github.com/AmirAbbas8585/Notchly/releases/latest)
[![License](https://img.shields.io/badge/License-MIT-30d158?style=for-the-badge)](LICENSE)

[**Download Installer (622 KB)**](https://github.com/AmirAbbas8585/Notchly/releases/latest/download/Notchly-Setup.exe) · [**Portable EXE**](https://github.com/AmirAbbas8585/Notchly/releases/latest/download/Notchly-Portable.exe) · [**All Releases**](https://github.com/AmirAbbas8585/Notchly/releases)

<br />

<img src="docs/hero.jpg" alt="Notchly v2.1 — MacBook Notch, Animated Skins & Native Settings Studio" width="100%" />

</div>

---

## Why Notchly v2.1?

Notchly is built on a pure native **C++ / Direct2D** engine (based on the MIT-licensed [Dynamic-Island-for-Windows](https://github.com/devcode90/Dynamic-Island-for-Windows) core) and enhanced with clean-room Apple macOS Control Center UX, bespoke procedural animated skins, smart video/anime auto-hide, Persian & Shamsi calendar support, and an Apple-grade native Settings Studio.

| Feature | Notchly v1 (WebView2) | **Notchly v2.1 (Native Direct2D)** |
| :--- | :---: | :---: |
| **Rendering Engine** | Chromium / WebView2 | **Hardware-accelerated Direct2D / DirectWrite** |
| **Backdrop Blur** | CSS approximation | **Real Windows DWM Blur & Acrylic** |
| **Refresh Rate** | 60 Hz | **Up to 360Hz+ dynamic spring physics (~0% idle CPU)** |
| **Windhawk Required?** | No | **No — 100% standalone `.exe`** |
| **Installer Size** | ~4+ MB | **622 KB (`Notchly-Setup.exe`)** |
| **Shapes** | Pill only | **iPhone Pill · MacBook Notch · Windows 11 Flyout · Strip Mode** |
| **Auto-Hide & Video Mode** | Basic hover | **Top-edge Peek Hover + Smart YouTube / Anime / Video Player Auto-Hide** |

---

## Dashboards & Capabilities

<div align="center">
  <img src="docs/states.jpg" alt="Notchly v2.1 Dashboards: Control Center, Shamsi Calendar, Hardware Monitor, Live Lyrics, Smart Copy, Privacy Dots" width="100%" />
</div>

<br />

### Apple-Grade Island, Auto-Hide & Media
- **3 Native Shapes + Strip Mode:** Switch instantaneously between **iPhone Pill**, **MacBook Notch** cutout, **Windows 11 Flyout**, or ultra-thin **Strip Mode** with real DWM Acrylic/Blur glass.
- **Top-Edge Peek Auto-Hide:** Choose `Always On`, `Hover Top Edge` (slides down smoothly whenever your cursor touches the top screen edge), or idle timers (`3s` / `5s` / `10s`).
- **Smart Video & Anime Auto-Hide:** Automatically hides the island out of your way whenever you watch YouTube, anime sites (Crunchyroll, HiAnime, Aparat, Filimo, Namava, Netflix, Twitch), or local video players (**VLC, PotPlayer, MPV, MPC-HC, KMPlayer, Stremio, Plex**) — even outside fullscreen! (Audio apps like Spotify & YouTube Music stay active.)
- **Rich SMTC Media Player + Per-App Volume Scroll:** Live spinning album art, smooth timeline scrubber, audio spectrum, cross-source switching, and **WASAPI per-app media volume** when scrolling on the collapsed pill.
- **Live Karaoke Lyrics + Shazam Song ID:** Synchronized LRCLIB lyrics with word glow, Bluetooth sync offset, disk cache, and built-in song recognition (`Ctrl + Alt + R`).

### macOS Bento Control Center & 6 Signature Procedural Skins
- **macOS Bento Control Center:** Crisp Direct2D vector icons for **Wi-Fi**, **Bluetooth**, **Night Light**, **Auto-Hide Toggle**, **Screenshot (`Win+Shift+S`)**, **Lock (`Win+L`)**, and **Settings Studio**.
- **6 Signature Animated Direct2D Skins (+ Apple Glass):**
  - **Apple Intelligence (Prism):** 360° rotating liquid rainbow light border around the pill/notch.
  - **Cosmic Nebula:** Deep space aurora clouds + 22 twinkling animated starfield particles.
  - **Northern Lights (Aurora):** 3 layered flowing sinusoidal aurora curtain ribbons.
  - **Cyberpunk Grid:** Synthwave magenta/cyan flares + animated neon scanline grid.
  - **Molten Ember:** Glowing volcanic floor + 18 rising animated fire sparks.
  - **Liquid Ocean:** Layered animated sinusoidal ocean waves with shimmering aqua crests.

### Productivity, Weather, Privacy & Persian / Shamsi Support
- **Click-to-Switch Shamsi ⇄ Gregorian Calendar:** Left-click directly on the Calendar dashboard anytime to flip between **Solar Hijri (تقویم شمسی)** and **Gregorian** calendars, with full **Persian (`فارسی`)**, **Fingilish**, and **English** UI.
- **VPN-Safe Weather Dashboard:** Displays exact `City, Country` and lets you pick your real city directly in **Settings Studio → Modules & Weather** (`Auto IP`, `Tehran`, `Mashhad`, `Isfahan`, `Shiraz`, `Tabriz`, `Karaj`, `Ahvaz`) so VPN IPs never show the wrong weather.
- **Smart Copy Clipboard Engine:** Auto-detects copied **Gregorian ⇄ Shamsi dates**, **Math equations**, **HEX colors**, and **URLs**.
- **Hardware Monitor, Game Overlay & Privacy Dots:** Live **CPU, GPU, RAM, Disk, Network**, optional **FPS Game Overlay**, pulsing **green Camera** & **orange Mic** privacy dots, drag-and-drop **File Tray**, **Focus Timer**, and **Quick Lookup** (`Ctrl + Alt + Space`).
- **Native Direct2D Notchly Studio:** Instant-open 5-tab Win11 dark settings studio with custom sidebar vector icons, live mini-capsule preview, illustrated skin gallery, and GitHub auto-update checker.

---

## Quick Start

1. Download [**Notchly-Setup.exe**](https://github.com/AmirAbbas8585/Notchly/releases/latest/download/Notchly-Setup.exe) (one-click per-user installer — no admin rights required) or [**Notchly-Portable.exe**](https://github.com/AmirAbbas8585/Notchly/releases/latest/download/Notchly-Portable.exe).
2. **Scroll** over the expanded island to glide between dashboards (**Media / Clock → Calendar → Weather → Hardware → File Tray → Control Center → Lyrics**).
3. **Left-click** the Calendar card to flip **Shamsi ⇄ Gregorian** anytime.
4. **Right-click** the island or tray icon to open **Notchly Studio**, switch skins/shapes, or toggle **Auto-Hide**.

### Default Hotkeys
| Shortcut | Action |
| :--- | :--- |
| `Ctrl + Alt + D` | Hide / Show Island (~0% CPU while hidden) |
| `Ctrl + Alt + Space` | Quick Lookup (Dictionary / Wikipedia) |
| `Ctrl + Alt + R` | Identify Playing Song (Shazam) |
| `Scroll on Media Pill` | Adjust Active Media App Volume (WASAPI) |

---

## Building From Source

Requires **Visual Studio 2022** (Desktop development with C++) and the **Windows 11 SDK**:

```bat
git clone https://github.com/AmirAbbas8585/Notchly.git
cd Notchly\src-native
build.bat
```

Output binary is produced at `dist\Notchly.exe` (~1.38 MB, statically linked `/MT`).

---

## Credits & License

Notchly is open-source under the [**MIT License**](LICENSE).

- Core native Direct2D island engine based on [**Dynamic-Island-for-Windows**](https://github.com/devcode90/Dynamic-Island-for-Windows) by **Himanshu (`devcode90`)** (MIT License).
- Clean-room macOS Notch & Bento Control Center UX inspired by Apple macOS.
- Early v1 inspiration from [**Peeky**](https://github.com/raminturne/peeky) by **raminturne** (MIT License).
