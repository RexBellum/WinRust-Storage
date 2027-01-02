// SPDX-License-Identifier: MIT OR Apache-2.0
//! Compile the same Win32 implementation used by the standalone build.
fn main() {
    println!("cargo:rerun-if-changed=storage.cpp");
    println!("cargo:rerun-if-changed=treemap.h");
    println!("cargo:rerun-if-changed=navigation.h");
    println!("cargo:rerun-if-changed=dualsense.h");
    println!("cargo:rerun-if-changed=display.h");

    println!("cargo:rerun-if-changed=appearance.h");
    println!("cargo:rerun-if-changed=reports.h");
    println!("cargo:rerun-if-changed=duplicates.h");
    println!("cargo:rerun-if-changed=enumeration.h");
    println!("cargo:rerun-if-changed=storage.rc");
    println!("cargo:rerun-if-changed=storage.ico");
    embed_resource::compile("storage.rc", embed_resource::NONE).manifest_required().unwrap();
    // Rust supplies main here. CARGO_PLUGIN omits only the standalone wWinMain
    // while retaining storage_main, the shared entry point called from main.rs.
    println!("cargo:rustc-check-cfg=cfg(winrust_host)");
    let mut native = cc::Build::new();
    // WINRUST_HOST_CONFIG
    native
        .cpp(true)
        .file("storage.cpp")
        .define("CARGO_PLUGIN", None)
        .flag("/std:c++20")
        .flag("/utf-8")
        .flag("/EHsc")
        .compile("storage_ui");

    // Keep this list in sync with the Windows libraries linked in build.cmd.
    for lib in ["user32", "gdi32", "advapi32", "shell32", "ole32", "uuid", "dwmapi", "xinput"] {
        println!("cargo:rustc-link-lib={lib}");
    }
}
