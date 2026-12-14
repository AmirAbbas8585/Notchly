<div align="center">

<br />

# Notchly

**The Dynamic Island experience, crafted natively for Windows 10 & 11.**

*Fluid animations, per-app audio scroll, real app notification icons, 14 reactive skins, and a native Win11 Settings Studio — powered by a ~4 MB Rust core.*

<br />

[![Download Installer](https://img.shields.io/badge/Download_Installer-v1.1.0-000000?style=for-the-badge&logo=windows11&logoColor=white)](https://github.com/AmirAbbas8585/Notchly/releases/latest/download/Notchly-Setup.exe)
&nbsp;
[![Portable](https://img.shields.io/badge/Portable_.exe-4_MB-1a1d26?style=for-the-badge)](https://github.com/AmirAbbas8585/Notchly/releases/latest/download/Notchly-Portable.exe)

<sub>
  <a href="https://github.com/AmirAbbas8585/Notchly/releases">All Releases</a>
  &nbsp;&middot;&nbsp;
  <a href="#gestures--shortcuts">Shortcuts</a>
  &nbsp;&middot;&nbsp;
  <a href="#roadmap">Roadmap</a>
  &nbsp;&middot;&nbsp;
  <a href="#فارسی">نسخه فارسی</a>
  &nbsp;&middot;&nbsp;
  <a href="LICENSE">MIT License</a>
</sub>

<br /><br />

<img src="docs/hero.jpg" width="900" alt="Notchly Dynamic Island and Settings Studio on Windows" />

</div>

<br />

## Live States

<p align="center">
  <img src="docs/states.jpg" width="900" alt="Notchly live states: Idle Eyes, Neon Music Player, Glass Toolbar, and Ice Skin" />
</p>

---

## Designed to feel native

### The Island
- **4 distinct materials:** **iPhone Dynamic** (pure OLED black with spring bounce), **Frosted Glass**, **Minimal Matte**, and **Cyber Neon**.
- **14 animated skins:** From subtle **Night Sky** and **Nebula** to audio-reactive **Venom**, **Storm Cloud**, **Water**, **Lava**, and **Ice** (with automatic dark-ink daylight contrast).
- **Multi-monitor & precision placement:** Pick any connected display, fine-tune vertical **Top Margin** (`0–80px`), and scale the island smoothly (`85%–135%`).
- **Smart auto-hide:** Tucks cleanly above maximized windows, stays out of the way during fullscreen games, YouTube, and Shorts — with an optional toggle to **keep visible while music plays**.

### Music & Per-App Volume
- **WinRT SMTC integration:** Live cover art, real player badge (Spotify, browsers, VLC, etc.), animated equalizer bars, and an interactive seek scrubber.
- **Per-app WASAPI scroll volume:** Scroll over the island in Music mode to adjust **only the active playing app** without touching your Windows master volume.

### Everyday Productivity
- **Notifications with real icons:** Resolves genuine icons from UWP `AppsFolder`, Registry AUMIDs, Start Menu shortcuts, and running processes — with one-click activation into the exact app/chat.
- **File Shelf:** Drag files or web images onto the notch to park them temporarily, then drag them straight back into any app.
- **Clipboard History & Smart Copy:** Pinned clips, image thumbnails, and one-click actions for copied URLs, math formulas, hex colors, and **Gregorian ⇄ Shamsi** dates.
- **Quick Notes (`Ctrl + Alt + N`):** Single-line notes from anywhere; natural time phrases (`in 20m`, `at 18:30`, `۱۰ دقیقه دیگه`) automatically become reminders.

### Settings Studio & Localization
- **Native Win11 DWM Acrylic / Mica:** Frameless window synced live to your active style, with an interactive mini-notch in the titlebar, a real-time bottom dock preview, and drag-and-drop toolbar ordering.
- **100% Trilingual + RTL:** Full **English**, **فارسی (RTL)**, and **Fingilish** support across the island, Settings Studio, and system tray.

---

## Gestures & Shortcuts

| Action | Result |
| :--- | :--- |
| **Hover top edge** *(when tucked)* | Peeks the island back down |
| **Scroll on Music view** | Adjusts playing app's WASAPI volume (`Click` to mute app) |
| **Scroll elsewhere on pill** | Adjusts Windows master volume (`Click` to mute) |
| **`Ctrl + Alt + N`** | Opens Quick Note / Reminder input from any window |
| **Drag files onto pill** | Parks files on the File Shelf (drag out anytime) |
| **Click date in toolbar** | Cycles Gregorian · Shamsi · شمسی · Both |

---

## Install

Download **[Notchly-Setup.exe](https://github.com/AmirAbbas8585/Notchly/releases/latest/download/Notchly-Setup.exe)** and run it.

- Installs silently for the current user in `%LOCALAPPDATA%\Programs\Notchly` (no admin prompt required).
- Built-in updater checks GitHub Releases automatically and installs new versions quietly when idle.
- **Requirements:** Windows 10 or Windows 11 with Microsoft Edge WebView2 (pre-installed on Windows 11 and modern Windows 10).
- **Privacy:** 100% local. Notifications, clipboard entries, notes, and shelf files never leave your computer.

<details>
<summary>Build from source</summary>

Requires Rust (MSVC toolchain) and Windows SDK:

```powershell
cd src-tauri
cargo build --release
```

To package the one-click NSIS installer:

```powershell
makensis /DVERSION=1.1.0 installer\island.nsi
```

</details>

---

## Roadmap

Moving closer to a complete Apple-inspired desktop island experience:

- [ ] **MacBook Notch Cutout Mode** — flush top-edge cutout style alongside the floating pill
- [ ] **Live Privacy Dots** — hardware-level microphone & camera activity indicators
- [ ] **Focus & Pomodoro Timer** — persistent countdown view over any workspace
- [ ] **System Telemetry Module** — compact CPU / RAM / Network HUD inside the expanded notch
- [ ] **Live Synchronized Lyrics** — optional floating lyric line in Music mode

---

## License & Credits

Released under the [MIT License](LICENSE).
Notchly started as a fork of [raminturne/peeky](https://github.com/raminturne/peeky) and draws design inspiration from Apple's Dynamic Island, [Mac Island & Dock](https://windhawk.net/mods/mac-island-dock), and [Dynamic-Island-for-Windows](https://github.com/devcode90/Dynamic-Island-for-Windows).

---

<div dir="rtl" id="فارسی">

## فارسی

**Notchly تجربهٔ Dynamic Island اپل را به‌صورت بومی و سبک روی ویندوز ۱۰ و ۱۱ می‌آورد.**
هستهٔ کاملاً نوشته‌شده با **Rust + Tauri** (~۴ مگابایت)، بدون مصرف اضافی سیستم، با پشتیبانی کامل از فارسی (RTL)، انگلیسی و فینگیلیش.

### امکانات اصلی

- **۴ استایل بصری و ۱۴ اسکین متحرک:** انتخاب بین **iPhone Dynamic**، **Frosted Glass**، **Minimal Matte** و **Cyber Neon** همراه با ۱۴ اسکین واکنش‌گر به موزیک (مثل `Nebula`، `Venom`، `Storm Cloud`، `Water`، `Lava` و `Ice` با کنتراست خودکار متن تیره).
- **کنترل موزیک و صدای اختصاصی هر برنامه:** با اسکرول روی جزیره در حالت موزیک، فقط صدای همان برنامهٔ در حال پخش (مثل Spotify یا مرورگر) کم و زیاد می‌شود و صدای کلی ویندوز تغییر نمی‌کند.
- **پشتیبانی از چند مانیتور، مقیاس و فاصله از بالا:** انتخاب نمایشگر دلخواه، تنظیم دقیق فاصله از لبهٔ بالای صفحه و تغییر اندازهٔ روان ناچ از ۸۵٪ تا ۱۳۵٪.
- **هوشمند در ویدیو و تمام‌صفحه:** هنگام تماشای یوتیوب، یوتیوب شورتس یا بازی‌های تمام‌صفحه مزاحم نمی‌شود؛ همچنین می‌توانید گزینهٔ «نمایش دائمی هنگام پخش موزیک» را فعال کنید.
- **اعلان‌ها با آیکون واقعی برنامه‌ها:** دریافت لوگوی اصلی برنامه‌ها در ویندوز و باز کردن مستقیم چت یا برنامه با یک کلیک.
- **ابزارهای روزمره:** قفسهٔ فایل (Drag & Drop)، تاریخچهٔ کلیپ‌بورد با پین و پیش‌نمایش تصویر، کپی هوشمند (لینک، ریاضی، کد رنگ، تبدیل تاریخ میلادی ⇄ شمسی) و یادداشت سریع با یادآور (`Ctrl + Alt + N`).
- **پنجرهٔ مستقل تنظیمات (Settings Studio):** پشتیبانی از افکت بومی **Win11 Acrylic / Mica**، پیش‌نمایش زنده در نوار پایین و چیدمان کشیدنی (Drag & Drop) آیکون‌ها.

### نصب

فایل **[Notchly-Setup.exe](https://github.com/AmirAbbas8585/Notchly/releases/latest/download/Notchly-Setup.exe)** را دانلود و اجرا کنید (نصب تک‌کلیکه بدون نیاز به دسترسی ادمین، همراه با آپدیت خودکار برای نسخه‌های بعدی). تمام داده‌های شما به‌صورت کامل روی سیستم خودتان باقی می‌ماند.

</div>
