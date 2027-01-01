#![windows_subsystem = "windows"]
unsafe extern "C" { fn storage_main() -> i32; }
fn main() {
    // The native entry point owns COM and the Win32 message loop on this thread.
    std::process::exit(unsafe { storage_main() });
}
