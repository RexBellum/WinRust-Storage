// SPDX-License-Identifier: MIT OR Apache-2.0
//! Compile the same Win32 implementation used by the standalone build.
fn main() {
    println!("cargo:rerun-if-changed=storage.cpp");

    // Rust supplies main here. CARGO_PLUGIN omits only the standalone wWinMain
    // while retaining storage_main, the shared entry point called from main.rs.
    cc::Build::new()
        .cpp(true)
        .file("storage.cpp")
        .define("CARGO_PLUGIN", None)
        .flag("/std:c++20")
        .flag("/utf-8")
        .flag("/EHsc")
        .compile("storage_ui");

    // Keep this list in sync with the Windows libraries linked in build.cmd.
    for lib in ["user32", "gdi32", "advapi32", "shell32", "ole32", "uuid", "dwmapi"] {
        println!("cargo:rustc-link-lib={lib}");
    }
}
