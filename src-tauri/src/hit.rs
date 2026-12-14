// Mouse handling, multi-monitor placement, and global hotkey for a click-through transparent window.
use std::sync::atomic::{AtomicBool, AtomicIsize, AtomicU64, Ordering::SeqCst};
use std::time::{Duration, Instant};

use serde_json::{json, Value};
use windows::Win32::Foundation::*;
use windows::Win32::Graphics::Gdi::{EnumDisplayMonitors, GetMonitorInfoW, HDC, HMONITOR, MONITORINFO, MONITORINFOEXW};
use windows::Win32::UI::HiDpi::GetDpiForWindow;
use windows::Win32::UI::Input::KeyboardAndMouse::*;
use windows::Win32::UI::WindowsAndMessaging::*;

use crate::{settings, sys};

pub const WIN_W: f64 = 720.0;
pub const WIN_H: f64 = 440.0;

pub static INTERACTIVE: AtomicBool = AtomicBool::new(false);
pub static TYPING: AtomicBool = AtomicBool::new(false);
pub static DRAGGING: AtomicBool = AtomicBool::new(false);
static HEARTBEAT: AtomicU64 = AtomicU64::new(0);
static PREV_FG: AtomicIsize = AtomicIsize::new(0);
pub static OFFSET_Y: AtomicIsize = AtomicIsize::new(0);
pub static MONITOR_IDX: AtomicIsize = AtomicIsize::new(-1); // -1 = primary

#[derive(Clone)]
pub struct MonInfo {
    pub index: usize,
    pub primary: bool,
    pub name: String,
    pub rect: RECT,
}

pub fn enumerate_monitors() -> Vec<MonInfo> {
    unsafe extern "system" fn cb(hm: HMONITOR, _dc: HDC, _r: *mut RECT, data: LPARAM) -> windows::core::BOOL {
        let out = &mut *(data.0 as *mut Vec<MonInfo>);
        let mut mi = MONITORINFOEXW::default();
        mi.monitorInfo.cbSize = std::mem::size_of::<MONITORINFOEXW>() as u32;
        if GetMonitorInfoW(hm, &mut mi as *mut _ as *mut MONITORINFO).as_bool() {
            let raw_name = sys::from_wide(&mi.szDevice);
            let clean = raw_name.trim_start_matches("\\\\.\\").to_string();
            let primary = (mi.monitorInfo.dwFlags & 1) != 0;
            let idx = out.len();
            out.push(MonInfo {
                index: idx,
                primary,
                name: if clean.is_empty() { format!("Display {}", idx + 1) } else { clean },
                rect: mi.monitorInfo.rcMonitor,
            });
        }
        true.into()
    }
    let mut list = Vec::new();
    unsafe {
        let _ = EnumDisplayMonitors(None, None, Some(cb), LPARAM(&mut list as *mut Vec<MonInfo> as isize));
    }
    list
}

pub fn monitors() -> Value {
    let list = enumerate_monitors();
    Value::Array(
        list.into_iter()
            .map(|m| {
                json!({
                    "index": m.index,
                    "primary": m.primary,
                    "name": m.name,
                    "width": m.rect.right - m.rect.left,
                    "height": m.rect.bottom - m.rect.top,
                })
            })
            .collect(),
    )
}

pub fn target_monitor_rect() -> RECT {
    let list = enumerate_monitors();
    let want = MONITOR_IDX.load(SeqCst);
    if want >= 0 {
        if let Some(m) = list.get(want as usize) {
            return m.rect;
        }
    }
    if let Some(m) = list.iter().find(|m| m.primary).or_else(|| list.first()) {
        return m.rect;
    }
    unsafe {
        RECT { left: 0, top: 0, right: GetSystemMetrics(SM_CXSCREEN), bottom: GetSystemMetrics(SM_CYSCREEN) }
    }
}

