// Decoupled background workers:
// 1. Fast thread (volume, cover/fullscreen/foreground title, clipboard) — never stalled by WinRT waits
// 2. Media thread (SMTC transport controls & track polling)
// 3. Notifications thread (Windows toast listener + Telegram popups)
// 4. Bluetooth thread (device connection watcher)
use std::collections::{HashMap, HashSet};
use std::sync::mpsc::{self, RecvTimeoutError, Sender};
use std::sync::{Mutex, OnceLock};
use std::time::{Duration, Instant};

use serde_json::json;
use windows::Devices::Bluetooth::{BluetoothConnectionStatus, BluetoothDevice, BluetoothLEDevice};
use windows::Devices::Enumeration::DeviceInformation;
use windows::Win32::Foundation::*;
use windows::Win32::System::WinRT::{RoInitialize, RO_INIT_MULTITHREADED};
use windows::Win32::UI::HiDpi::GetDpiForWindow;
use windows::Win32::UI::WindowsAndMessaging::*;

use crate::media::{wait, Media};
use crate::notif::Notifs;
use crate::{audio, clip, hit, sys};

pub enum Cmd {
    Toggle,
    Next,
    Prev,
    Vol(f32),
    Mute,
    Seek(i64),
    Dismiss(u32),
    ClearAll,
    Act(String, String),
}

enum FastCmd {
    Vol(f32),
    Mute,
}
enum MediaCmd {
    Toggle,
    Next,
    Prev,
    Seek(i64),
}
enum NotifCmd {
    Dismiss(u32),
    ClearAll,
    Act(String, String),
}

static FAST_TX: OnceLock<Mutex<Sender<FastCmd>>> = OnceLock::new();
static MEDIA_TX: OnceLock<Mutex<Sender<MediaCmd>>> = OnceLock::new();
static NOTIF_TX: OnceLock<Mutex<Sender<NotifCmd>>> = OnceLock::new();

pub fn send(c: Cmd) {
    match c {
        Cmd::Vol(v) => {
            if let Some(tx) = FAST_TX.get() {
                let _ = tx.lock().unwrap().send(FastCmd::Vol(v));
            }
        }
        Cmd::Mute => {
            if let Some(tx) = FAST_TX.get() {
                let _ = tx.lock().unwrap().send(FastCmd::Mute);
            }
        }
        Cmd::Toggle => {
            if let Some(tx) = MEDIA_TX.get() {
                let _ = tx.lock().unwrap().send(MediaCmd::Toggle);
            }
        }
        Cmd::Next => {
            if let Some(tx) = MEDIA_TX.get() {
                let _ = tx.lock().unwrap().send(MediaCmd::Next);
            }
        }
        Cmd::Prev => {
            if let Some(tx) = MEDIA_TX.get() {
                let _ = tx.lock().unwrap().send(MediaCmd::Prev);
            }
        }
        Cmd::Seek(ms) => {
            if let Some(tx) = MEDIA_TX.get() {
                let _ = tx.lock().unwrap().send(MediaCmd::Seek(ms));
            }
        }
        Cmd::Dismiss(id) => {
            if let Some(tx) = NOTIF_TX.get() {
                let _ = tx.lock().unwrap().send(NotifCmd::Dismiss(id));
            }
        }
        Cmd::ClearAll => {
            if let Some(tx) = NOTIF_TX.get() {
                let _ = tx.lock().unwrap().send(NotifCmd::ClearAll);
            }
        }
        Cmd::Act(id, aumid) => {
            if let Some(tx) = NOTIF_TX.get() {
                let _ = tx.lock().unwrap().send(NotifCmd::Act(id, aumid));
            }
        }
    }
}

// ---------------------------------------------------------------- window & fullscreen detection
/// 1 = an app window sits under the island, 0 = bare desktop, -1 = the island itself
unsafe fn cover_state(me: u32) -> i32 {
    let h = sys::hwnd();
    let r = sys::rect_of(h);
    let scale = GetDpiForWindow(h).max(96) as f64 / 96.0;
    let pt = POINT { x: (r.left + r.right) / 2, y: r.top + (26.0 * scale) as i32 };
    let w = WindowFromPoint(pt);
    if w.0.is_null() {
        return 0;
    }
    let root = sys::root_of(w);
    if sys::pid_of(root) == me {
        return -1;
    }
    let c = sys::class_of(root);
    if c == "Progman" || c == "WorkerW" { 0 } else { 1 }
}

