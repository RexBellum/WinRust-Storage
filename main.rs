// SPDX-License-Identifier: MIT OR Apache-2.0
//! Windows entry point for the optional WinRust workspace build.
#![windows_subsystem = "windows"]

unsafe extern "C" {
    fn storage_main() -> i32;
}

fn main() {
    // SAFETY: build.rs links the matching C ABI function in storage.cpp.
    // Call it once on the main thread, which owns COM and the Win32 message loop.
    let status = unsafe { storage_main() };
    std::process::exit(status);
}

// The installer checkout enables this bridge. Standalone Cargo builds need no upstream files.
#[cfg(winrust_host)]
#[unsafe(no_mangle)]
extern "C" fn storage_palette(out: *mut u32) -> u32 {
    use winrust_common::{lang, style, Lang};
    style::reload();
    let p = style::pal();
    let colors = [p.bg, p.line, p.hover, p.active, p.accent, p.text, p.dim];
    // SAFETY: the only caller supplies a seven-element COLORREF array.
    unsafe { std::ptr::copy_nonoverlapping(colors.as_ptr(), out, colors.len()); }
    match lang() { Lang::Ru => 2, Lang::Es => 3, _ => 1 }
}

// WinRust owns the shortcut table. Translate configured key chords into
// commands without registering a global hook or affecting other windows.
#[cfg(winrust_host)]
#[unsafe(no_mangle)]
extern "C" fn storage_key(key: u32) -> u32 {
    use winrust_common::shortcuts::{self as sc, Action::*};
    let table = sc::snapshot();
    let mods = sc::current_mods();
    // Leave typing available to the file type and application filters.
    if mods == 0 && (0x20..=0x5a).contains(&key) { return 0; }
    for (action, command) in [(StorageScan,1),(StorageRescan,2),(StorageExport,3),(StorageLayout,4)] {
        if table[action as usize].matches(mods, key) { return command; }
    }
    0
}

#[cfg(winrust_host)]
#[unsafe(no_mangle)]
extern "C" fn storage_reload_keys(message: u32) -> bool {
    if message != winrust_common::shortcuts::msg() { return false; }
    winrust_common::shortcuts::reload();
    true
}
