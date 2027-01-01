# WinRust Storage

**Windows x64 · 0.5.0-rc.2 · Bellum Labs**

Explore disk usage with a live treemap, drill into folders and highlight an extension to see how much space it occupies in each block. The app also lists large files, cleanup candidates and registered desktop applications.

WinRust Storage is an independent add-on for [WinRust](https://github.com/HuhDept/WinRust). The standalone C++20 / Win32 app works without replacing the Windows shell. The optional Cargo wrapper and installer patch target WinRust **v0.9.1** and are experimental. A stock WinRust installation cannot load this repository directly.

## Build on Windows

Install Visual Studio 2022 with Desktop development with C++, a Windows SDK and PowerShell 7. Use an x64 Developer PowerShell for Visual Studio, or use the default Community installation path.

~~~powershell
git clone https://github.com/RexBellum/WinRust-Storage.git
cd WinRust-Storage
.\build.cmd
.\winrust-storage.exe
~~~

The app runs as a standard user. Choose a drive, drag in a folder or use Ctrl+O. See the [user guide](GUIDE.md) for keyboard controls, highlighting and layout options.

## Test and package

~~~powershell
.\test.ps1
.\regression.ps1
.\package.ps1
~~~

The package script verifies the extracted portable build and writes local archives to the outputs directory. RC2 is unsigned. This repository does not publish binaries automatically.

For performance measurements, run .\profile.cmd and then .\profile.exe with an absolute directory or drive path. It prints aggregate results. File sizes are logical bytes. Hard links can count more than once, and inaccessible entries and nested reparse points are skipped.

## WinRust integration

Use a separate clean checkout of the supported tag with stable Rust for Windows MSVC installed.

~~~powershell
git clone --branch v0.9.1 --depth 1 https://github.com/HuhDept/WinRust.git WinRust-091
.\integrate.ps1 -Checkout .\WinRust-091
.\verify-plugin.ps1 -Checkout .\WinRust-091
~~~

The first script modifies the supplied checkout. The second builds and tests the wrapper. Neither installs the shell. Installer validation in an isolated Windows VM is still pending. See [release verification](RELEASE.md) for test coverage and open checks.

## License

See the [GNU GPL v3 license](LICENSE). The integration patch includes context from WinRust, credited in [WinRust-MIT.txt](WinRust-MIT.txt).