/// true when the active window fills the entire target monitor where Notchly sits
unsafe fn foreground_fullscreen(me: u32) -> bool {
    let h = GetForegroundWindow();
    if h.0.is_null() || sys::pid_of(h) == me {
        return false;
    }
    let c = sys::class_of(h);
    if c == "Progman" || c == "WorkerW" || c == "Shell_TrayWnd" {
        return false;
    }
    let r = sys::rect_of(h);
    let m = hit::target_monitor_rect();
    r.left <= m.left && r.top <= m.top && r.right >= m.right && r.bottom >= m.bottom
}

unsafe fn foreground_title(me: u32) -> String {
    let h = GetForegroundWindow();
    if h.0.is_null() || sys::pid_of(h) == me {
        return String::new();
    }
    let mut buf = [0u16; 256];
    let n = GetWindowTextW(h, &mut buf);
    if n > 0 { String::from_utf16_lossy(&buf[..n as usize]) } else { String::new() }
}

// ---------------------------------------------------------------- Bluetooth watcher
struct Bluetooth {
    selectors: Vec<windows::core::HSTRING>,
    now: Option<HashSet<String>>,
    last: Option<HashSet<String>>,
    said: HashMap<String, Instant>,
}
impl Bluetooth {
    fn new() -> Self {
        let c = BluetoothConnectionStatus::Connected;
        let selectors = [
            BluetoothDevice::GetDeviceSelectorFromConnectionStatus(c),
            BluetoothLEDevice::GetDeviceSelectorFromConnectionStatus(c),
        ]
        .into_iter()
        .flatten()
        .collect();
        Self { selectors, now: None, last: None, said: HashMap::new() }
    }
    fn poll(&mut self) {
        let mut set = HashSet::new();
        for sel in &self.selectors {
            let Some(list) = wait(DeviceInformation::FindAllAsyncAqsFilter(sel), 4000) else { return };
            for i in 0..list.Size().unwrap_or(0) {
                if let Ok(name) = list.GetAt(i).and_then(|d| d.Name()) {
                    if !name.is_empty() {
                        set.insert(name.to_string());
                    }
                }
            }
        }
        if let (Some(last), Some(now)) = (&self.last, &mut self.now) {
            let say = |said: &mut HashMap<String, Instant>, name: &str, on: bool| {
                if said.get(name).is_none_or(|t| t.elapsed() > Duration::from_secs(60)) {
                    said.insert(name.to_string(), Instant::now());
                    sys::helper(json!({ "t": "bt", "name": name, "on": on }));
                }
            };
            for k in &set {
                if last.contains(k) && !now.contains(k) {
                    now.insert(k.clone());
                    say(&mut self.said, k, true);
                }
            }
            let gone: Vec<String> = now.iter().filter(|k| !set.contains(*k) && !last.contains(*k)).cloned().collect();
            for k in gone {
                now.remove(&k);
                say(&mut self.said, &k, false);
            }
        } else {
            self.now = Some(set.clone());
        }
        self.last = Some(set);
    }
}

