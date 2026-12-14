// Quick notes (plain JSON, written atomically).
use std::path::PathBuf;
use std::sync::Mutex;

use serde::{Deserialize, Serialize};
use serde_json::Value;

use crate::sys;

#[derive(Serialize, Deserialize, Clone)]
struct Note {
    id: u64,
    text: String,
    #[serde(default)]
    pinned: bool,
    at: u64,
    #[serde(default)]
    remind: u64, // when to bring it back as a reminder (ms since 1970), 0 = never
    #[serde(default)]
    fired: bool,
}
static NOTES: Mutex<Option<Vec<Note>>> = Mutex::new(None);

fn notes_file() -> PathBuf {
    sys::data_dir().join("notes.json")
}
fn with_notes<T>(f: impl FnOnce(&mut Vec<Note>) -> T) -> T {
    let mut g = NOTES.lock().unwrap();
    let list = g.get_or_insert_with(|| {
        std::fs::read_to_string(notes_file())
            .ok()
            .and_then(|t| serde_json::from_str(&t).ok())
            .unwrap_or_default()
    });
    f(list)
}
fn notes_changed(list: &mut Vec<Note>) -> Value {
    list.sort_by(|a, b| b.pinned.cmp(&a.pinned).then(b.at.cmp(&a.at)));
    sys::write_atomic(&notes_file(), serde_json::to_string(list).unwrap_or_default().as_bytes());
    let v = serde_json::to_value(&*list).unwrap_or(Value::Null);
    sys::emit("notes", v.clone());
    v
}
pub fn notes() -> Value {
    with_notes(|l| serde_json::to_value(&*l).unwrap_or(Value::Null))
}
pub fn note_save(id: Option<u64>, text: &str, remind: u64) -> Value {
    let text = text.trim();
    with_notes(|l| {
        if text.is_empty() || text.len() > 20_000 {
            return serde_json::to_value(&*l).unwrap_or(Value::Null);
        }
        match id.and_then(|id| l.iter_mut().find(|n| n.id == id)) {
            Some(n) => {
                n.text = text.to_string();
                n.remind = remind;
                n.fired = false;
            }
            None => {
                let id = l.iter().map(|n| n.id).max().unwrap_or(0) + 1;
                l.push(Note { id, text: text.to_string(), pinned: false, at: sys::now_ms(), remind, fired: false });
                if l.len() > 300 {
                    if let Some(i) = l.iter().rposition(|n| !n.pinned) {
                        l.remove(i);
                    }
                }
            }
        }
        notes_changed(l)
    })
}
pub fn note_pin(id: u64) -> Value {
    with_notes(|l| {
        if let Some(n) = l.iter_mut().find(|n| n.id == id) {
            n.pinned = !n.pinned;
        }
        notes_changed(l)
    })
}
pub fn note_fired(id: u64) -> Value {
    with_notes(|l| {
        if let Some(n) = l.iter_mut().find(|n| n.id == id) {
            n.fired = true;
        }
        notes_changed(l)
    })
}
pub fn note_remove(id: u64) -> Value {
    with_notes(|l| {
        l.retain(|n| n.id != id);
        notes_changed(l)
    })
}
