//! A small block of shared memory between this DLL and SWQoL + Memory Live Editor, so that the debugger can show
//! and change the overlay's settings and draw the game's frame times.
//!
//! The layout is repeated in SWQoL + Memory Live Editor's `src/overlaylink.h`.

use std::sync::atomic::{AtomicU32, AtomicUsize, Ordering};
use std::time::Instant;

use winapi::um::{
    handleapi::INVALID_HANDLE_VALUE,
    memoryapi::{CreateFileMappingW, MapViewOfFile, FILE_MAP_ALL_ACCESS},
    processthreadsapi::GetCurrentProcessId,
    sysinfoapi::GetTickCount,
    winnt::PAGE_READWRITE,
};

const SIZE: u32 = 0x4000;
const MAGIC: u32 = 0x4B4E_4C53;
const VERSION: u32 = 1;
/// Raise it with every release, together with `kOverlayBuild` in SWQoL + Memory Live Editor's `src/inject.h`.
const BUILD: u32 = 30;
/// The debugger looks for this text in the file, to tell an old DLL before it loads it.
#[used]
#[no_mangle]
pub static SWOVERLAY_BUILD: [u8; 18] = *b"SWOVERLAY_BUILD=30";

const FRAME: usize = 0x08;
const ALIVE: usize = 0x0C;
const WIND: usize = 0x10;
const WIND_STAMP: usize = 0x18;
const BUILD_WORD: usize = 0x20;
const REQUEST: usize = 0x24;
const DONE: usize = 0x28;
const INDEX: usize = 0x2C;
const VALUE: usize = 0x30;
const VALUES: usize = 0x40;
const PRESENT: usize = 0xC0;
const NOTE: usize = 0x140;
const NOTE_SIZE: usize = 0x1C0;
const FRAMES: usize = 0x310;
const FRAME_COUNT: u32 = 2048;
/// Index of the request that saves the settings to the overlay's file.
pub const SAVE: u32 = 1000;
/// Takes the overlay out of the game, so that a newer one can be loaded.
pub const UNLOAD: u32 = 1001;

/// What the debugger can change: tweak, key in its settings.
pub const SETTINGS: [(&str, &str); 25] = [
    ("draw_distance_tweak", "change_view"),
    ("draw_distance_tweak", "view_metres"),
    ("draw_distance_tweak", "change_parts"),
    ("draw_distance_tweak", "parts_metres"),
    ("draw_distance_tweak", "change_trees"),
    ("draw_distance_tweak", "trees_metres"),
    ("editor_tools", "world_overlay_distance"),
    ("editor_tools", "radar_fov_world"),
    ("editor_tools", "radar_sweep_world"),
    ("editor_tools", "radar_targets_world"),
    ("editor_tools", "trajectories_world"),
    ("editor_tools", "radar_fov"),
    ("editor_tools", "joints"),
    ("draw_distance_tweak", "change_loaded"),
    ("draw_distance_tweak", "loaded_metres"),
    ("editor_tools", "text"),
    ("editor_tools", "text_radar_world"),
    ("editor_tools", "text_sweep_world"),
    ("editor_tools", "text_target_name"),
    ("editor_tools", "text_target_state"),
    ("editor_tools", "text_target_data"),
    ("editor_tools", "text_weapon"),
    ("editor_tools", "text_impact"),
    ("editor_tools", "radar_only_active_world"),
    ("editor_tools", "body_centers"),
];

static BLOCK: AtomicUsize = AtomicUsize::new(0);

fn word(offset: usize) -> Option<&'static AtomicU32> {
    let block = BLOCK.load(Ordering::Acquire);
    (block != 0).then(|| unsafe { &*((block + offset) as *const AtomicU32) })
}

pub fn open() {
    let name: Vec<u16> =
        format!("Local\\SWMemOverlay-{}\0", unsafe { GetCurrentProcessId() }).encode_utf16().collect();
    let view = unsafe {
        let mapping = CreateFileMappingW(
            INVALID_HANDLE_VALUE,
            std::ptr::null_mut(),
            PAGE_READWRITE,
            0,
            SIZE,
            name.as_ptr(),
        );
        if mapping.is_null() {
            return;
        }
        MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, SIZE as usize)
    };
    if view.is_null() {
        return;
    }
    // A DLL that was ejected and loaded again finds its old block.
    BLOCK.store(view as usize, Ordering::Release);
    if let (Some(request), Some(done)) = (word(REQUEST), word(DONE)) {
        done.store(request.load(Ordering::Acquire), Ordering::Release);
    }
    for (offset, value) in [(4, VERSION), (BUILD_WORD, BUILD), (0, MAGIC)] {
        if let Some(word) = word(offset) {
            word.store(value, Ordering::Release);
        }
    }
}

pub fn close() {
    if let Some(word) = word(0) {
        word.store(0, Ordering::Release);
    }
}

/// Text the debugger shows, such as why a setting is missing.
pub fn note(text: &str) {
    let block = BLOCK.load(Ordering::Acquire);
    if block == 0 {
        return;
    }
    let bytes = &text.as_bytes()[..text.len().min(NOTE_SIZE - 1)];
    unsafe {
        std::ptr::copy_nonoverlapping(bytes.as_ptr(), (block + NOTE) as *mut u8, bytes.len());
        ((block + NOTE + bytes.len()) as *mut u8).write(0);
    }
}

/// Called once a frame.
pub fn frame(last: &mut Option<Instant>) {
    let now = Instant::now();
    let Some(count) = word(FRAME) else { return };
    if let Some(before) = last.replace(now) {
        let index = count.load(Ordering::Relaxed);
        let time = now.duration_since(before).as_secs_f32() * 1000.;
        if let Some(slot) = word(FRAMES + (index % FRAME_COUNT) as usize * 4) {
            slot.store(time.to_bits(), Ordering::Relaxed);
        }
        count.store(index.wrapping_add(1), Ordering::Release);
    }
    if let Some(alive) = word(ALIVE) {
        alive.store(unsafe { GetTickCount() }, Ordering::Release);
    }
}

pub fn publish(index: usize, value: Option<f32>) {
    if let (Some(slot), Some(present)) = (word(VALUES + index * 4), word(PRESENT + index * 4)) {
        if let Some(value) = value {
            slot.store(value.to_bits(), Ordering::Relaxed);
        }
        present.store(u32::from(value.is_some()), Ordering::Release);
    }
}

/// A setting the debugger wants changed. `done` has to follow.
pub fn request() -> Option<(u32, f32)> {
    let request = word(REQUEST)?.load(Ordering::Acquire);
    (request != word(DONE)?.load(Ordering::Acquire)).then_some(())?;
    Some((word(INDEX)?.load(Ordering::Acquire), f32::from_bits(word(VALUE)?.load(Ordering::Acquire))))
}

pub fn done() {
    if let (Some(request), Some(done)) = (word(REQUEST), word(DONE)) {
        done.store(request.load(Ordering::Acquire), Ordering::Release);
    }
}

/// Wind towards +X and +Z in m/s, as the debugger reads it. None once it stops sending.
pub fn wind() -> Option<[f32; 2]> {
    let stamp = word(WIND_STAMP)?.load(Ordering::Acquire);
    let age = unsafe { GetTickCount() }.wrapping_sub(stamp);
    if stamp == 0 || age > 5000 {
        return None;
    }
    let read = |offset: usize| word(offset).map(|word| f32::from_bits(word.load(Ordering::Relaxed)));
    Some([read(WIND)?, read(WIND + 4)?]).filter(|wind| wind.iter().all(|v| v.abs() < 200.))
}