pub fn start() {
    let (fast_tx, fast_rx) = mpsc::channel::<FastCmd>();
    let (media_tx, media_rx) = mpsc::channel::<MediaCmd>();
    let (notif_tx, notif_rx) = mpsc::channel::<NotifCmd>();
    let _ = FAST_TX.set(Mutex::new(fast_tx));
    let _ = MEDIA_TX.set(Mutex::new(media_tx));
    let _ = NOTIF_TX.set(Mutex::new(notif_tx));

    // 1. Fast loop: volume, cover/fullscreen/fgTitle, clipboard
    std::thread::spawn(move || unsafe {
        let _ = RoInitialize(RO_INIT_MULTITHREADED);
        let me = std::process::id();
        let mut last_vol = String::new();
        let mut clip_seq = clip::sequence();
        let (mut cover_sent, mut cover_last) = (-1, -1);
        let mut fg_sent = String::new();
        let mut due: HashMap<&str, Instant> = HashMap::new();
        let mut every = |name: &'static str, ms: u64| -> bool {
            let now = Instant::now();
            let t = due.entry(name).or_insert(now);
            if now >= *t {
                *t = now + Duration::from_millis(ms);
                true
            } else {
                false
            }
        };
        let report_vol = |force: bool, last: &mut String| {
            if let Some((v, m)) = audio::volume() {
                let level = (v * 100.0).round() / 100.0;
                let k = format!("{level}|{m}");
                if force || k != *last {
                    *last = k;
                    sys::helper(json!({ "t": "vol", "level": level, "mute": m }));
                }
            }
        };
        report_vol(true, &mut last_vol);

        loop {
            let mut cmds = Vec::new();
            match fast_rx.recv_timeout(Duration::from_millis(50)) {
                Ok(c) => {
                    cmds.push(c);
                    while let Ok(c) = fast_rx.try_recv() {
                        cmds.push(c);
                    }
                }
                Err(RecvTimeoutError::Timeout) => {}
                Err(RecvTimeoutError::Disconnected) => break,
            }
            if !cmds.is_empty() {
                let last_v = cmds.iter().rposition(|c| matches!(c, FastCmd::Vol(_)));
                for (i, c) in cmds.into_iter().enumerate() {
                    match c {
                        FastCmd::Vol(v) if Some(i) == last_v => audio::set_volume(v),
                        FastCmd::Mute => audio::toggle_mute(),
                        _ => {}
                    }
                }
                report_vol(false, &mut last_vol);
            }
            if every("vol", 350) {
                report_vol(false, &mut last_vol);
            }
            if every("cover", 280) {
                let s = cover_state(me);
                if s >= 0 {
                    let full = foreground_fullscreen(me);
                    let fg_title = foreground_title(me);
                    let s = s + if full { 10 } else { 0 };
                    if (s == cover_last && s != cover_sent) || fg_title != fg_sent {
                        cover_sent = s;
                        fg_sent = fg_title.clone();
                        sys::helper(json!({ "t": "cover", "covered": s % 10 == 1, "full": full, "fgTitle": fg_title }));
                    }
                    cover_last = s;
                }
            }
            if every("clip", 280) {
                let n = clip::sequence();
                if n != clip_seq {
                    clip_seq = n;
                    clip::changed();
                }
            }
        }
    });

    // 2. Media worker (isolated from cover/volume/notifications)
    std::thread::spawn(move || unsafe {
        let _ = RoInitialize(RO_INIT_MULTITHREADED);
        let mut media = Media::new();
        media.poll();
        let mut next_poll = Instant::now() + Duration::from_millis(500);
        loop {
            let wait_for = next_poll.saturating_duration_since(Instant::now()).min(Duration::from_millis(120));
            let mut cmds = Vec::new();
            match media_rx.recv_timeout(wait_for) {
                Ok(c) => {
                    cmds.push(c);
                    while let Ok(c) = media_rx.try_recv() {
                        cmds.push(c);
                    }
                }
                Err(RecvTimeoutError::Timeout) => {}
                Err(RecvTimeoutError::Disconnected) => break,
            }
            if !cmds.is_empty() {
                for c in cmds {
                    match c {
                        MediaCmd::Toggle => media.toggle(),
                        MediaCmd::Next => media.next(),
                        MediaCmd::Prev => media.prev(),
                        MediaCmd::Seek(ms) => media.seek(ms),
                    }
                }
                media.poll();
                next_poll = Instant::now() + Duration::from_millis(450);
            } else if Instant::now() >= next_poll {
                media.poll();
                next_poll = Instant::now() + Duration::from_millis(500);
            }
        }
    });

    // 3. Notifications worker (toast listener + Telegram popups)
    std::thread::spawn(move || unsafe {
        let _ = RoInitialize(RO_INIT_MULTITHREADED);
        let mut notifs = Notifs::new();
        notifs.poll();
        let mut next_toast = Instant::now() + Duration::from_millis(900);
        let mut next_tg = Instant::now() + Duration::from_millis(500);
        loop {
            let mut cmds = Vec::new();
            match notif_rx.recv_timeout(Duration::from_millis(120)) {
                Ok(c) => {
                    cmds.push(c);
                    while let Ok(c) = notif_rx.try_recv() {
                        cmds.push(c);
                    }
                }
                Err(RecvTimeoutError::Timeout) => {}
                Err(RecvTimeoutError::Disconnected) => break,
            }
            for c in cmds {
                match c {
                    NotifCmd::Dismiss(id) => notifs.dismiss(id),
                    NotifCmd::ClearAll => notifs.clear_all(),
                    NotifCmd::Act(id, aumid) => notifs.activate(&id, &aumid),
                }
            }
            let now = Instant::now();
            if now >= next_toast {
                notifs.poll();
                next_toast = Instant::now() + Duration::from_millis(950);
            }
            if now >= next_tg {
                notifs.poll_telegram();
                next_tg = Instant::now() + Duration::from_millis(550);
            }
        }
    });

    // 4. Bluetooth watcher (completely isolated so slow WinRT device enum never blocks anything)
    std::thread::spawn(|| unsafe {
        let _ = RoInitialize(RO_INIT_MULTITHREADED);
        std::thread::sleep(Duration::from_secs(3));
        let mut bt = Bluetooth::new();
        loop {
            bt.poll();
            std::thread::sleep(Duration::from_secs(4));
        }
    });
}