pub fn apply_placement_prefs() {
    let mon = settings::get("monitor").as_i64().unwrap_or(-1) as isize;
    MONITOR_IDX.store(mon, SeqCst);
    if std::env::var("ISLAND_Y").is_err() {
        let oy = settings::get("offsetY").as_i64().unwrap_or(0).clamp(0, 80) as isize;
        OFFSET_Y.store(oy, SeqCst);
    }
    let h = sys::hwnd();
    if !h.0.is_null() {
        unsafe { place(h) };
    }
}

pub fn set_interactive(on: bool) {
    INTERACTIVE.store(on, SeqCst);
    HEARTBEAT.store(sys::now_ms(), SeqCst);
    if !DRAGGING.load(SeqCst) {
        unsafe { apply_style(sys::hwnd()) };
    }
}

unsafe fn apply_style(h: HWND) {
    if h.0.is_null() {
        return;
    }
    let ex = GetWindowLongPtrW(h, GWL_EXSTYLE) as u32;
    let through = WS_EX_TRANSPARENT.0 | WS_EX_LAYERED.0;
    let mut want = ex | WS_EX_TOOLWINDOW.0;
    if INTERACTIVE.load(SeqCst) { want &= !through } else { want |= through }
    if TYPING.load(SeqCst) { want &= !WS_EX_NOACTIVATE.0 } else { want |= WS_EX_NOACTIVATE.0 }
    if want != ex {
        SetWindowLongPtrW(h, GWL_EXSTYLE, want as isize);
        if want & WS_EX_LAYERED.0 != 0 && ex & WS_EX_LAYERED.0 == 0 {
            let _ = SetLayeredWindowAttributes(h, COLORREF(0), 255, LWA_ALPHA);
        }
    }
}

