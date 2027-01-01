fn main() {
    println!("cargo:rerun-if-changed=storage.cpp");
    cc::Build::new().cpp(true).file("storage.cpp").define("CARGO_PLUGIN",None)
        .flag("/std:c++20").flag("/utf-8").flag("/EHsc").compile("storage_ui");
    for lib in ["user32","gdi32","advapi32","shell32","ole32","uuid","dwmapi"] {
        println!("cargo:rustc-link-lib={lib}");
    }
}
