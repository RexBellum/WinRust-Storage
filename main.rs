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
