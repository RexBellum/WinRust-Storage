# WinRust Storage 0.5 RC2 • Release verification

**Public testing prerelease.** The portable Windows x64 build is unsigned. Run the standalone executable as a standard user. The experimental WinRust installer integration is excluded.

## Candidate changes

- Added a multiresolution storage-map icon, Bellum Labs version resources and separate portable and developer packages.
- Added per-monitor DPI handling, scaled drawing and mouse coordinates, a keyboard focus outline, Tab and Shift+Tab traversal, Enter activation, Ctrl+O, F5 and Ctrl+1 through Ctrl+4.
- Retained scan error handling, stale notification checks, cancellation, long paths, preserved previous results and clipboard failure reporting from RC1.

## Automated checks

The Windows x64 executable passed eight checks on one Windows installation. They covered fixture totals, type filtering, the four views, navigation and six layout combinations, synthetic display scaling, lifecycle stress, live updates and cancellation. Five core tests plus the lifecycle regression also passed in a separate AddressSanitizer build. The release build used MSVC /W4 and /WX. The final image headers reported high-entropy ASLR, DEP, Control Flow Guard and CET compatibility. Imports were limited to Windows system DLLs.

The display harness simulated 100%, 125%, 150%, 175%, 200%, 250% and 300% scaling, then returned to 100%. It exercised both layouts, mapped clicks and back navigation, a negative screen origin and Tab/Enter activation. No physical second display was connected.

The lifecycle regression used 1,154 files with 65,808 logical bytes, a long Unicode path, files without extensions, mixed case, an empty directory and a zero-length file. It checked ten cancellations, a missing folder, an invalid root, duplicate completion, 72 resize/layout/filter iterations with GDI object counts, and shutdown during an active scan.

## Drive-root profiling

| Root | Files | Folders | Skipped entries or errors | Time | Peak working set |
|---|---:|---:|---:|---:|---:|
| C | 2,304,157 | 438,929 | 1,183 | 76.609 s | 463.59 MiB |
| D | 301,687 | 10,331 | 5 | 0.922 s | 67.20 MiB |

These are single runs of the scanner before the RC2 display changes. The same scan implementation was used in RC2. The standalone profiler measures scan time and process memory without a visible UI or a previously loaded map. Folder sums, extension totals and live totals agreed internally. These runs cover accessible entries and do not measure physical disk allocation or establish an SSD/HDD comparison. Media classification was unavailable. The rebuilt profiler also completed a compressed-file fixture and a 14,153-file application tree.

## Remaining checks before a stable release

- Run on a separate clean Windows installation under a standard account. Test Explorer, clipboard, Settings, assistive technology and actual cross-monitor movement.
- Validate independently identified SSD and HDD volumes, hard links, junctions, cloud placeholders and disconnected shares. This environment denied test hard-link and junction creation.
- Build the Cargo wrapper against WinRust v0.9.1 and validate the installer lifecycle in a disposable VM. Patch applicability was checked against the upstream files. Rust and an isolated Windows machine were unavailable here.
- Review publisher rights, branding and third-party notices before stable distribution. The developer package includes the upstream MIT notice for the integration patch. WinRust Storage is available under MIT or Apache-2.0 at your option. Both license texts are included. RC2 is unsigned. Regenerate the hashes after any signing or rebuild.
