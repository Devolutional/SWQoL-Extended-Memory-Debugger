//! A clean copy of the game's code, read from its exe.
//!
//! Other mods (SWML and friends) hook the same functions. Their patches change the bytes in memory,
//! so searching there fails or finds the wrong thing. Code is located in this copy instead, and the
//! result is used on the live code, where hooks are chained onto whatever is already installed.

use std::{fmt, ops::Range, sync::Mutex};

use anyhow::{ensure, Context};
use memory_rs::internal::memory::MemoryPattern;
use winapi::um::winnt::{IMAGE_DOS_HEADER, IMAGE_NT_HEADERS64, IMAGE_SCN_MEM_EXECUTE};

/// The place a tweak wants to overwrite was already changed by something else.
#[derive(Debug)]
pub struct PatchedByOther;

impl fmt::Display for PatchedByOther {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str("another mod already changed this code, so it was left alone")
    }
}

impl std::error::Error for PatchedByOther {}

pub struct Pristine {
    /// Laid out like the loaded module. u64 keeps the PE structures aligned.
    image: Vec<u64>,
    code: Vec<Range<usize>>,
}

static CACHE: Mutex<Option<Pristine>> = Mutex::new(None);
static FAILURE: Mutex<Option<String>> = Mutex::new(None);

impl Pristine {
    /// `live` is the base address of the running exe.
    unsafe fn load(live: usize) -> anyhow::Result<Self> {
        let path = std::env::current_exe()?;
        let file = std::fs::read(&path).with_context(|| path.display().to_string())?;
        let headers = |base: usize| {
            let pe = (*(base as *const IMAGE_DOS_HEADER)).e_lfanew as usize;
            (base + pe) as *const IMAGE_NT_HEADERS64
        };
        // Read the headers from memory: they are intact, and the file has to match them.
        let nt = &*headers(live);
        let offset = headers(live) as usize - live;
        let stamp = file.get(offset + 8..offset + 12).context("exe is too short")?;
        ensure!(
            stamp == nt.FileHeader.TimeDateStamp.to_le_bytes(),
            "the exe on disk is another version than the running game, restart the game"
        );

        let size = nt.OptionalHeader.SizeOfImage as usize;
        let mut image = vec![0u64; size.div_ceil(8)];
        let bytes = std::slice::from_raw_parts_mut(image.as_mut_ptr().cast::<u8>(), size);
        let header_size = (nt.OptionalHeader.SizeOfHeaders as usize).min(file.len()).min(size);
        bytes[..header_size].copy_from_slice(&file[..header_size]);

        let mut code = Vec::new();
        let table = headers(live) as usize + 24 + nt.FileHeader.SizeOfOptionalHeader as usize;
        for i in 0..nt.FileHeader.NumberOfSections as usize {
            // VirtualSize, VirtualAddress, SizeOfRawData, PointerToRawData, .., Characteristics
            let field = |at: usize| ((table + i * 40 + at) as *const u32).read_unaligned() as usize;
            let (virtual_size, address, raw_size, raw) = (field(8), field(12), field(16), field(20));
            let length = virtual_size.min(raw_size);
            let from = file.get(raw..raw + length).context("exe is too short")?;
            bytes
                .get_mut(address..address + length)
                .context("section outside the image")?
                .copy_from_slice(from);
            if field(36) & IMAGE_SCN_MEM_EXECUTE as usize != 0 {
                code.push(address..address + length);
            }
        }
        Ok(Self { image, code })
    }

    #[must_use]
    pub fn base(&self) -> usize {
        self.image.as_ptr() as usize
    }

    fn bytes(&self) -> &[u8] {
        unsafe { std::slice::from_raw_parts(self.image.as_ptr().cast(), self.image.len() * 8) }
    }
}

/// Runs `f` on the clean copy. `None` if there is none for this module, then use live memory.
pub fn with<R>(live: usize, f: impl FnOnce(&Pristine) -> R) -> Option<R> {
    let exe = unsafe { winapi::um::libloaderapi::GetModuleHandleW(std::ptr::null()) } as usize;
    if live != exe {
        return None;
    }
    let mut cache = CACHE.lock().unwrap();
    if cache.is_none() {
        match unsafe { Pristine::load(live) } {
            Ok(copy) => *cache = Some(copy),
            Err(e) => *FAILURE.lock().unwrap() = Some(format!("{e:#}")),
        }
    }
    cache.as_ref().map(f)
}

/// Why there is no clean copy. Live memory is searched then, which fails next to other mods.
pub fn failure() -> Option<String> {
    FAILURE.lock().unwrap().clone()
}

/// Frees the copy. It is loaded again when needed.
pub fn release() {
    *CACHE.lock().unwrap() = None;
}

/// Live addresses where the unmodified game matches `pattern`.
pub fn scan(live: usize, pattern: &MemoryPattern) -> Option<Vec<usize>> {
    with(live, |copy| {
        let mut found = Vec::new();
        for range in &copy.code {
            let windows = copy.bytes()[range.clone()].windows(pattern.size);
            found.extend(
                windows
                    .enumerate()
                    .filter(|(_, window)| (pattern.pattern)(window))
                    .map(|(i, _)| live + range.start + i),
            );
        }
        found
    })
}

/// Whether live code differs from the exe.
pub fn is_patched(live: usize, address: usize, length: usize) -> bool {
    with(live, |copy| {
        let current = unsafe { std::slice::from_raw_parts(address as *const u8, length) };
        let start = address - live;
        copy.bytes().get(start..start + length) != Some(current)
    })
    .unwrap_or(false)
}

/// The base address `resolve` should work on, and what to add to its results to get live addresses.
pub fn resolve_with<R>(live: usize, resolve: impl Fn(usize, usize) -> R) -> R {
    with(live, |copy| resolve(copy.base(), live.wrapping_sub(copy.base())))
        .unwrap_or_else(|| resolve(live, 0))
}