/// Top centre of the selected monitor, scaled for DPI and offset by `OFFSET_Y`.
unsafe fn place(h: HWND) {
    let m = target_monitor_rect();
    let scale = GetDpiForWindow(h).max(96) as f64 / 96.0;
    let (w, hgt) = ((WIN_W * scale).round() as i32, (WIN_H * scale).round() as i32);
    let mon_w = (m.right - m.left).max(w);
    let x = m.left + (mon_w - w) / 2;
    let y = m.top + ((OFFSET_Y.load(SeqCst) as f64) * scale).round() as i32;
    let r = sys::rect_of(h);
    if r.left != x || r.top != y || r.right - r.left != w || r.bottom - r.top != hgt {
        let _ = SetWindowPos(h, None, x, y, w, hgt, SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

/// A text field opened or closed on the pill. While one is open the window is an ordinary focusable window.
pub fn set_typing(on: bool, restore: bool) -> Value {
    let h = sys::hwnd();
    let mut ctx = json!({});
    unsafe {
        if on {
            let fg = GetForegroundWindow();
            if sys::root_of(fg) != h {
                PREV_FG.store(fg.0 as isize, SeqCst);
                let exe = sys::exe_of_pid(sys::pid_of(fg)).unwrap_or_default();
                ctx = json!({ "title": sys::title_of(fg), "exe": exe.rsplit('\\').next().unwrap_or("") });
            }
            TYPING.store(true, SeqCst);
            INTERACTIVE.store(true, SeqCst);
            HEARTBEAT.store(sys::now_ms(), SeqCst);
            apply_style(h);
            sys::force_foreground(h);
        } else if TYPING.swap(false, SeqCst) {
            apply_style(h);
            let prev = HWND(PREV_FG.swap(0, SeqCst) as *mut _);
            if restore && !prev.0.is_null() && IsWindow(Some(prev)).as_bool() && sys::root_of(GetForegroundWindow()) == h {
                let _ = SetForegroundWindow(prev);
            }
        }
    }
    ctx
}

pub fn start() {
    apply_placement_prefs();
    std::thread::spawn(|| unsafe {
        let h = sys::hwnd();
        let vk = if GetSystemMetrics(SM_SWAPBUTTON) != 0 { VK_RBUTTON } else { VK_LBUTTON };
        let (mut last, mut last_emit, mut was_near) = ((i32::MIN, i32::MIN), Instant::now(), false);
        let (mut down, mut ours, mut tick, mut said_at) = (false, false, 0u64, 0u64);
        place(h);
        loop {
            let sleep_ms = if was_near || INTERACTIVE.load(SeqCst) || TYPING.load(SeqCst) { 16 } else { 45 };
            std::thread::sleep(Duration::from_millis(sleep_ms));
            tick += 1;
            if !IsWindow(Some(h)).as_bool() {
                break;
            }
            let now = sys::now_ms();
            if INTERACTIVE.load(SeqCst) && !TYPING.load(SeqCst) && now.saturating_sub(HEARTBEAT.load(SeqCst)) > 4000 {
                INTERACTIVE.store(false, SeqCst);
                sys::log("page silent for 4s while holding the mouse: released it");
            }
            if !DRAGGING.load(SeqCst) {
                apply_style(h);
                if tick % 240 == 0 {
                    let _ = SetWindowPos(h, Some(HWND_TOPMOST), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                }
                if tick % 90 == 0 {
                    place(h);
                }
            }

            let mut pt = POINT::default();
            if GetCursorPos(&mut pt).is_err() {
                continue;
            }
            let r = sys::rect_of(h);
            let scale = GetDpiForWindow(h).max(96) as f64 / 96.0;
            let (x, y) = ((pt.x - r.left) as f64 / scale, (pt.y - r.top) as f64 / scale);
            let near = x > -80.0 && x < WIN_W + 80.0 && y > -80.0 && y < WIN_H + 80.0;
            if (near || was_near) && (pt.x, pt.y) != last && last_emit.elapsed() >= Duration::from_millis(28) {
                last = (pt.x, pt.y);
                last_emit = Instant::now();
                sys::emit("cursor", json!({ "x": (x * 10.0).round() / 10.0, "y": (y * 10.0).round() / 10.0 }));
                was_near = near;
            }

            let d = GetAsyncKeyState(vk.0 as i32) < 0;
            if d && !down && INTERACTIVE.load(SeqCst) && near {
                let hit = sys::root_of(WindowFromPoint(pt));
                if hit == h {
                    ours = true;
                    sys::emit("press", json!({ "x": x, "y": y }));
                } else if now.saturating_sub(said_at) > 30_000 {
                    said_at = now;
                    let exe = sys::exe_of_pid(sys::pid_of(hit)).unwrap_or_default();
                    sys::log(&format!("a press on the island went to another window: class={} title={:?} exe={}", sys::class_of(hit), sys::title_of(hit), exe));
                    let _ = SetWindowPos(h, Some(HWND_TOPMOST), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                }
            }
            if !d && down && ours {
                ours = false;
                sys::emit("release", json!({ "x": x, "y": y }));
            }
            down = d;
        }
    });
}

/// The quick-note shortcut (Ctrl+Alt+N). Registered on its own thread, switched with the setting.
pub static HOTKEY_WANTED: AtomicBool = AtomicBool::new(true);
pub fn start_hotkey() {
    std::thread::spawn(|| unsafe {
        let mut have = false;
        let mut failed = false;
        loop {
            let want = HOTKEY_WANTED.load(SeqCst);
            if want && !have && !failed {
                have = RegisterHotKey(None, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'N' as u32).is_ok();
                if !have {
                    failed = true;
                    sys::log("Ctrl+Alt+N is taken by another program: quick-note shortcut is off");
                }
            } else if !want && have {
                let _ = UnregisterHotKey(None, 1);
                have = false;
            }
            if !want {
                failed = false;
            }
            let mut msg = MSG::default();
            while PeekMessageW(&mut msg, None, 0, 0, PM_REMOVE).as_bool() {
                if msg.message == WM_HOTKEY {
                    sys::emit("hotkey", "note");
                }
            }
            std::thread::sleep(Duration::from_millis(40));
        }
    });
}
